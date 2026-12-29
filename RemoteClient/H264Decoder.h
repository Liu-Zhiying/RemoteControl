// H264Decoder.h —— header-only，硬件解码优先，失败回退软件；YUV→BGRA 优先 libyuv
#pragma once

//#define H264DECODER_USE_LIBYUV

#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <cstring>
#include "Server Files/dbgprint.h"

#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#define H264_FAST_YUY2_SSE2 1
#else
#define H264_FAST_YUY2_SSE2 0
#endif

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

// NV12 / YUV420P 转 YUY2 的快速路径。
// 这类转换只是色度重排，不需要 sws_scale 做色彩空间运算；
// 硬件解码输出的 NV12 会走这里，CPU 占用只相当于一次内存拷贝。
namespace H264FastConvert
{
    inline bool NV12ToYUY2(const AVFrame* f, void* dst, int dstPitch)
    {
        if (f == nullptr || dst == nullptr) return false;
        const int w = f->width;
        const int h = f->height;
        if (w <= 0 || h <= 0 || (w & 1) || dstPitch < w * 2) return false;

        const uint8_t* yPlane  = f->data[0];
        const uint8_t* uvPlane = f->data[1];
        const int yStride  = f->linesize[0];
        const int uvStride = f->linesize[1];
        if (yPlane == nullptr || uvPlane == nullptr ||
            yStride < w || uvStride < w)
            return false;

        uint8_t* out = static_cast<uint8_t*>(dst);
        for (int y = 0; y < h; ++y)
        {
            const uint8_t* yRow  = yPlane + (size_t)y * yStride;
            const uint8_t* uvRow = uvPlane + (size_t)(y >> 1) * uvStride;
            uint8_t* d = out + (size_t)y * dstPitch;

            int x = 0;
#if H264_FAST_YUY2_SSE2
            for (; x + 16 <= w; x += 16)
            {
                const __m128i yv = _mm_loadu_si128(
                    reinterpret_cast<const __m128i*>(yRow + x));
                const __m128i uvv = _mm_loadu_si128(
                    reinterpret_cast<const __m128i*>(uvRow + x));
                const __m128i lo = _mm_unpacklo_epi8(yv, uvv);
                const __m128i hi = _mm_unpackhi_epi8(yv, uvv);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 2), lo);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 2 + 16), hi);
            }
#endif
            for (; x < w; x += 2)
            {
                d[x * 2 + 0] = yRow[x];
                d[x * 2 + 1] = uvRow[x];
                d[x * 2 + 2] = yRow[x + 1];
                d[x * 2 + 3] = uvRow[x + 1];
            }
        }
        return true;
    }

    inline bool I420ToYUY2(const AVFrame* f, void* dst, int dstPitch)
    {
        if (f == nullptr || dst == nullptr) return false;
        const int w = f->width;
        const int h = f->height;
        if (w <= 0 || h <= 0 || (w & 1) || dstPitch < w * 2) return false;

        const uint8_t* yPlane = f->data[0];
        const uint8_t* uPlane = f->data[1];
        const uint8_t* vPlane = f->data[2];
        const int yStride = f->linesize[0];
        const int uStride = f->linesize[1];
        const int vStride = f->linesize[2];
        if (yPlane == nullptr || uPlane == nullptr || vPlane == nullptr ||
            yStride < w || uStride < w / 2 || vStride < w / 2)
            return false;

        uint8_t* out = static_cast<uint8_t*>(dst);
        for (int y = 0; y < h; ++y)
        {
            const uint8_t* yRow = yPlane + (size_t)y * yStride;
            const uint8_t* uRow = uPlane + (size_t)(y >> 1) * uStride;
            const uint8_t* vRow = vPlane + (size_t)(y >> 1) * vStride;
            uint8_t* d = out + (size_t)y * dstPitch;

            int x = 0;
#if H264_FAST_YUY2_SSE2
            for (; x + 16 <= w; x += 16)
            {
                const __m128i yv = _mm_loadu_si128(
                    reinterpret_cast<const __m128i*>(yRow + x));
                const __m128i u8 = _mm_loadl_epi64(
                    reinterpret_cast<const __m128i*>(uRow + (x >> 1)));
                const __m128i v8 = _mm_loadl_epi64(
                    reinterpret_cast<const __m128i*>(vRow + (x >> 1)));
                const __m128i uv = _mm_unpacklo_epi8(u8, v8);
                const __m128i lo = _mm_unpacklo_epi8(yv, uv);
                const __m128i hi = _mm_unpackhi_epi8(yv, uv);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 2), lo);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(d + x * 2 + 16), hi);
            }
