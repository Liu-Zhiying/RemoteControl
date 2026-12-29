// D3D9YuvRenderer.cpp
#include "D3D9YuvRenderer.h"
#include "Server Files/dbgprint.h"
#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>

#pragma comment(lib, "d3dcompiler.lib")

// 0: 单 pass 直接把 YUV 渲染到后台缓冲，由纹理线性采样完成缩放（默认，优先帧率）。
// 1: 恢复两段式渲染（源分辨率 RT + 16-tap bicubic），画质更好但 GPU 开销高。
#ifndef REMOTE_CLIENT_D3D9_BICUBIC
#define REMOTE_CLIENT_D3D9_BICUBIC 0
#endif

D3D9YuvRenderer::~D3D9YuvRenderer()
{
    Release();
}

bool D3D9YuvRenderer::IsReady() const
{
    return m_device != nullptr &&
        m_shaderNV12 != nullptr &&
        m_shaderI420 != nullptr;
}
IDirect3DPixelShader9* D3D9YuvRenderer::CompileShader(
    IDirect3DDevice9* device, const char* source, const char* name, const char* target)
{
    if (device == nullptr || source == nullptr)
        return nullptr;

    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3DCompile(
        source, std::strlen(source), name,
        nullptr, nullptr, "main", target,
        0, 0, &code, &errors);

    if (FAILED(hr))
    {
        dbgprintf("D3D9YuvRenderer: shader '%s' compile failed (0x%08X): %s\n",
            name, (unsigned)hr,
            (errors != nullptr) ? static_cast<const char*>(errors->GetBufferPointer()) : "");
        if (code != nullptr) code->Release();
        if (errors != nullptr) errors->Release();
        return nullptr;
    }

    IDirect3DPixelShader9* shader = nullptr;
    hr = device->CreatePixelShader(
        static_cast<const DWORD*>(code->GetBufferPointer()), &shader);

    code->Release();
    if (errors != nullptr) errors->Release();

    if (FAILED(hr))
    {
        dbgprintf("D3D9YuvRenderer: CreatePixelShader('%s') failed: 0x%08X\n",
            name, (unsigned)hr);
        return nullptr;
    }
    return shader;
}

