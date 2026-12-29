// ScreenCapture.cpp
#include "ScreenCapture.h"
#include "dbgprint.h"
#include <vector>
#include <cstring>
#include <cerrno>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/error.h>
#include <libswscale/swscale.h>
}

// 放在 ScreenCapture.cpp 顶部匿名命名空间或 static
static bool tryOpenEncoder(const AVCodec* codec, int w, int h,
    const char* preset, const char* tune,
    const char* x264params, const char* extra,
    AVPixelFormat pixFmt, AVCodecContext** outCtx)
{
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    if (ctx == nullptr)
        return false;

    ctx->width = w;
    ctx->height = h;
    ctx->pix_fmt = pixFmt;

    const AVRational fps = { 30, 1 };
    ctx->framerate = fps;
    ctx->time_base = av_inv_q(fps);

    const int64_t pixels = (int64_t)w * h;
    ctx->bit_rate = pixels * 30;   // ≈0.1 bit/px/frame
    ctx->rc_max_rate = ctx->bit_rate * 2;
    ctx->rc_buffer_size = ctx->bit_rate;

    ctx->gop_size = 60;
    ctx->keyint_min = 30;
    ctx->max_b_frames = 0;
    ctx->thread_count = 0;

    AVDictionary* opts = nullptr;
    if (preset)     av_dict_set(&opts, "preset", preset, 0);
    if (tune)       av_dict_set(&opts, "tune", tune, 0);
    if (x264params) av_dict_set(&opts, "x264-params", x264params, 0);
    if (extra)      av_dict_parse_string(&opts, extra, "=", ":", 0);

    // 在 tryOpenEncoder 内部按编码器名分支设置选项
    if (strcmp(codec->name, "h264_mf") == 0)
    {
        av_dict_set(&opts, "scenario", "display_remoting", 0);
        av_dict_set(&opts, "rate_control", "cbr", 0);
        av_dict_set(&opts, "quality", "70", 0);  // 0~100 整数
        av_dict_set(&opts, "hw_encoding", "0", 0);
        av_dict_set(&opts, "low_latency", "1", 0);
        av_dict_set(&opts, "bf", "0", 0);
    }
    else if (strcmp(codec->name, "h264_nvenc") == 0)
    {
        av_dict_set(&opts, "preset", "p1", 0);
        av_dict_set(&opts, "tune", "ull", 0);
        av_dict_set(&opts, "zerolatency", "1", 0);
    }
    else if (strcmp(codec->name, "h264_qsv") == 0)
    {
        av_dict_set(&opts, "preset", "veryfast", 0);
        av_dict_set(&opts, "look_ahead", "0", 0);
    }
    else if (strcmp(codec->name, "h264_amf") == 0)
    {
        av_dict_set(&opts, "usage", "ultralowlatency", 0);
        av_dict_set(&opts, "quality", "speed", 0);
    }
    else  // libx264
    {
        av_dict_set(&opts, "preset", "ultrafast", 0);
        av_dict_set(&opts, "tune", "zerolatency", 0);
        av_dict_set(&opts, "x264-params",
            "sliced-threads=1:repeat-headers=1:rc-lookahead=0:sync-lookahead=0", 0);
    }

    int ret = avcodec_open2(ctx, codec, &opts);
    av_dict_free(&opts);

    if (ret < 0)
    {
        char errbuf[AV_ERROR_MAX_STRING_SIZE] = { 0 };
        av_strerror(ret, errbuf, sizeof errbuf);
        dbgprintf("open %s fmt=%d failed: %s\n",
            codec->name, (int)pixFmt, errbuf);
        avcodec_free_context(&ctx);
        return false;
    }

    *outCtx = ctx;
    return true;
}

