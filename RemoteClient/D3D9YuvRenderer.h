// D3D9YuvRenderer.h —— D3D9 下去掉 CPU 色彩转换的 YUV420 -> RGB 渲染器。
//
// D3D9 没有可渲染的 YUV420 纹理格式，所以这里把 NV12/YUV420P 当作普通亮度纹理
// 上传，再由 pixel shader 完成 YUV -> RGB，最终直接渲染到 RGB 后台缓冲。
//
// 注意：这条 GPU 路径输出的是 RGB 后台缓冲，不再经过 D3DFMT_YUY2 离屏表面。
// 纹理使用动态 D3DPOOL_DEFAULT，创建失败时会退回 D3DPOOL_MANAGED。
#pragma once

#include <d3d9.h>

#include <cstdint>


class D3D9YuvRenderer
{
public:
    D3D9YuvRenderer() = default;
    ~D3D9YuvRenderer();

    D3D9YuvRenderer(const D3D9YuvRenderer&) = delete;
    D3D9YuvRenderer& operator=(const D3D9YuvRenderer&) = delete;

    bool Init(IDirect3DDevice9* device);
    void Release();

    bool IsReady() const;

    // nv12=true:
    //   y  = Y 平面；uv = 交错 UV 平面（每 texel 2 字节，低字节 U、高字节 V）。
    // nv12=false:
    //   y  = Y 平面；uv = U 平面；v = V 平面（每 texel 1 字节）。
    // 所有平面都按 width/height 紧密排列（行跨度分别为 width、width/2）。
    bool Render(const uint8_t* y, const uint8_t* uv, const uint8_t* v,
        int width, int height, bool nv12);

private:
    bool CompileShaders();
    void ReleaseShaders();
    void ReleaseTextures();
    bool EnsureTextures(int width, int height, bool nv12);
    bool CreateTextures(int width, int height, bool nv12, bool dynamic);
    bool EnsureSourceTarget(int width, int height);
    void ReleaseSourceTarget();
    bool Upload(const uint8_t* y, const uint8_t* uv, const uint8_t* v,
        int width, int height, bool nv12);
    bool Draw(int destWidth, int destHeight, bool nv12);
    bool DrawScaled(int destWidth, int destHeight);

    static IDirect3DPixelShader9* CompileShader(IDirect3DDevice9* device,
        const char* source, const char* name, const char* target);

    IDirect3DDevice9* m_device = nullptr;
    IDirect3DPixelShader9* m_shaderNV12 = nullptr;
    IDirect3DPixelShader9* m_shaderI420 = nullptr;
    IDirect3DPixelShader9* m_shaderScale = nullptr;

    IDirect3DTexture9* m_texY = nullptr;
    IDirect3DTexture9* m_texU = nullptr;
    IDirect3DTexture9* m_texV = nullptr;

    IDirect3DTexture9* m_sourceRT = nullptr;
    IDirect3DSurface9* m_sourceSurface = nullptr;

    int m_texWidth = 0;
    int m_texHeight = 0;
    int m_sourceWidth = 0;
    int m_sourceHeight = 0;
    bool m_texNV12 = false;
    bool m_dynamicTextures = false;
};
