// ScreenCapture.h
#ifndef __SCREEN_CAPTURE_H
#define __SCREEN_CAPTURE_H

#include <d3d9.h>
#include <Windows.h>
#include <d3dx9tex.h>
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
    IDirect3D9* pDirectXObj;
    IDirect3DDevice9* pDevice;
    IDirect3DSurface9* pSurface;

    AVCodecContext* pCodecCtx;
    AVFrame* pFrame;
    AVPacket* pPacket;
    SwsContext* pSwsCtx;

    int srcWidth;
    int srcHeight;
    int encWidth;
    int encHeight;
    int64_t nextPts;
    const char* activeEncoderName;   // 当前使用的编码器名，便于日志
    GpuYuvConverter gpuConverter;
    bool gpuConvertReady;
    bool gpuConvertFailedLogged;

    ScreenCapture()
        : pDirectXObj(NULL)
        , pDevice(NULL)
        , pSurface(NULL)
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

    bool DrawCursor(UINT* corsorX, UINT* cursorY);
    bool initEncoder(int width, int height);
    void releaseEncoder();
    bool ensureEncoder(int width, int height);
    bool scaleSurfaceToFrame(const D3DLOCKED_RECT& lockRectInfo, const D3DSURFACE_DESC& desc);
    bool encodeFrameToH264(std::vector<uint8_t>& out);

public:
    static ScreenCapture& getInstance()
    {
        static ScreenCapture capturer;
        return capturer;
    }

    using AllocMemCallback = LPBYTE(*)(bytelen_t byteLen, void* param);

    bool init();
    bool isInited();
    bool captureAndSaveToFileW(LPCWSTR pwszFileName, D3DXIMAGE_FILEFORMAT format);
    bool capture(D3DSURFACE_DESC* desc, bytelen_t* pByteLen, LPBYTE* pResult,
        UINT* cursorX, UINT* cursorY, AllocMemCallback allocator, void* param);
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