bool ScreenCapture::DrawCursor(UINT* cursorX, UINT* cursorY)
{
    CURSORINFO ci = { sizeof(ci) };
    if (!GetCursorInfo(&ci))
        return false;

    if (cursorX) *cursorX = ci.ptScreenPos.x;
    if (cursorY) *cursorY = ci.ptScreenPos.y;

    // 光标未显示不算失败
    if (!(ci.flags & CURSOR_SHOWING) || ci.hCursor == NULL)
        return true;

    ICONINFO ii = {};
    if (!GetIconInfo(ci.hCursor, &ii))
        return false;

    BITMAP bm = {};
    if (!GetObject(ii.hbmMask, sizeof(bm), &bm))
    {
        if (ii.hbmMask)  DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        return false;
    }

    // 有颜色光标：hbmMask 高度 = 光标高度
    // 单色光标：hbmMask 高度 = 光标高度的 2 倍（AND + XOR）
    int cw = bm.bmWidth;
    int ch = (ii.hbmColor != NULL) ? bm.bmHeight : bm.bmHeight / 2;

    // 创建 32 位 top-down DIB
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;   // 负数 = top-down
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* dibBits = nullptr;
    HDC hMemDC = CreateCompatibleDC(NULL);
    HBITMAP hDib = CreateDIBSection(hMemDC, &bi, DIB_RGB_COLORS, &dibBits, NULL, 0);

    bool ok = false;
    do
    {
        if (!hDib || !dibBits)
            break;

        HGDIOBJ old = SelectObject(hMemDC, hDib);
        memset(dibBits, 0, (size_t)cw * ch * 4);

        // DrawIconEx 到 32 位 DIB，DI_NORMAL 会正确处理图标 alpha/掩码
        if (!DrawIconEx(hMemDC, 0, 0, ci.hCursor, cw, ch, 0, NULL, DI_NORMAL))
        {
            SelectObject(hMemDC, old);
            break;
        }
        SelectObject(hMemDC, old);

        // 锁 surface 直接写像素
        D3DLOCKED_RECT lr = {};
        if (FAILED(pSurface->LockRect(&lr, NULL, 0)))
            break;

        D3DSURFACE_DESC sd = {};
        pSurface->GetDesc(&sd);

        const int px = ci.ptScreenPos.x;
        const int py = ci.ptScreenPos.y;

        const uint8_t* src = (const uint8_t*)dibBits;   // BGRA
        uint8_t* dst = (uint8_t*)lr.pBits;              // BGRA

        for (int y = 0; y < ch; ++y)
        {
            const int dy = py + y;
            if (dy < 0 || dy >= (int)sd.Height)
                continue;

            const uint8_t* srcRow = src + (size_t)y * cw * 4;
            uint8_t* dstRow = dst + (size_t)dy * lr.Pitch + (size_t)px * 4;

            for (int x = 0; x < cw; ++x)
            {
                const int dx = px + x;
                if (dx < 0 || dx >= (int)sd.Width)
                    continue;

                const uint8_t a = srcRow[x * 4 + 3];
                if (a == 0)
                    continue;

                if (a == 255)
                {
                    dstRow[x * 4 + 0] = srcRow[x * 4 + 0];
                    dstRow[x * 4 + 1] = srcRow[x * 4 + 1];
                    dstRow[x * 4 + 2] = srcRow[x * 4 + 2];
                }
                else
                {
                    dstRow[x * 4 + 0] = (uint8_t)((srcRow[x * 4 + 0] * a +
                        dstRow[x * 4 + 0] * (255 - a)) / 255);
                    dstRow[x * 4 + 1] = (uint8_t)((srcRow[x * 4 + 1] * a +
                        dstRow[x * 4 + 1] * (255 - a)) / 255);
                    dstRow[x * 4 + 2] = (uint8_t)((srcRow[x * 4 + 2] * a +
                        dstRow[x * 4 + 2] * (255 - a)) / 255);
                }
            }
        }

        pSurface->UnlockRect();
        ok = true;
    } while (false);

    if (hDib)        DeleteObject(hDib);
    if (hMemDC)      DeleteDC(hMemDC);
    if (ii.hbmMask)  DeleteObject(ii.hbmMask);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);

    return ok;
}

