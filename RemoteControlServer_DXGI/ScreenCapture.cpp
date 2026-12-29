// ScreenCapture.cpp
#include "ScreenCapture.h"
#include "dbgprint.h"
#include <vector>
#include <cstring>
#include <cerrno>

// 关键：d2d1.h 必须在 wincodec.h 之前。
// 新版 Windows SDK 的 wincodec.h 尾部会 #include <d2d1_1.h>，
// 而 d2d1_1.h 依赖 d2d1.h 里定义的 D2D1_PIXEL_FORMAT 等基础类型。
#include <d2d1.h>
#include <wincodec.h>
#include <objbase.h>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libavutil/imgutils.h>
#include <libavutil/error.h>
#include <libswscale/swscale.h>
}

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "windowscodecs.lib")

// =====================================================================
// 编码器初始化（不变）
// =====================================================================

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
    ctx->bit_rate = pixels * 30;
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

    if (strcmp(codec->name, "h264_mf") == 0)
    {
        av_dict_set(&opts, "scenario", "display_remoting", 0);
        av_dict_set(&opts, "rate_control", "cbr", 0);
        av_dict_set(&opts, "quality", "70", 0);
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
    else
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

void ScreenCapture::releaseEncoder()
{
    gpuConverter.Release();
    gpuConvertReady = false;
    gpuConvertFailedLogged = false;
    if (pSwsCtx != NULL) { sws_freeContext(pSwsCtx); pSwsCtx = NULL; }
    if (pPacket != NULL) { av_packet_free(&pPacket); pPacket = NULL; }
    if (pFrame != NULL) { av_frame_free(&pFrame);    pFrame = NULL; }
    if (pCodecCtx != NULL) { avcodec_free_context(&pCodecCtx); pCodecCtx = NULL; }
    srcWidth = srcHeight = encWidth = encHeight = 0;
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
        const char* name; const char* preset; const char* tune;
        const char* x264params; const char* extra;
    };

    static const Candidate kCandidates[] = {
        { "h264_nvenc", "p1",       "ull", nullptr, nullptr },
        { "h264_qsv",   "veryfast", nullptr, nullptr, nullptr },
        { "h264_amf",   "speed",    nullptr, nullptr, nullptr },
        { "libx264",    "veryfast", "zerolatency",
          "sliced-threads=1:repeat-headers=1:rc-lookahead=0:sync-lookahead=0", nullptr },
        { "h264_mf",    nullptr, nullptr, nullptr, nullptr },
    };

    static const AVPixelFormat kFmts[] = {
        AV_PIX_FMT_NV12,
        AV_PIX_FMT_YUV420P,
    };

    for (const Candidate& cand : kCandidates)
    {
        const AVCodec* codec = avcodec_find_encoder_by_name(cand.name);
        if (codec == nullptr) { dbgprintf("encoder not found: %s\n", cand.name); continue; }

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
        if (openedCtx == nullptr) continue;

        pCodecCtx = openedCtx;

        pFrame = av_frame_alloc();
        if (pFrame == nullptr) { releaseEncoder(); continue; }
        pFrame->format = chosenFmt;
        pFrame->width = encWidth;
        pFrame->height = encHeight;
        if (av_frame_get_buffer(pFrame, 32) < 0) { releaseEncoder(); continue; }

        pPacket = av_packet_alloc();
        if (pPacket == nullptr) { releaseEncoder(); continue; }

        pSwsCtx = sws_getContext(
            width, height, AV_PIX_FMT_BGRA,
            encWidth, encHeight, chosenFmt,
            SWS_AREA, nullptr, nullptr, nullptr);
        if (pSwsCtx == nullptr) { releaseEncoder(); continue; }

        gpuConvertReady = gpuConverter.Init(pDevice, pContext);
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

// =====================================================================
// DXGI 采集
// =====================================================================

bool ScreenCapture::init()
{
    do
    {
        D3D_FEATURE_LEVEL featureLevels[] = {
            D3D_FEATURE_LEVEL_11_1,
            D3D_FEATURE_LEVEL_11_0,
        };
        D3D_FEATURE_LEVEL featureLevel = D3D_FEATURE_LEVEL_11_0;

        HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            featureLevels, 2, D3D11_SDK_VERSION,
            &pDevice, &featureLevel, &pContext);
        if (FAILED(hr) || pDevice == nullptr)
        {
            dbgprintf("D3D11CreateDevice failed: 0x%08X\n", (unsigned)hr);
            break;
        }

        IDXGIDevice* dxgiDevice = nullptr;
        hr = pDevice->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgiDevice);
        if (FAILED(hr) || dxgiDevice == nullptr) break;

        IDXGIAdapter* dxgiAdapter = nullptr;
        hr = dxgiDevice->GetAdapter(&dxgiAdapter);
        dxgiDevice->Release();
        if (FAILED(hr) || dxgiAdapter == nullptr) break;

        IDXGIOutput* dxgiOutput = nullptr;
        hr = dxgiAdapter->EnumOutputs(0, &dxgiOutput);
        dxgiAdapter->Release();
        if (FAILED(hr) || dxgiOutput == nullptr) break;

        DXGI_OUTPUT_DESC outputDesc = {};
        hr = dxgiOutput->GetDesc(&outputDesc);
        if (FAILED(hr)) { dxgiOutput->Release(); break; }

        UINT outWidth = outputDesc.DesktopCoordinates.right - outputDesc.DesktopCoordinates.left;
        UINT outHeight = outputDesc.DesktopCoordinates.bottom - outputDesc.DesktopCoordinates.top;

        IDXGIOutput1* dxgiOutput1 = nullptr;
        hr = dxgiOutput->QueryInterface(__uuidof(IDXGIOutput1), (void**)&dxgiOutput1);
        dxgiOutput->Release();
        if (FAILED(hr) || dxgiOutput1 == nullptr) break;

        hr = dxgiOutput1->DuplicateOutput(pDevice, &pDuplication);
        dxgiOutput1->Release();
        if (FAILED(hr) || pDuplication == nullptr) break;

        D3D11_TEXTURE2D_DESC td = {};
        td.Width = outWidth;
        td.Height = outHeight;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.SampleDesc.Quality = 0;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;

        hr = pDevice->CreateTexture2D(&td, nullptr, &pStagingTex);
        if (FAILED(hr) || pStagingTex == nullptr) break;

        srcWidth = outWidth;
        srcHeight = outHeight;

        if (!initEncoder((int)outWidth, (int)outHeight))
            break;

        dbgprintf("DXGI duplication ready: %ux%u\n", outWidth, outHeight);
        return true;
    } while (false);

    deinit();
    return false;
}

