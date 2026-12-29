// ScreenCapture.h
#ifndef __SCREEN_CAPTURE_H
#define __SCREEN_CAPTURE_H

#include <Windows.h>
#include <d3d9.h>
#include <d3d11.h>
#include <DXGIType.h>
#include <dxgi1_2.h>
#include <cstdint>
#include <vector>
#include "Protocols.h"
#include "GpuYuvConverter.h"

struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;

class ScreenCapture
{
    // --- DXGI / D3D11 ---
    ID3D11Device* pDevice;
    ID3D11DeviceContext* pContext;
    IDXGIOutputDuplication* pDuplication;
    ID3D11Texture2D* pStagingTex;   // CPU 可读写的 staging texture

    // --- 编码器 ---
    AVCodecContext* pCodecCtx;
    AVFrame* pFrame;
    AVPacket* pPacket;
    SwsContext* pSwsCtx;

    int srcWidth;
    int srcHeight;
    int encWidth;
    int encHeight;
    int64_t nextPts;
    const char* activeEncoderName;
    GpuYuvConverter gpuConverter;
    bool gpuConvertReady;
    bool gpuConvertFailedLogged;

    ScreenCapture()
        : pDevice(NULL)
        , pContext(NULL)
        , pDuplication(NULL)
        , pStagingTex(NULL)
        , pCodecCtx(NULL)
        , pFrame(NULL)
        , pPacket(NULL)
        , pSwsCtx(NULL)
        , srcWidth(0)
        , srcHeight(0)
        , encWidth(0)
        , encHeight(0)
        , nextPts(0)
        , activeEncoderName(NULL)
        , gpuConvertReady(false)
        , gpuConvertFailedLogged(false)
    {
    }

    // --- 内部辅助 ---
    bool initEncoder(int width, int height);
    void releaseEncoder();
    bool ensureEncoder(int width, int height);

    // 采集一帧并 Map 到 CPU，同时返回光标坐标。
    bool acquireFrameAndMap(D3D11_MAPPED_SUBRESOURCE& mapped,
        UINT& outWidth, UINT& outHeight,
        UINT& cursorX, UINT& cursorY);
    void releaseFrameAndUnmap();

    // 在已 Map 的内存上绘制光标（就地混合）
    void drawCursorToMapped(uint8_t* dst, int pitch, UINT width, UINT height);

    // BGRA → 编码器 pix_fmt 缩放
    bool scaleMappedToFrame(const uint8_t* data, int pitch, int width, int height);

    // 编码一帧，输出 Annex-B 字节流
    bool encodeFrameToH264(std::vector<uint8_t>& out);

    // WIC 保存图片
    bool saveMappedToFileW(const uint8_t* data, int pitch,
        UINT width, UINT height,
        LPCWSTR fileName, GUID containerFormat);

public:
    static ScreenCapture& getInstance()
    {
        static ScreenCapture capturer;
        return capturer;
    }

    using AllocMemCallback = LPBYTE(*)(bytelen_t byteLen, void* param);

    bool init();
    bool isInited();
    // 与 D3DXIMAGE_FILEFORMAT 数值对应：
    // 1=BMP, 2=JPG, 3=PNG, 4=DDS, 5=TGA
    bool captureAndSaveToFileW(LPCWSTR pwszFileName, int format);
    bool capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen, LPBYTE* pResult,
        UINT* cursorX, UINT* cursorY,
        AllocMemCallback allocator, void* param);
    void deinit();
    ~ScreenCapture();
};

// 截图图像数据帮助类
class ScreenImageTransHelper
{
public:
    static bool fillMessageWithImage(Message& msg, ScreenCapture& capturer);
    static bool getFrontInfoInMessage(Message& msg, int32_t* pWidth, int32_t* pHeight,
        int32_t* pX, int32_t* pY);
    static void* getImageRawDataInMessage(Message& msg, bytelen_t* pByteLen);

private:
    static uint8_t* messageAllocCallback(bytelen_t byteLen, void* param);
};

#endif