void ScreenCapture::releaseEncoder()
{
    gpuConverter.Release();
    gpuConvertReady = false;
    gpuConvertFailedLogged = false;
    if (pSwsCtx != NULL)
    {
        sws_freeContext(pSwsCtx);
        pSwsCtx = NULL;
    }

    if (pPacket != NULL)
    {
        av_packet_free(&pPacket);
        pPacket = NULL;
    }

    if (pFrame != NULL)
    {
        av_frame_free(&pFrame);
        pFrame = NULL;
    }

    if (pCodecCtx != NULL)
    {
        avcodec_free_context(&pCodecCtx);
        pCodecCtx = NULL;
    }

    srcWidth = 0;
    srcHeight = 0;
    encWidth = 0;
    encHeight = 0;
    nextPts = 0;
}
bool ScreenCapture::initEncoder(int width, int height)
{
    releaseEncoder();

    if (width <= 0 || height <= 0)
        return false;

    encWidth = width & ~1;
    encHeight = height & ~1;
    if (encWidth <= 0 || encHeight <= 0)
        return false;

    srcWidth = width;
    srcHeight = height;

    struct Candidate {
        const char* name;
        const char* preset;
        const char* tune;
        const char* x264params;
        const char* extra;
    };

    // 不要再用 av_dict_parse_string 合并 extra 字符串，改成单独的 set
    static const Candidate kCandidates[] = {
        { "h264_nvenc", "p1",       "ull", nullptr, nullptr },
        { "h264_qsv",   "veryfast", nullptr, nullptr, nullptr },
        { "h264_amf",   "speed",    nullptr, nullptr, nullptr },
        { "libx264",    "veryfast", "zerolatency",
          "sliced-threads=1:repeat-headers=1:rc-lookahead=0:sync-lookahead=0", nullptr },
        { "h264_mf",    nullptr, nullptr, nullptr, nullptr },   // 兜底
    };

    // 每种编码器尝试的像素格式：NV12 优先（硬件编码器多要求），YUV420P 兜底（libx264）
    static const AVPixelFormat kFmts[] = {
        AV_PIX_FMT_NV12,
        AV_PIX_FMT_YUV420P,
    };

    for (const Candidate& cand : kCandidates)
    {
        const AVCodec* codec = avcodec_find_encoder_by_name(cand.name);
        if (codec == nullptr)
        {
            dbgprintf("encoder not found: %s\n", cand.name);
            continue;
        }

        AVCodecContext* openedCtx = nullptr;
        AVPixelFormat chosenFmt = AV_PIX_FMT_NONE;

        for (AVPixelFormat fmt : kFmts)
        {
            if (tryOpenEncoder(codec, encWidth, encHeight,
                cand.preset, cand.tune, cand.x264params, cand.extra,
                fmt, &openedCtx))
            {
                chosenFmt = fmt;
                break;
            }
        }

        if (openedCtx == nullptr)
            continue;

        pCodecCtx = openedCtx;

        pFrame = av_frame_alloc();
        if (pFrame == nullptr)
        {
            releaseEncoder();
            continue;
        }
        pFrame->format = chosenFmt;
        pFrame->width = encWidth;
        pFrame->height = encHeight;
        if (av_frame_get_buffer(pFrame, 32) < 0)
        {
            releaseEncoder();
            continue;
        }

        pPacket = av_packet_alloc();
        if (pPacket == nullptr)
        {
            releaseEncoder();
            continue;
        }

        // sws 目标格式跟编码器选定的 pix_fmt 一致
        pSwsCtx = sws_getContext(
            width, height, AV_PIX_FMT_BGRA,
            encWidth, encHeight, chosenFmt,
            SWS_AREA, nullptr, nullptr, nullptr);
        if (pSwsCtx == nullptr)
        {
            releaseEncoder();
            continue;
        }

        gpuConvertReady = gpuConverter.Init();
        if (gpuConvertReady)
        {
            dbgprintf("GPU YUV converter enabled\n");
        }
        else
        {
            dbgprintf("GPU YUV converter unavailable, using CPU sws\n");
        }

        activeEncoderName = cand.name;
        dbgprintf("encoder selected: %s pix_fmt=%d %dx%d\n",
            cand.name, (int)chosenFmt, encWidth, encHeight);
        nextPts = 0;
        return true;
    }

    dbgprintf("no H264 encoder could be opened\n");
    return false;
}

bool ScreenCapture::ensureEncoder(int width, int height)
{
    if (pCodecCtx != NULL && srcWidth == width && srcHeight == height)
        return true;

    return initEncoder(width, height);
}