bool ScreenCapture::isInited()
{
    return pDevice != NULL && pContext != NULL &&
        pDuplication != NULL && pStagingTex != NULL;
}

bool ScreenCapture::acquireFrameAndMap(D3D11_MAPPED_SUBRESOURCE& mapped,
    UINT& outWidth, UINT& outHeight,
    UINT& cursorX, UINT& cursorY)
{
    if (pDuplication == nullptr || pStagingTex == nullptr || pContext == nullptr)
        return false;

    {
        CURSORINFO ci = { sizeof(ci) };
        if (GetCursorInfo(&ci))
        {
            cursorX = (UINT)ci.ptScreenPos.x;
            cursorY = (UINT)ci.ptScreenPos.y;
        }
        else { cursorX = cursorY = 0; }
    }

    DXGI_OUTDUPL_FRAME_INFO frameInfo = {};
    IDXGIResource* desktopRes = nullptr;

    HRESULT hr = pDuplication->AcquireNextFrame(100, &frameInfo, &desktopRes);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT)
        hr = pDuplication->AcquireNextFrame(500, &frameInfo, &desktopRes);
    if (FAILED(hr) || desktopRes == nullptr)
        return false;

    ID3D11Texture2D* desktopTex = nullptr;
    hr = desktopRes->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&desktopTex);
    desktopRes->Release();
    if (FAILED(hr) || desktopTex == nullptr)
    {
        pDuplication->ReleaseFrame();
        return false;
    }

    pContext->CopyResource(pStagingTex, desktopTex);
    desktopTex->Release();

    D3D11_TEXTURE2D_DESC desc = {};
    pStagingTex->GetDesc(&desc);
    outWidth = desc.Width;
    outHeight = desc.Height;

    hr = pContext->Map(pStagingTex, 0, D3D11_MAP_READ_WRITE, 0, &mapped);
    if (FAILED(hr))
    {
        dbgprintf("Map staging failed: 0x%08X\n", (unsigned)hr);
        pDuplication->ReleaseFrame();
        return false;
    }

    return true;
}