bool D3D9YuvRenderer::CompileShaders()
{
    // BT.601 limited range。H.264 8-bit 4:2:0 通常使用这一范围；
    // 若后续需要 BT.709，可在这里增加一组矩阵常量。
    static const char kShaderNV12[] =
        "sampler2D sY : register(s0);\n"
        "sampler2D sUV : register(s1);\n"
        "float4 main(float2 uv : TEXCOORD0) : COLOR\n"
        "{\n"
        "    float y = tex2D(sY, uv).r;\n"
        "    float2 uvg = tex2D(sUV, uv).ra;\n"
        "    float u = uvg.x;\n"
        "    float v = uvg.y;\n"
        "    y = (y - 16.0 / 255.0) * (255.0 / 219.0);\n"
        "    u = (u - 128.0 / 255.0) * (255.0 / 224.0);\n"
        "    v = (v - 128.0 / 255.0) * (255.0 / 224.0);\n"
        "    float3 rgb;\n"
        "    rgb.r = y + 1.402 * v;\n"
        "    rgb.g = y - 0.344136 * u - 0.714136 * v;\n"
        "    rgb.b = y + 1.772 * u;\n"
        "    return float4(saturate(rgb), 1.0);\n"
        "}\n";

    static const char kShaderI420[] =
        "sampler2D sY : register(s0);\n"
        "sampler2D sU : register(s1);\n"
        "sampler2D sV : register(s2);\n"
        "float4 main(float2 uv : TEXCOORD0) : COLOR\n"
        "{\n"
        "    float y = tex2D(sY, uv).r;\n"
        "    float u = tex2D(sU, uv).r;\n"
        "    float v = tex2D(sV, uv).r;\n"
        "    y = (y - 16.0 / 255.0) * (255.0 / 219.0);\n"
        "    u = (u - 128.0 / 255.0) * (255.0 / 224.0);\n"
        "    v = (v - 128.0 / 255.0) * (255.0 / 224.0);\n"
        "    float3 rgb;\n"
        "    rgb.r = y + 1.402 * v;\n"
        "    rgb.g = y - 0.344136 * u - 0.714136 * v;\n"
        "    rgb.b = y + 1.772 * u;\n"
        "    return float4(saturate(rgb), 1.0);\n"
        "}\n";

    static const char kShaderScale[] =
        "sampler2D sSrc : register(s0);\n"
        "float2 texelSize : register(c0);\n"
        "float4 main(float2 uv : TEXCOORD0) : COLOR\n"
        "{\n"
        "    float2 pos = uv / texelSize - 0.5;\n"
        "    float2 base = floor(pos);\n"
        "    float2 f = pos - base;\n"
        "    float fx2 = f.x * f.x; float fx3 = fx2 * f.x;\n"
        "    float fy2 = f.y * f.y; float fy3 = fy2 * f.y;\n"
        "    float wx[4];\n"
        "    wx[0] = -0.5 * fx3 + fx2 - 0.5 * f.x;\n"
        "    wx[1] = 1.5 * fx3 - 2.5 * fx2 + 1.0;\n"
        "    wx[2] = -1.5 * fx3 + 2.0 * fx2 + 0.5 * f.x;\n"
        "    wx[3] = 0.5 * fx3 - 0.5 * fx2;\n"
        "    float wy[4];\n"
        "    wy[0] = -0.5 * fy3 + fy2 - 0.5 * f.y;\n"
        "    wy[1] = 1.5 * fy3 - 2.5 * fy2 + 1.0;\n"
        "    wy[2] = -1.5 * fy3 + 2.0 * fy2 + 0.5 * f.y;\n"
        "    wy[3] = 0.5 * fy3 - 0.5 * fy2;\n"
        "    float4 sum = 0.0;\n"
        "    for (int j = 0; j < 4; ++j)\n"
        "    {\n"
        "        for (int i = 0; i < 4; ++i)\n"
        "        {\n"
        "            float2 c = (base + float2((float)i - 1.0, (float)j - 1.0) + 0.5) * texelSize;\n"
        "            sum += tex2D(sSrc, c) * wx[i] * wy[j];\n"
        "        }\n"
        "    }\n"
        "    return float4(saturate(sum.rgb), 1.0);\n"
        "}\n";

    m_shaderNV12 = CompileShader(m_device, kShaderNV12, "yuv_nv12", "ps_2_0");
    m_shaderI420 = CompileShader(m_device, kShaderI420, "yuv_i420", "ps_2_0");

    if (m_shaderNV12 == nullptr || m_shaderI420 == nullptr)
    {
        ReleaseShaders();
        return false;
    }

#if REMOTE_CLIENT_D3D9_BICUBIC
    // 可选的 bicubic 缩放着色器；不支持 ps_3_0 时回退到 StretchRect 线性过滤。
    m_shaderScale = CompileShader(m_device, kShaderScale, "yuv_scale", "ps_3_0");
#endif
    return true;
}

bool D3D9YuvRenderer::Init(IDirect3DDevice9* device)
{
    if (device == nullptr)
        return false;

    if (m_device == device && m_shaderNV12 != nullptr && m_shaderI420 != nullptr)
        return true;

    Release();
    m_device = device;

    if (!CompileShaders())
    {
        Release();
        return false;
    }
    return true;
}

void D3D9YuvRenderer::Release()
{
    ReleaseSourceTarget();
    ReleaseTextures();
    ReleaseShaders();
    m_device = nullptr;
}

void D3D9YuvRenderer::ReleaseShaders()
{
    if (m_shaderNV12 != nullptr) { m_shaderNV12->Release(); m_shaderNV12 = nullptr; }
    if (m_shaderI420 != nullptr) { m_shaderI420->Release(); m_shaderI420 = nullptr; }
    if (m_shaderScale != nullptr) { m_shaderScale->Release(); m_shaderScale = nullptr; }
}

void D3D9YuvRenderer::ReleaseTextures()
{
    if (m_texY != nullptr) { m_texY->Release(); m_texY = nullptr; }
    if (m_texU != nullptr) { m_texU->Release(); m_texU = nullptr; }
    if (m_texV != nullptr) { m_texV->Release(); m_texV = nullptr; }
    m_texWidth = 0;
    m_texHeight = 0;
    m_texNV12 = false;
    m_dynamicTextures = false;
}

void D3D9YuvRenderer::ReleaseSourceTarget()
{
    if (m_sourceSurface != nullptr) { m_sourceSurface->Release(); m_sourceSurface = nullptr; }
    if (m_sourceRT != nullptr) { m_sourceRT->Release(); m_sourceRT = nullptr; }
    m_sourceWidth = 0;
    m_sourceHeight = 0;
}