bool ScreenCapture::scaleSurfaceToFrame(const D3DLOCKED_RECT& lockRectInfo,
    const D3DSURFACE_DESC& desc)
{
    if (pFrame == NULL)
        return false;

    if (gpuConvertReady)
    {
        if (gpuConverter.Convert(
            static_cast<const uint8_t*>(lockRectInfo.pBits),
            lockRectInfo.Pitch, (int)desc.Width, (int)desc.Height, pFrame))
            return true;

        gpuConvertReady = false;
        if (!gpuConvertFailedLogged)
        {
            gpuConvertFailedLogged = true;
            dbgprintf("GPU YUV conversion failed, fall back to CPU sws\n");
        }
    }

    if (pSwsCtx == NULL)
        return false;

    if (av_frame_make_writable(pFrame) < 0)
        return false;

    const uint8_t* srcData[4] = {
        static_cast<const uint8_t*>(lockRectInfo.pBits),
        NULL,
        NULL,
        NULL
    };

    int srcStride[4] = {
        lockRectInfo.Pitch,
        0,
        0,
        0
    };

    int outH = sws_scale(
        pSwsCtx,
        srcData,
        srcStride,
        0,
        desc.Height,
        pFrame->data,
        pFrame->linesize);

    return outH == encHeight;
}

bool ScreenCapture::encodeFrameToH264(std::vector<uint8_t>& out)
{
    out.clear();

    if (pCodecCtx == NULL || pFrame == NULL || pPacket == NULL)
        return false;

    pFrame->pts = nextPts++;
    // Let the encoder choose I/P frames according to gop_size/keyint_min.
    pFrame->pict_type = AV_PICTURE_TYPE_NONE;

    int ret = avcodec_send_frame(pCodecCtx, pFrame);
    if (ret < 0)
        return false;

    while (true)
    {
        ret = avcodec_receive_packet(pCodecCtx, pPacket);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            break;

        if (ret < 0)
            return false;

        out.insert(out.end(), pPacket->data, pPacket->data + pPacket->size);
        av_packet_unref(pPacket);
    }

    return !out.empty();
}

bool ScreenCapture::init()
{
    do
    {
        // 创建 DirectX9 对象
        pDirectXObj = Direct3DCreate9(DIRECT3D_VERSION);
        if (pDirectXObj == NULL)
            break;

        D3DPRESENT_PARAMETERS parameter = {};
        parameter.Windowed = TRUE;
        parameter.SwapEffect = D3DSWAPEFFECT_DISCARD;
        parameter.Flags = D3DPRESENTFLAG_LOCKABLE_BACKBUFFER;

        // 创建 DirectX9 设备对象，优先创建硬件渲染对象
        if (FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
            GetDesktopWindow(), D3DCREATE_HARDWARE_VERTEXPROCESSING, &parameter,
            &pDevice)) &&
            FAILED(pDirectXObj->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL,
                GetDesktopWindow(), D3DCREATE_SOFTWARE_VERTEXPROCESSING, &parameter,
                &pDevice)))
            break;

        // 创建 Surface
        D3DDISPLAYMODE mode = {};
        if (FAILED(pDevice->GetDisplayMode(0, &mode)))
            break;

        if (FAILED(pDevice->CreateOffscreenPlainSurface(mode.Width, mode.Height,
            D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &pSurface, NULL)))
            break;

        // 测试读取数据
        if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
            break;

        // 初始化 FFmpeg H.264 编码器
        if (!initEncoder(mode.Width, mode.Height))
            break;

        return true;
    } while (false);

    deinit();
    return false;
}

bool ScreenCapture::isInited()
{
    return pDirectXObj != NULL && pDevice != NULL && pSurface != NULL;
}

bool ScreenCapture::captureAndSaveToFileW(LPCWSTR pwszFileName,
    D3DXIMAGE_FILEFORMAT format)
{
    if (!isInited() || pwszFileName == NULL)
        return false;

    if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
        return false;

    if (!DrawCursor(NULL, NULL))
        return false;

    return !FAILED(D3DXSaveSurfaceToFileW(
        pwszFileName, format, pSurface, NULL, NULL));
}