void ScreenCapture::releaseFrameAndUnmap()
{
    if (pContext != nullptr && pStagingTex != nullptr)
        pContext->Unmap(pStagingTex, 0);
    if (pDuplication != nullptr)
        pDuplication->ReleaseFrame();
}

// =====================================================================
// 光标绘制
// =====================================================================

void ScreenCapture::drawCursorToMapped(uint8_t* dst, int pitch,
    UINT width, UINT height)
{
    CURSORINFO ci = { sizeof(ci) };
    if (!GetCursorInfo(&ci)) return;
    if (!(ci.flags & CURSOR_SHOWING) || ci.hCursor == NULL) return;

    ICONINFO ii = {};
    if (!GetIconInfo(ci.hCursor, &ii)) return;

    BITMAP bm = {};
    if (!GetObject(ii.hbmMask, sizeof(bm), &bm))
    {
        if (ii.hbmMask)  DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        return;
    }

    int cw = bm.bmWidth;
    int ch = (ii.hbmColor != NULL) ? bm.bmHeight : (bm.bmHeight / 2);
    if (cw <= 0 || ch <= 0)
    {
        if (ii.hbmMask)  DeleteObject(ii.hbmMask);
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        return;
    }

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = cw;
    bi.bmiHeader.biHeight = -ch;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* dibBits = nullptr;
    HDC hMemDC = CreateCompatibleDC(NULL);
    HBITMAP hDib = CreateDIBSection(hMemDC, &bi, DIB_RGB_COLORS, &dibBits, NULL, 0);

    bool ok = false;
    do
    {
        if (!hDib || !dibBits) break;

        HGDIOBJ old = SelectObject(hMemDC, hDib);
        memset(dibBits, 0, (size_t)cw * ch * 4);
        DrawIconEx(hMemDC, 0, 0, ci.hCursor, cw, ch, 0, NULL, DI_NORMAL);
        SelectObject(hMemDC, old);

        const int px = ci.ptScreenPos.x;
        const int py = ci.ptScreenPos.y;
        const uint8_t* src = (const uint8_t*)dibBits;

        for (int y = 0; y < ch; ++y)
        {
            const int dy = py + y;
            if (dy < 0 || dy >= (int)height) continue;

            const uint8_t* srcRow = src + (size_t)y * cw * 4;
            uint8_t* dstRow = dst + (size_t)dy * pitch;

            for (int x = 0; x < cw; ++x)
            {
                const int dx = px + x;
                if (dx < 0 || dx >= (int)width) continue;

                const uint8_t a = srcRow[x * 4 + 3];
                if (a == 0) continue;

                uint8_t* dpx = dstRow + (size_t)dx * 4;
                if (a == 255)
                {
                    dpx[0] = srcRow[x * 4 + 0];
                    dpx[1] = srcRow[x * 4 + 1];
                    dpx[2] = srcRow[x * 4 + 2];
                }
                else
                {
                    const uint32_t inv = 255 - a;
                    dpx[0] = (uint8_t)((srcRow[x * 4 + 0] * a + dpx[0] * inv) / 255);
                    dpx[1] = (uint8_t)((srcRow[x * 4 + 1] * a + dpx[1] * inv) / 255);
                    dpx[2] = (uint8_t)((srcRow[x * 4 + 2] * a + dpx[2] * inv) / 255);
                }
            }
        }
        ok = true;
    } while (false);

    if (hDib)        DeleteObject(hDib);
    if (hMemDC)      DeleteDC(hMemDC);
    if (ii.hbmMask)  DeleteObject(ii.hbmMask);
    if (ii.hbmColor) DeleteObject(ii.hbmColor);
    (void)ok;
}

// =====================================================================
// 缩放与编码
// =====================================================================