bool D3D9YuvRenderer::EnsureSourceTarget(int width, int height)
{
    if (m_sourceRT != nullptr && m_sourceSurface != nullptr &&
        m_sourceWidth == width && m_sourceHeight == height)
        return true;

    ReleaseSourceTarget();

    if (m_device == nullptr || width <= 0 || height <= 0)
        return false;

    if (FAILED(m_device->CreateTexture(
        (UINT)width, (UINT)height, 1, D3DUSAGE_RENDERTARGET,
        D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_sourceRT, nullptr)))
    {
        ReleaseSourceTarget();
        return false;
    }

    if (FAILED(m_sourceRT->GetSurfaceLevel(0, &m_sourceSurface)))
    {
        ReleaseSourceTarget();
        return false;
    }

    m_sourceWidth = width;
    m_sourceHeight = height;
    return true;
}

bool D3D9YuvRenderer::CreateTextures(int width, int height, bool nv12, bool dynamic)
{
    if (m_device == nullptr)
        return false;

    const DWORD usage = dynamic ? D3DUSAGE_DYNAMIC : 0;
    const D3DPOOL pool = dynamic ? D3DPOOL_DEFAULT : D3DPOOL_MANAGED;

    HRESULT hr = m_device->CreateTexture(
        (UINT)width, (UINT)height, 1, usage, D3DFMT_L8, pool, &m_texY, nullptr);
    if (FAILED(hr))
        return false;

    const UINT chromaWidth = (UINT)(width / 2);
    const UINT chromaHeight = (UINT)(height / 2);

    if (nv12)
    {
        hr = m_device->CreateTexture(
            chromaWidth, chromaHeight, 1, usage, D3DFMT_A8L8, pool, &m_texU, nullptr);
        if (FAILED(hr))
        {
            ReleaseTextures();
            return false;
        }
    }
    else
    {
        hr = m_device->CreateTexture(
            chromaWidth, chromaHeight, 1, usage, D3DFMT_L8, pool, &m_texU, nullptr);
        if (FAILED(hr))
        {
            ReleaseTextures();
            return false;
        }

        hr = m_device->CreateTexture(
            chromaWidth, chromaHeight, 1, usage, D3DFMT_L8, pool, &m_texV, nullptr);
        if (FAILED(hr))
        {
            ReleaseTextures();
            return false;
        }
    }

    m_dynamicTextures = dynamic;
    return true;
}

bool D3D9YuvRenderer::EnsureTextures(int width, int height, bool nv12)
{
    if (m_texY != nullptr &&
        m_texWidth == width && m_texHeight == height && m_texNV12 == nv12)
        return true;

    ReleaseTextures();

    if (width <= 0 || height <= 0 || (width & 1) || (height & 1))
        return false;

    // 动态纹理优先；部分驱动不支持 L8/A8L8 的动态纹理，退回可锁的 managed 纹理。
    if (!CreateTextures(width, height, nv12, true) &&
        !CreateTextures(width, height, nv12, false))
    {
        ReleaseTextures();
        return false;
    }

    m_texWidth = width;
    m_texHeight = height;
    m_texNV12 = nv12;
    return true;
}

bool D3D9YuvRenderer::Upload(const uint8_t* y, const uint8_t* uv, const uint8_t* v,
    int width, int height, bool nv12)
{
    if (y == nullptr || m_texY == nullptr)
        return false;
    if (nv12)
    {
        if (uv == nullptr || m_texU == nullptr)
            return false;
    }
    else
    {
        if (uv == nullptr || v == nullptr || m_texU == nullptr || m_texV == nullptr)
            return false;
    }

    const DWORD lockFlags = m_dynamicTextures ? D3DLOCK_DISCARD : 0;

    D3DLOCKED_RECT lr = {};
    if (FAILED(m_texY->LockRect(0, &lr, nullptr, lockFlags)))
        return false;
    for (int row = 0; row < height; ++row)
    {
        std::memcpy(
            static_cast<uint8_t*>(lr.pBits) + (size_t)row * lr.Pitch,
            y + (size_t)row * width,
            (size_t)width);
    }
    m_texY->UnlockRect(0);

    const int chromaHeight = height / 2;
    if (nv12)
    {
        if (FAILED(m_texU->LockRect(0, &lr, nullptr, lockFlags)))
            return false;
        for (int row = 0; row < chromaHeight; ++row)
        {
            // NV12 的 UV 平面每行有 width 字节（width/2 个 UV 对）。
            std::memcpy(
                static_cast<uint8_t*>(lr.pBits) + (size_t)row * lr.Pitch,
                uv + (size_t)row * width,
                (size_t)width);
        }
        m_texU->UnlockRect(0);
    }
    else
    {
        const int chromaWidth = width / 2;

        if (FAILED(m_texU->LockRect(0, &lr, nullptr, lockFlags)))
            return false;
        for (int row = 0; row < chromaHeight; ++row)
        {
            std::memcpy(
                static_cast<uint8_t*>(lr.pBits) + (size_t)row * lr.Pitch,
                uv + (size_t)row * chromaWidth,
                (size_t)chromaWidth);
        }
        m_texU->UnlockRect(0);

        if (FAILED(m_texV->LockRect(0, &lr, nullptr, lockFlags)))
            return false;
        for (int row = 0; row < chromaHeight; ++row)
        {
            std::memcpy(
                static_cast<uint8_t*>(lr.pBits) + (size_t)row * lr.Pitch,
                v + (size_t)row * chromaWidth,
                (size_t)chromaWidth);
        }
        m_texV->UnlockRect(0);
    }

    return true;
}