bool ScreenCapture::capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen,
    LPBYTE* pResult, UINT* cursorX, UINT* cursorY,
    AllocMemCallback allocator, void* param)
{
    if (!isInited())
        return false;

    if (allocator == NULL || pByteLen == NULL)
        return false;

    bool success = false;
    bool locked = false;
    D3DLOCKED_RECT lockRectInfo = {};
    std::vector<uint8_t> h264Data;

    do
    {
        if (FAILED(pDevice->GetFrontBufferData(0, pSurface)))
            break;

        D3DSURFACE_DESC surfaceDesc = {};
        if (FAILED(pSurface->GetDesc(&surfaceDesc)))
            break;

        DrawCursor(cursorX, cursorY);

        if (!ensureEncoder(surfaceDesc.Width, surfaceDesc.Height))
            break;

        if (desc != NULL)
        {
            *desc = surfaceDesc;
            desc->Width = static_cast<UINT>(encWidth);
            desc->Height = static_cast<UINT>(encHeight);
        }

        if (pResult == NULL)
            break;

        if (FAILED(pSurface->LockRect(&lockRectInfo, NULL, 0)))
            break;

        locked = true;

        if (!scaleSurfaceToFrame(lockRectInfo, surfaceDesc))
        {
            pSurface->UnlockRect();
            locked = false;
            break;
        }

        pSurface->UnlockRect();
        locked = false;

        if (!encodeFrameToH264(h264Data))
            break;

        if (h264Data.empty())
            break;

        *pByteLen = static_cast<bytelen_t>(h264Data.size());
        *pResult = allocator(*pByteLen, param);
        if (*pResult == NULL)
            break;

        memcpy(*pResult, h264Data.data(), h264Data.size());
        success = true;
    } while (false);

    if (locked)
    {
        pSurface->UnlockRect();
    }

    return success;
}

void ScreenCapture::deinit()
{
    releaseEncoder();

    if (pSurface != NULL)
    {
        pSurface->Release();
        pSurface = NULL;
    }

    if (pDevice != NULL)
    {
        pDevice->Release();
        pDevice = NULL;
    }

    if (pDirectXObj != NULL)
    {
        pDirectXObj->Release();
        pDirectXObj = NULL;
    }
}

ScreenCapture::~ScreenCapture()
{
    deinit();
}

bool ScreenImageTransHelper::fillMessageWithImage(Message& msg,
    ScreenCapture& capturer)
{
    bytelen_t byteLen = 0;
    D3DSURFACE_DESC dest = {};
    uint32_t cursorX = 0;
    uint32_t cursorY = 0;
    uint8_t* pResult = NULL;

    bool result = capturer.capture(
        &dest, &byteLen, &pResult,
        &cursorX, &cursorY,
        &ScreenImageTransHelper::messageAllocCallback, &msg);

    if (result)
    {
        uint32_t* pFront = (uint32_t*)msg.getContentPtr();
        pFront[0] = dest.Width;
        pFront[1] = dest.Height;
        pFront[2] = cursorX;
        pFront[3] = cursorY;

        msg.setTypeId(Message::MessageTypeIds::MT_ImageType);
        msg.setCrc32();
    }
    else
    {
        msg.setContentByteLen(0);
        msg.setCrc32();
    }

    return result;
}

bool ScreenImageTransHelper::getFrontInfoInMessage(Message& msg,
    int32_t* pWidth, int32_t* pHeight, int32_t* pX, int32_t* pY)
{
    bytelen_t contentLen = msg.getContentByteLen();

    if (msg.getTypeId() == Message::MessageTypeIds::MT_ImageType
        && contentLen > 4 * sizeof(uint32_t))
    {
        uint32_t* pFront = (uint32_t*)msg.getContentPtr();

        if (pWidth != NULL)
            *pWidth = pFront[0];
        if (pHeight != NULL)
            *pHeight = pFront[1];
        if (pX != NULL)
            *pX = pFront[2];
        if (pY != NULL)
            *pY = pFront[3];

        return true;
    }

    return false;
}

void* ScreenImageTransHelper::getImageRawDataInMessage(Message& msg,
    bytelen_t* pByteLen)
{
    void* pContent = msg.getContentPtr();
    bytelen_t contentLen = msg.getContentByteLen();

    if (msg.getTypeId() == Message::MessageTypeIds::MT_ImageType
        && contentLen > 4 * sizeof(uint32_t))
    {
        if (pByteLen != NULL)
            *pByteLen = contentLen - 4 * sizeof(uint32_t);

        return (uint8_t*)pContent + 4 * sizeof(uint32_t);
    }

    return NULL;
}

uint8_t* ScreenImageTransHelper::messageAllocCallback(bytelen_t byteLen,
    void* param)
{
    Message* pMsg = (Message*)param;
    pMsg->setContentByteLen(byteLen + 4 * sizeof(uint32_t));
    return (uint8_t*)pMsg->getContentPtr() + 4 * sizeof(uint32_t);
}