bool ScreenCapture::scaleMappedToFrame(const uint8_t* data, int pitch,
    int width, int height)
{
    if (pFrame == nullptr) return false;

    if (gpuConvertReady)
    {
        if (gpuConverter.Convert(data, pitch, width, height, pFrame))
            return true;

        gpuConvertReady = false;
        if (!gpuConvertFailedLogged)
        {
            gpuConvertFailedLogged = true;
            dbgprintf("GPU YUV conversion failed, fall back to CPU sws\n");
        }
    }

    if (pSwsCtx == nullptr) return false;
    if (av_frame_make_writable(pFrame) < 0) return false;

    const uint8_t* srcData[4] = { data, NULL, NULL, NULL };
    int srcStride[4] = { pitch, 0, 0, 0 };

    int outH = sws_scale(pSwsCtx, srcData, srcStride, 0, height,
        pFrame->data, pFrame->linesize);
    return outH == encHeight;
}

bool ScreenCapture::encodeFrameToH264(std::vector<uint8_t>& out)
{
    out.clear();
    if (pCodecCtx == nullptr || pFrame == nullptr || pPacket == nullptr)
        return false;

    pFrame->pts = nextPts++;
    // Let the encoder choose I/P frames according to gop_size/keyint_min.
    pFrame->pict_type = AV_PICTURE_TYPE_NONE;

    int ret = avcodec_send_frame(pCodecCtx, pFrame);
    if (ret < 0) return false;

    while (true)
    {
        ret = avcodec_receive_packet(pCodecCtx, pPacket);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) break;
        if (ret < 0) return false;

        out.insert(out.end(), pPacket->data, pPacket->data + pPacket->size);
        av_packet_unref(pPacket);
    }
    return !out.empty();
}

// =====================================================================
// WIC 保存
// =====================================================================

bool ScreenCapture::saveMappedToFileW(const uint8_t* data, int pitch,
    UINT width, UINT height,
    LPCWSTR fileName, GUID containerFormat)
{
    HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = SUCCEEDED(hrCo);

    bool result = false;
    do
    {
        ComPtr<IWICImagingFactory> factory;
        HRESULT hr = CoCreateInstance(
            CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory));
        if (FAILED(hr)) { dbgprintf("WIC factory failed: 0x%08X\n", (unsigned)hr); break; }

        ComPtr<IWICStream> stream;
        hr = factory->CreateStream(&stream);
        if (FAILED(hr)) break;

        hr = stream->InitializeFromFilename(fileName, GENERIC_WRITE);
        if (FAILED(hr)) { dbgprintf("WIC stream init failed: 0x%08X\n", (unsigned)hr); break; }

        ComPtr<IWICBitmapEncoder> encoder;
        hr = factory->CreateEncoder(containerFormat, nullptr, &encoder);
        if (FAILED(hr)) break;

        hr = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
        if (FAILED(hr)) break;

        ComPtr<IWICBitmapFrameEncode> frame;
        hr = encoder->CreateNewFrame(&frame, nullptr);
        if (FAILED(hr)) break;

        hr = frame->Initialize(nullptr);
        if (FAILED(hr)) break;

        hr = frame->SetSize(width, height);
        if (FAILED(hr)) break;

        WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppBGRA;
        hr = frame->SetPixelFormat(&pixelFormat);
        if (FAILED(hr)) break;

        // WIC 接受每行按 pitch 传入，总长度 = pitch * height
        hr = frame->WritePixels(
            height,
            (UINT)pitch,
            (UINT)(pitch * (int)height),
            const_cast<BYTE*>(data));
        if (FAILED(hr)) break;

        hr = frame->Commit();
        if (FAILED(hr)) break;

        hr = encoder->Commit();
        if (FAILED(hr)) break;

        result = true;
    } while (false);

    if (needUninit) CoUninitialize();
    return result;
}

// =====================================================================
// Public API
// =====================================================================

