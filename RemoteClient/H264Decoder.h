// H264Decoder.h —— header-only，硬件解码优先，失败回退软件；YUV→BGRA 优先 libyuv
#pragma once

//#define H264DECODER_USE_LIBYUV

#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cstring>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

// 如已集成 libyuv，在项目里定义 H264DECODER_USE_LIBYUV
// 例如：项目属性 → C/C++ → 预处理器 → 添加 H264DECODER_USE_LIBYUV
#ifdef H264DECODER_USE_LIBYUV
#include <libyuv.h>
#endif

class H264Decoder
{
    AVCodecContext* ctx = nullptr;
    AVFrame* frame = nullptr;      // 解码输出（可能是硬件帧）
    AVFrame* swFrame = nullptr;    // 硬件帧 transfer 后的软件帧
    AVPacket* pkt = nullptr;
    SwsContext* sws = nullptr;     // 仅非 libyuv 格式回退时使用

    AVBufferRef* hwDeviceCtx = nullptr;
    AVPixelFormat hwPixFmt = AV_PIX_FMT_NONE;

    int srcW = 0, srcH = 0;
    AVPixelFormat srcFmt = AV_PIX_FMT_NONE;

    static AVPixelFormat get_hw_format(AVCodecContext* c,
        const AVPixelFormat* pix_fmts)
    {
        H264Decoder* self = static_cast<H264Decoder*>(c->opaque);
        for (const AVPixelFormat* p = pix_fmts; *p != AV_PIX_FMT_NONE; ++p)
        {
            if (*p == self->hwPixFmt)
                return *p;
        }
        return pix_fmts[0];
    }

public:
    H264Decoder() = default;
    ~H264Decoder() { close(); }

    H264Decoder(const H264Decoder&) = delete;
    H264Decoder& operator=(const H264Decoder&) = delete;

    void close()
    {
        if (sws != nullptr) { sws_freeContext(sws); sws = nullptr; srcW = srcH = 0; srcFmt = AV_PIX_FMT_NONE; }
        if (pkt != nullptr) { av_packet_free(&pkt); pkt = nullptr; }
        if (swFrame != nullptr) { av_frame_free(&swFrame); swFrame = nullptr; }
        if (frame != nullptr) { av_frame_free(&frame); frame = nullptr; }
        if (hwDeviceCtx != nullptr) { av_buffer_unref(&hwDeviceCtx); hwDeviceCtx = nullptr; }
        if (ctx != nullptr) { avcodec_free_context(&ctx); ctx = nullptr; }
        hwPixFmt = AV_PIX_FMT_NONE;
    }

    bool open()
    {
        if (ctx != nullptr)
            return true;

        const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        if (codec == nullptr)
            return false;

        std::vector<AVCodecHWConfig> hwConfigs;
        for (int i = 0; ; ++i)
        {
            const AVCodecHWConfig* cfg = avcodec_get_hw_config(codec, i);
            if (cfg == nullptr)
                break;
            if (cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)
                hwConfigs.push_back(*cfg);
        }

        auto priority = [](AVHWDeviceType t) -> int
            {
                switch (t)
                {
                case AV_HWDEVICE_TYPE_D3D11VA: return 0;
                case AV_HWDEVICE_TYPE_DXVA2:   return 1;
                case AV_HWDEVICE_TYPE_CUDA:    return 2;
                case AV_HWDEVICE_TYPE_QSV:     return 3;
                case AV_HWDEVICE_TYPE_D3D12VA: return 4;
                default:                       return 100;
                }
            };
        std::sort(hwConfigs.begin(), hwConfigs.end(),
            [&](const AVCodecHWConfig& a, const AVCodecHWConfig& b) {
                return priority(a.device_type) < priority(b.device_type);
            });

        for (const AVCodecHWConfig& cfg : hwConfigs)
        {
            AVBufferRef* hwDev = nullptr;
            if (av_hwdevice_ctx_create(&hwDev, cfg.device_type, nullptr, nullptr, 0) < 0)
            {
                fprintf(stderr, "hwdevice create failed: type=%d\n", cfg.device_type);
                continue;
            }

            AVCodecContext* c = avcodec_alloc_context3(codec);
            if (c == nullptr)
            {
                av_buffer_unref(&hwDev);
                continue;
            }

            c->thread_count = 1;
            c->flags |= AV_CODEC_FLAG_LOW_DELAY;
            c->hw_device_ctx = av_buffer_ref(hwDev);
            c->opaque = this;
            c->get_format = &H264Decoder::get_hw_format;

            hwPixFmt = cfg.pix_fmt;

            int ret = avcodec_open2(c, codec, nullptr);
            if (ret < 0)
            {
                char errbuf[AV_ERROR_MAX_STRING_SIZE] = { 0 };
                av_strerror(ret, errbuf, sizeof errbuf);
                fprintf(stderr, "hw open failed: type=%d (%s)\n", cfg.device_type, errbuf);
                hwPixFmt = AV_PIX_FMT_NONE;
                avcodec_free_context(&c);
                av_buffer_unref(&hwDev);
                continue;
            }

            ctx = c;
            hwDeviceCtx = hwDev;
            frame = av_frame_alloc();
            swFrame = av_frame_alloc();
            pkt = av_packet_alloc();
            if (frame == nullptr || swFrame == nullptr || pkt == nullptr)
            {
                close();
                return false;
            }

            fprintf(stderr, "H264 decoder: hardware type=%d, pix_fmt=%d\n",
                cfg.device_type, (int)cfg.pix_fmt);
            return true;
        }

        hwPixFmt = AV_PIX_FMT_NONE;
        ctx = avcodec_alloc_context3(codec);
        if (ctx == nullptr)
            return false;

        ctx->thread_count = 1;
        ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;

        if (avcodec_open2(ctx, codec, nullptr) < 0)
        {
            close();
            return false;
        }

        frame = av_frame_alloc();
        swFrame = av_frame_alloc();
        pkt = av_packet_alloc();
        if (frame == nullptr || swFrame == nullptr || pkt == nullptr)
        {
            close();
            return false;
        }

        fprintf(stderr, "H264 decoder: software\n");
        return true;
    }