bool D3D9YuvRenderer::Draw(int destWidth, int destHeight, bool nv12)
{
    IDirect3DPixelShader9* shader = nv12 ? m_shaderNV12 : m_shaderI420;
    if (m_device == nullptr || shader == nullptr || destWidth <= 0 || destHeight <= 0)
        return false;

    if (FAILED(m_device->BeginScene()))
        return false;

    struct ScreenVertex
    {
        float x, y, z, rhw;
        float u, v;
    };

    const float w = (float)destWidth;
    const float h = (float)destHeight;
    const ScreenVertex quad[4] =
    {
        // Triangle strip 的顶点必须按 Z 字形交替排列：TL, TR, BL, BR。
        // 如果按外围顺序 TL, TR, BR, BL，两个三角形会重叠，左侧留下一个三角形空洞。
        // D3D9 的 XYZRHW 需要 -0.5 像素的 half-texel 偏移，纹理坐标 0..1 才能对齐
        // 到 texel 中心；否则 1:1 显示时也会被线性过滤模糊，白色文字亮度会下降。
        { -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f },
        { w - 0.5f, -0.5f, 0.0f, 1.0f, 1.0f, 0.0f },
        { -0.5f, h - 0.5f, 0.0f, 1.0f, 0.0f, 1.0f },
        { w - 0.5f, h - 0.5f, 0.0f, 1.0f, 1.0f, 1.0f },
    };

    HRESULT hr = S_OK;

    D3DVIEWPORT9 vp = { 0, 0, (DWORD)destWidth, (DWORD)destHeight, 0.0f, 1.0f };
    hr = m_device->SetViewport(&vp);
    if (FAILED(hr)) goto done;

    hr = m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_LIGHTING, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_COLORWRITEENABLE,
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
        D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if (FAILED(hr)) goto done;

    for (DWORD stage = 0; stage < 3; ++stage)
    {
        hr = m_device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        if (FAILED(hr)) goto done;
    }

    hr = m_device->SetTexture(0, m_texY);
    if (FAILED(hr)) goto done;
    hr = m_device->SetTexture(1, m_texU);
    if (FAILED(hr)) goto done;
    hr = m_device->SetTexture(2, nv12 ? nullptr : m_texV);
    if (FAILED(hr)) goto done;

    hr = m_device->SetVertexShader(nullptr);
    if (FAILED(hr)) goto done;
    hr = m_device->SetPixelShader(shader);
    if (FAILED(hr)) goto done;
    hr = m_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    if (FAILED(hr)) goto done;

    hr = m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(ScreenVertex));

done:
    {
        HRESULT endHr = m_device->EndScene();
        if (SUCCEEDED(hr))
            hr = endHr;
    }
    return SUCCEEDED(hr);
}