bool ScreenCapture::captureAndSaveToFileW(LPCWSTR pwszFileName, int format)
{
    if (!isInited() || pwszFileName == nullptr)
        return false;

    // 与 D3DXIMAGE_FILEFORMAT 数值对应：
    // 1=BMP, 2=JPG, 3=PNG, 4=DDS, 5=TGA
    GUID containerFormat = GUID_ContainerFormatPng;
    switch (format)
    {
    case 1: containerFormat = GUID_ContainerFormatBmp;  break;
    case 2: containerFormat = GUID_ContainerFormatJpeg; break;
    case 3: containerFormat = GUID_ContainerFormatPng;  break;
    case 4: containerFormat = GUID_ContainerFormatPng;  break; // DDS -> PNG
    case 5: containerFormat = GUID_ContainerFormatPng;  break; // TGA -> PNG
    default: containerFormat = GUID_ContainerFormatPng; break;
    }

    bool mapped = false;
    bool ok = false;
    D3D11_MAPPED_SUBRESOURCE mappedRes = {};
    UINT w = 0, h = 0, cx = 0, cy = 0;

    do
    {
        if (!acquireFrameAndMap(mappedRes, w, h, cx, cy)) break;
        mapped = true;

        drawCursorToMapped((uint8_t*)mappedRes.pData, (int)mappedRes.RowPitch, w, h);

        ok = saveMappedToFileW((const uint8_t*)mappedRes.pData,
            (int)mappedRes.RowPitch, w, h,
            pwszFileName, containerFormat);
    } while (false);

    if (mapped) releaseFrameAndUnmap();
    return ok;
}

bool ScreenCapture::capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen,
    LPBYTE* pResult, UINT* cursorX, UINT* cursorY,
    AllocMemCallback allocator, void* param)
{
    if (!isInited()) return false;
    if (allocator == nullptr || pByteLen == nullptr) return false;

    bool success = false;
    bool mapped = false;
    D3D11_MAPPED_SUBRESOURCE mappedRes = {};
    UINT frameW = 0, frameH = 0;
    UINT curX = 0, curY = 0;
    std::vector<uint8_t> h264Data;

    do
    {
        if (!acquireFrameAndMap(mappedRes, frameW, frameH, curX, curY)) break;
        mapped = true;

        if (cursorX) *cursorX = curX;
        if (cursorY) *cursorY = curY;

        drawCursorToMapped((uint8_t*)mappedRes.pData, (int)mappedRes.RowPitch,
            frameW, frameH);

        if (!ensureEncoder((int)frameW, (int)frameH)) break;

        if (desc != nullptr)
        {
            desc->Width = (UINT)encWidth;
            desc->Height = (UINT)encHeight;
        }

        if (pResult == nullptr) break;

        if (!scaleMappedToFrame((const uint8_t*)mappedRes.pData,
            (int)mappedRes.RowPitch,
            (int)frameW, (int)frameH))
            break;

        releaseFrameAndUnmap();
        mapped = false;

        if (!encodeFrameToH264(h264Data)) break;
        if (h264Data.empty()) break;

        *pByteLen = (bytelen_t)h264Data.size();
        *pResult = allocator(*pByteLen, param);
        if (*pResult == nullptr) break;

        memcpy(*pResult, h264Data.data(), h264Data.size());
        success = true;
    } while (false);

    if (mapped) releaseFrameAndUnmap();
    return success;
}

void ScreenCapture::deinit()
{
    releaseEncoder();

    if (pStagingTex != nullptr) { pStagingTex->Release(); pStagingTex = nullptr; }
    if (pDuplication != nullptr) { pDuplication->Release(); pDuplication = nullptr; }
    if (pContext != nullptr) { pContext->Release();    pContext = nullptr; }
    if (pDevice != nullptr) { pDevice->Release();     pDevice = nullptr; }
}

ScreenCapture::~ScreenCapture() { deinit(); }

// =====================================================================
// 消息封装
// =====================================================================

bool ScreenImageTransHelper::fillMessageWithImage(Message& msg,
    ScreenCapture& capturer)
{
    bytelen_t byteLen = 0;
    D3DSURFACE_DESC dest = {};
    uint32_t cursorX = 0, cursorY = 0;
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
        if (pWidth)  *pWidth = pFront[0];
        if (pHeight) *pHeight = pFront[1];
        if (pX)      *pX = pFront[2];
        if (pY)      *pY = pFront[3];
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