#endif
            for (; x < w; x += 2)
            {
                d[x * 2 + 0] = yRow[x];
                d[x * 2 + 1] = uRow[x >> 1];
                d[x * 2 + 2] = yRow[x + 1];
                d[x * 2 + 3] = vRow[x >> 1];
            }
        }
        return true;
    }
}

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
    bool awaitingKeyframe = true;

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

    // 简单的 Annex-B NAL 扫描：遇到 IDR (nal_unit_type == 5) 即视为关键帧。
    static bool isKeyframePacket(const uint8_t* data, size_t len)
    {
        if (data == nullptr || len < 4)
            return false;

        size_t i = 0;
        while (i + 3 < len)
        {
            if (data[i] == 0 && data[i + 1] == 0)
            {
                size_t nalStart = 0;
                if (data[i + 2] == 1)
                    nalStart = i + 3;
                else if (i + 3 < len && data[i + 2] == 0 && data[i + 3] == 1)
                    nalStart = i + 4;
                else
                {
                    ++i;
                    continue;
                }

                if (nalStart >= len)
                    return false;
                if ((data[nalStart] & 0x1F) == 5)
                    return true;
                i = nalStart + 1;
            }
            else
            {
                ++i;
            }
        }
        return false;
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
        awaitingKeyframe = true;
    }

    // 遇到丢帧/队列溢出等连续性问题时调用，之后丢弃非关键帧直到下一个 IDR。
    void RequireKeyframe() { awaitingKeyframe = true; }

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
                dbgprintf("hwdevice create failed: type=%d\n", cfg.device_type);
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
                dbgprintf("hw open failed: type=%d (%s)\n", cfg.device_type, errbuf);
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

            dbgprintf("H264 decoder: hardware type=%d, pix_fmt=%d\n",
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

        dbgprintf("H264 decoder: software\n");
        return true;
    }

    bool decodeFrame(const uint8_t* data, size_t len)
    {
        if (!open())
            return false;

        // 非关键帧依赖前面的参考帧；解码器刚打开或发生丢帧后必须等下一个 IDR。
        if (awaitingKeyframe && !isKeyframePacket(data, len))
            return false;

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

        awaitingKeyframe = false;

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
    }

    bool convertFrameToYUV422(void* dst, int dstPitch)
    {
        AVFrame* f = currentFrame();
        if (f == nullptr || dst == nullptr) return false;

        int w = f->width, h = f->height;
        if (w <= 0 || h <= 0) return false;
        if (dstPitch < w * 2) return false;              // 新增
        if (f->data[0] == nullptr) return false;          // 新增

        // 同格式直接拷贝（新增快速路径）
        if ((AVPixelFormat)f->format == AV_PIX_FMT_YUYV422) {
            for (int y = 0; y < h; ++y)
                memcpy(static_cast<uint8_t*>(dst) + y * dstPitch,
                    f->data[0] + y * f->linesize[0], w * 2);
            return true;
        }

        // 硬件解码常见输出 NV12；软件解码常见输出 YUV420P。
        // 转到 YUY2 只是色度重排，直接做，不经过 sws_scale。
        if ((AVPixelFormat)f->format == AV_PIX_FMT_NV12 &&
            H264FastConvert::NV12ToYUY2(f, dst, dstPitch))
            return true;
        if ((AVPixelFormat)f->format == AV_PIX_FMT_YUV420P &&
            H264FastConvert::I420ToYUY2(f, dst, dstPitch))
            return true;

        if (sws == nullptr || srcW != w || srcH != h ||
            srcFmt != (AVPixelFormat)f->format)
        {
            if (sws) { sws_freeContext(sws); sws = nullptr; }  // 显式置空
            sws = sws_getContext(w, h, (AVPixelFormat)f->format,
                w, h, AV_PIX_FMT_YUYV422,
                SWS_BILINEAR, nullptr, nullptr, nullptr);  // 或保持 POINT
            if (sws == nullptr) return false;
            srcW = w; srcH = h; srcFmt = (AVPixelFormat)f->format;
        }

        uint8_t* dstData[4] = { static_cast<uint8_t*>(dst), nullptr, nullptr, nullptr };
        int dstLinesize[4] = { dstPitch, 0, 0, 0 };
        return sws_scale(sws, f->data, f->linesize, 0, h, dstData, dstLinesize) == h;
    }
};