    bool decodeFrame(const uint8_t* data, size_t len)
    {
        if (!open())
            return false;

        avcodec_flush_buffers(ctx);

        av_packet_unref(pkt);
        pkt->data = const_cast<uint8_t*>(data);
        pkt->size = static_cast<int>(len);

        if (avcodec_send_packet(ctx, pkt) < 0)
        {
            close();
            return false;
        }

        av_frame_unref(frame);
        if (avcodec_receive_frame(ctx, frame) < 0)
        {
            close();
            return false;
        }

        if (hwPixFmt != AV_PIX_FMT_NONE && frame->format == hwPixFmt)
        {
            av_frame_unref(swFrame);
            if (av_hwframe_transfer_data(swFrame, frame, 0) < 0)
                return false;
        }

        return true;
    }

    AVFrame* currentFrame() const
    {
        return (hwPixFmt != AV_PIX_FMT_NONE && swFrame != nullptr &&
            swFrame->data[0] != nullptr) ? swFrame : frame;
    }

    int frameWidth()  const { AVFrame* f = currentFrame(); return f ? f->width : 0; }
    int frameHeight() const { AVFrame* f = currentFrame(); return f ? f->height : 0; }

    bool convertFrameToBGRA(void* dst, int dstPitch)
    {
        AVFrame* f = currentFrame();
        if (f == nullptr || dst == nullptr)
            return false;

#ifdef H264DECODER_USE_LIBYUV
        // libyuv 快速路径：NV12 / I420 → ARGB（内存序 BGRA，对应 D3DFMT_A8R8G8B8）
        if (f->format == AV_PIX_FMT_NV12)
        {
            libyuv::NV12ToARGB(
                f->data[0], f->linesize[0],
                f->data[1], f->linesize[1],
                static_cast<uint8_t*>(dst), dstPitch,
                f->width, f->height);
            return true;
        }
        if (f->format == AV_PIX_FMT_YUV420P)
        {
            libyuv::I420ToARGB(
                f->data[0], f->linesize[0],
                f->data[1], f->linesize[1],
                f->data[2], f->linesize[2],
                static_cast<uint8_t*>(dst), dstPitch,
                f->width, f->height);
            return true;
        }

#else

        // swscale 回退（非 libyuv 格式，或未启用 libyuv 构建）
        int w = f->width, h = f->height;
        if (sws == nullptr || srcW != w || srcH != h || srcFmt != (AVPixelFormat)f->format)
        {
            if (sws) sws_freeContext(sws);
            sws = sws_getContext(w, h, (AVPixelFormat)f->format,
                w, h, AV_PIX_FMT_BGRA,
                SWS_POINT, nullptr, nullptr, nullptr);
            if (sws == nullptr)
                return false;
            srcW = w; srcH = h; srcFmt = (AVPixelFormat)f->format;
        }

        uint8_t* dstData[4] = { static_cast<uint8_t*>(dst), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { dstPitch, 0, 0, 0 };
        return sws_scale(sws, f->data, f->linesize, 0, h, dstData, dstLinesize) == h;

#endif
    }
};