bool D3D9YuvRenderer::DrawScaled(int destWidth, int destHeight)
{
    if (m_device == nullptr || m_shaderScale == nullptr || m_sourceRT == nullptr ||
        m_sourceWidth <= 0 || m_sourceHeight <= 0 ||
        destWidth <= 0 || destHeight <= 0)
        return false;

    if (FAILED(m_device->BeginScene()))
        return false;

    struct ScreenVertex
    {
        float x, y, z, rhw;
        float u, v;
    };

    const float w = (float)destWidth;
    const float h = (float)destHeight;
    const ScreenVertex quad[4] =
    {
        { -0.5f, -0.5f, 0.0f, 1.0f, 0.0f, 0.0f },
        { w - 0.5f, -0.5f, 0.0f, 1.0f, 1.0f, 0.0f },
        { -0.5f, h - 0.5f, 0.0f, 1.0f, 0.0f, 1.0f },
        { w - 0.5f, h - 0.5f, 0.0f, 1.0f, 1.0f, 1.0f },
    };

    HRESULT hr = S_OK;

    D3DVIEWPORT9 vp = { 0, 0, (DWORD)destWidth, (DWORD)destHeight, 0.0f, 1.0f };
    hr = m_device->SetViewport(&vp);
    if (FAILED(hr)) goto done;

    hr = m_device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_LIGHTING, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_COLORWRITEENABLE,
        D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
        D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);
    if (FAILED(hr)) goto done;
    hr = m_device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if (FAILED(hr)) goto done;

    for (DWORD stage = 0; stage < 3; ++stage)
    {
        hr = m_device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        if (FAILED(hr)) goto done;
        hr = m_device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        if (FAILED(hr)) goto done;
    }

    hr = m_device->SetTexture(0, m_sourceRT);
    if (FAILED(hr)) goto done;
    hr = m_device->SetTexture(1, nullptr);
    if (FAILED(hr)) goto done;
    hr = m_device->SetTexture(2, nullptr);
    if (FAILED(hr)) goto done;

    const float texelSize[4] = {
        1.0f / (float)m_sourceWidth,
        1.0f / (float)m_sourceHeight,
        0.0f,
        0.0f
    };
    hr = m_device->SetPixelShaderConstantF(0, texelSize, 1);
    if (FAILED(hr)) goto done;

    hr = m_device->SetVertexShader(nullptr);
    if (FAILED(hr)) goto done;
    hr = m_device->SetPixelShader(m_shaderScale);
    if (FAILED(hr)) goto done;
    hr = m_device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    if (FAILED(hr)) goto done;

    hr = m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(ScreenVertex));

done:
    {
        HRESULT endHr = m_device->EndScene();
        if (SUCCEEDED(hr))
            hr = endHr;
    }
    return SUCCEEDED(hr);
}

bool D3D9YuvRenderer::Render(const uint8_t* y, const uint8_t* uv, const uint8_t* v,
    int width, int height, bool nv12)
{
    if (!IsReady() || y == nullptr || width <= 0 || height <= 0)
        return false;

    if (!EnsureTextures(width, height, nv12))
        return false;

    if (!Upload(y, uv, v, width, height, nv12))
        return false;

    IDirect3DSurface9* oldRT = nullptr;
    if (FAILED(m_device->GetRenderTarget(0, &oldRT)) || oldRT == nullptr)
        return false;

    D3DSURFACE_DESC oldDesc = {};
    if (FAILED(oldRT->GetDesc(&oldDesc)) ||
        oldDesc.Width == 0 || oldDesc.Height == 0)
    {
        oldRT->Release();
        return false;
    }

    bool ok = false;

#if REMOTE_CLIENT_D3D9_BICUBIC
    if (oldDesc.Width != (UINT)width || oldDesc.Height != (UINT)height)
    {
        // 高质量路径：源分辨率 YUV->RGB，再用 bicubic 缩放到后台缓冲。
        if (EnsureSourceTarget(width, height) &&
            SUCCEEDED(m_device->SetRenderTarget(0, m_sourceSurface)))
        {
            if (Draw(width, height, nv12) &&
                SUCCEEDED(m_device->SetRenderTarget(0, oldRT)))
            {
                if (m_shaderScale != nullptr &&
                    DrawScaled((int)oldDesc.Width, (int)oldDesc.Height))
                {
                    ok = true;
                }
                else
                {
                    RECT src = { 0, 0, width, height };
                    if (SUCCEEDED(m_device->StretchRect(
                        m_sourceSurface, &src, oldRT, nullptr, D3DTEXF_LINEAR)))
                        ok = true;
                }
            }
        }
    }
    else
    {
        if (Draw((int)oldDesc.Width, (int)oldDesc.Height, nv12))
            ok = true;
    }
#else
    // 优先帧率：单 pass 直接渲染到后台缓冲，由纹理线性采样完成缩放。
    if (Draw((int)oldDesc.Width, (int)oldDesc.Height, nv12))
        ok = true;
#endif

    // 无论成功失败都恢复调用方原来的 render target。
    m_device->SetRenderTarget(0, oldRT);
    oldRT->Release();
    return ok;
}

