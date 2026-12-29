#include "GpuYuvConverter.h"
#include "dbgprint.h"

#include <d3dcompiler.h>
#include <cstdio>
#include <cstring>

extern "C"
{
#include <libavutil/frame.h>
#include <libavutil/pixfmt.h>
}

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace
{
    template <typename T>
    void SafeRelease(T*& p)
    {
        if (p != nullptr)
        {
            p->Release();
            p = nullptr;
        }
    }

    const char kConvertShader[] =
        "cbuffer Cb : register(b0) { uint dstW; uint dstH; };\n"
        "Texture2D<float4> gSrc : register(t0);\n"
        "SamplerState gSmp : register(s0);\n"
        "RWTexture2D<float> gY : register(u0);\n"
        "RWTexture2D<float> gU : register(u1);\n"
        "RWTexture2D<float> gV : register(u2);\n"
        "[numthreads(8, 8, 1)]\n"
        "void main(uint3 tid : SV_DispatchThreadID)\n"
        "{\n"
        "    uint2 base = tid.xy * 2;\n"
        "    if (base.x >= dstW || base.y >= dstH) return;\n"
        "    float2 invDst = float2(1.0 / (float)dstW, 1.0 / (float)dstH);\n"
        "    float2 p0 = (float2((float)base.x, (float)base.y) + float2(0.5, 0.5)) * invDst;\n"
        "    float2 p1 = (float2((float)base.x + 1.0, (float)base.y) + float2(0.5, 0.5)) * invDst;\n"
        "    float2 p2 = (float2((float)base.x, (float)base.y + 1.0) + float2(0.5, 0.5)) * invDst;\n"
        "    float2 p3 = (float2((float)base.x + 1.0, (float)base.y + 1.0) + float2(0.5, 0.5)) * invDst;\n"
        "    float3 c0 = gSrc.SampleLevel(gSmp, p0, 0).rgb;\n"
        "    float3 c1 = gSrc.SampleLevel(gSmp, p1, 0).rgb;\n"
        "    float3 c2 = gSrc.SampleLevel(gSmp, p2, 0).rgb;\n"
        "    float3 c3 = gSrc.SampleLevel(gSmp, p3, 0).rgb;\n"
        "    float3 yc = float3(0.2568, 0.5041, 0.0979);\n"
        "    float3 uc = float3(-0.1482, -0.2910, 0.4392);\n"
        "    float3 vc = float3(0.4392, -0.3678, -0.0714);\n"
        "    float yo = 16.0 / 255.0;\n"
        "    float co = 128.0 / 255.0;\n"
        "    gY[base] = saturate(dot(c0, yc) + yo);\n"
        "    gY[base + uint2(1, 0)] = saturate(dot(c1, yc) + yo);\n"
        "    gY[base + uint2(0, 1)] = saturate(dot(c2, yc) + yo);\n"
        "    gY[base + uint2(1, 1)] = saturate(dot(c3, yc) + yo);\n"
        "    float3 avg = (c0 + c1 + c2 + c3) * 0.25;\n"
        "    gU[tid.xy] = saturate(dot(avg, uc) + co);\n"
        "    gV[tid.xy] = saturate(dot(avg, vc) + co);\n"
        "}\n";
}

GpuYuvConverter::GpuYuvConverter()
    : m_device(nullptr)
    , m_context(nullptr)
    , m_shader(nullptr)
    , m_sampler(nullptr)
    , m_cb(nullptr)
    , m_srcTex(nullptr)
    , m_srcSrv(nullptr)
    , m_yTex(nullptr)
    , m_uTex(nullptr)
    , m_vTex(nullptr)
    , m_yUav(nullptr)
    , m_uUav(nullptr)
    , m_vUav(nullptr)
    , m_yStaging(nullptr)
    , m_uStaging(nullptr)
    , m_vStaging(nullptr)
    , m_srcWidth(0)
    , m_srcHeight(0)
    , m_dstWidth(0)
    , m_dstHeight(0)
{
}

GpuYuvConverter::~GpuYuvConverter()
{
    Release();
}

void GpuYuvConverter::ReleaseFrameResources()
{
    SafeRelease(m_yStaging);
    SafeRelease(m_uStaging);
    SafeRelease(m_vStaging);
    SafeRelease(m_yTex);
    SafeRelease(m_uTex);
    SafeRelease(m_vTex);
    SafeRelease(m_yUav);
    SafeRelease(m_uUav);
    SafeRelease(m_vUav);
    SafeRelease(m_srcSrv);
    SafeRelease(m_srcTex);

    m_srcWidth = 0;
    m_srcHeight = 0;
    m_dstWidth = 0;
    m_dstHeight = 0;
}

void GpuYuvConverter::Release()
{
    ReleaseFrameResources();
    SafeRelease(m_shader);
    SafeRelease(m_sampler);
    SafeRelease(m_cb);
    SafeRelease(m_context);
    SafeRelease(m_device);
}

bool GpuYuvConverter::CompileShader()
{
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;

    HRESULT hr = D3DCompile(
        kConvertShader, std::strlen(kConvertShader), "GpuYuvConverter",
        nullptr, nullptr, "main", "cs_5_0", 0, 0, &code, &errors);

    if (FAILED(hr))
    {
        if (errors != nullptr)
        {
            dbgprintf("GpuYuvConverter shader compile failed: %s\n",
                (const char*)errors->GetBufferPointer());
        }
        else
        {
            dbgprintf("GpuYuvConverter shader compile failed: 0x%08X\n",
                (unsigned)hr);
        }
        SafeRelease(errors);
        SafeRelease(code);
        return false;
    }

    if (FAILED(m_device->CreateComputeShader(
        code->GetBufferPointer(), code->GetBufferSize(), nullptr, &m_shader)))
    {
        dbgprintf("GpuYuvConverter CreateComputeShader failed\n");
        SafeRelease(errors);
        SafeRelease(code);
        return false;
    }

    SafeRelease(errors);
    SafeRelease(code);
    return true;
}

bool GpuYuvConverter::Init(ID3D11Device* device, ID3D11DeviceContext* context)
{
    Release();

    if (device != nullptr)
    {
        m_device = device;
        m_device->AddRef();

        if (context != nullptr)
        {
            m_context = context;
            m_context->AddRef();
        }
        else
        {
            m_device->GetImmediateContext(&m_context);
        }
    }
    else
    {
        // The D3D9 server still includes the June 2010 DirectX SDK, whose
        // d3dcommon.h does not define D3D_FEATURE_LEVEL_11_1. Request it by value
        // so the converter can use typed R8 UAVs on modern Windows, then fall
        // back to 11.0 when 11.1 is unavailable.
        D3D_FEATURE_LEVEL levels[] = {
            (D3D_FEATURE_LEVEL)0xb100,
            D3D_FEATURE_LEVEL_11_0,
        };

        HRESULT hr = D3D11CreateDevice(
            nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 2, D3D11_SDK_VERSION,
            &m_device, nullptr, &m_context);

        if (FAILED(hr) || m_device == nullptr || m_context == nullptr)
        {
            dbgprintf("GpuYuvConverter D3D11CreateDevice failed: 0x%08X\n",
                (unsigned)hr);
            Release();
            return false;
        }
    }

    if (m_device == nullptr || m_context == nullptr)
    {
        dbgprintf("GpuYuvConverter has no D3D11 device/context\n");
        Release();
        return false;
    }

    if (m_device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0)
    {
        dbgprintf("GpuYuvConverter requires D3D feature level 11.0\n");
        Release();
        return false;
    }

    if (!CompileShader())
    {
        Release();
        return false;
    }

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_device->CreateSamplerState(&sd, &m_sampler)))
    {
        dbgprintf("GpuYuvConverter CreateSamplerState failed\n");
        Release();
        return false;
    }

    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 16;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_device->CreateBuffer(&bd, nullptr, &m_cb)))
    {
        dbgprintf("GpuYuvConverter CreateBuffer failed\n");
        Release();
        return false;
    }

    return true;
}

bool GpuYuvConverter::EnsureFrameResources(
    int srcWidth, int srcHeight, int dstWidth, int dstHeight)
{
    if (m_srcWidth == srcWidth && m_srcHeight == srcHeight &&
        m_dstWidth == dstWidth && m_dstHeight == dstHeight &&
        m_srcTex != nullptr && m_yTex != nullptr)
        return true;

    ReleaseFrameResources();

    D3D11_TEXTURE2D_DESC srcDesc = {};
    srcDesc.Width = (UINT)srcWidth;
    srcDesc.Height = (UINT)srcHeight;
    srcDesc.MipLevels = 1;
    srcDesc.ArraySize = 1;
    srcDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    srcDesc.SampleDesc.Count = 1;
    srcDesc.Usage = D3D11_USAGE_DYNAMIC;
    srcDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    srcDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(m_device->CreateTexture2D(&srcDesc, nullptr, &m_srcTex)) ||
        FAILED(m_device->CreateShaderResourceView(m_srcTex, nullptr, &m_srcSrv)))
    {
        dbgprintf("GpuYuvConverter create source texture failed\n");
        ReleaseFrameResources();
        return false;
    }

    auto createPlane = [this](UINT width, UINT height,
        ID3D11Texture2D** tex,
        ID3D11UnorderedAccessView** uav,
        ID3D11Texture2D** staging) -> bool
    {
        D3D11_TEXTURE2D_DESC td = {};
        td.Width = width;
        td.Height = height;
        td.MipLevels = 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_R8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_UNORDERED_ACCESS;

        if (FAILED(m_device->CreateTexture2D(&td, nullptr, tex)) ||
            FAILED(m_device->CreateUnorderedAccessView(*tex, nullptr, uav)))
            return false;

        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(m_device->CreateTexture2D(&td, nullptr, staging)))
            return false;

        return true;
    };

    const UINT yw = (UINT)dstWidth;
    const UINT yh = (UINT)dstHeight;
    const UINT cw = (UINT)(dstWidth / 2);
    const UINT ch = (UINT)(dstHeight / 2);

    if (!createPlane(yw, yh, &m_yTex, &m_yUav, &m_yStaging) ||
        !createPlane(cw, ch, &m_uTex, &m_uUav, &m_uStaging) ||
        !createPlane(cw, ch, &m_vTex, &m_vUav, &m_vStaging))
    {
        dbgprintf("GpuYuvConverter create output texture failed\n");
        ReleaseFrameResources();
        return false;
    }

    m_srcWidth = srcWidth;
    m_srcHeight = srcHeight;
    m_dstWidth = dstWidth;
    m_dstHeight = dstHeight;
    return true;
}

bool GpuYuvConverter::Convert(const uint8_t* bgra, int srcPitch,
    int srcWidth, int srcHeight, AVFrame* dst)
{
    if (!IsReady() || bgra == nullptr || dst == nullptr)
        return false;

    if (srcWidth <= 0 || srcHeight <= 0 || srcPitch < srcWidth * 4)
        return false;

    const int dstWidth = dst->width;
    const int dstHeight = dst->height;
    if (dstWidth <= 0 || dstHeight <= 0 ||
        (dstWidth & 1) != 0 || (dstHeight & 1) != 0)
        return false;

    const bool nv12 =
        dst->format == AV_PIX_FMT_NV12;
    const bool yuv420p =
        dst->format == AV_PIX_FMT_YUV420P;
    if (!nv12 && !yuv420p)
        return false;

    if (av_frame_make_writable(dst) < 0)
        return false;

    if (dst->data[0] == nullptr || dst->linesize[0] < dstWidth)
        return false;

    const int cw = dstWidth / 2;
    const int ch = dstHeight / 2;

    if (nv12)
    {
        if (dst->data[1] == nullptr || dst->linesize[1] < dstWidth)
            return false;
    }
    else
    {
        if (dst->data[1] == nullptr || dst->data[2] == nullptr ||
            dst->linesize[1] < cw || dst->linesize[2] < cw)
            return false;
    }

    if (!EnsureFrameResources(srcWidth, srcHeight, dstWidth, dstHeight))
        return false;

    D3D11_MAPPED_SUBRESOURCE mappedSource = {};
    if (FAILED(m_context->Map(m_srcTex, 0, D3D11_MAP_WRITE_DISCARD,
        0, &mappedSource)))
        return false;

    for (int y = 0; y < srcHeight; ++y)
    {
        std::memcpy(
            (uint8_t*)mappedSource.pData + (size_t)y * mappedSource.RowPitch,
            bgra + (size_t)y * srcPitch,
            (size_t)srcWidth * 4);
    }
    m_context->Unmap(m_srcTex, 0);

    D3D11_MAPPED_SUBRESOURCE mappedCb = {};
    if (FAILED(m_context->Map(m_cb, 0, D3D11_MAP_WRITE_DISCARD,
        0, &mappedCb)))
        return false;

    UINT dims[4] = { (UINT)dstWidth, (UINT)dstHeight, 0, 0 };
    std::memcpy(mappedCb.pData, dims, sizeof(dims));
    m_context->Unmap(m_cb, 0);

    m_context->CSSetShader(m_shader, nullptr, 0);
    m_context->CSSetShaderResources(0, 1, &m_srcSrv);

    ID3D11UnorderedAccessView* uavs[3] = { m_yUav, m_uUav, m_vUav };
    m_context->CSSetUnorderedAccessViews(0, 3, uavs, nullptr);
    m_context->CSSetSamplers(0, 1, &m_sampler);
    m_context->CSSetConstantBuffers(0, 1, &m_cb);

    const UINT groupsX = (UINT)((dstWidth / 2 + 7) / 8);
    const UINT groupsY = (UINT)((dstHeight / 2 + 7) / 8);
    m_context->Dispatch(groupsX, groupsY, 1);

    ID3D11UnorderedAccessView* nullUavs[3] = {};
    m_context->CSSetUnorderedAccessViews(0, 3, nullUavs, nullptr);
    ID3D11ShaderResourceView* nullSrv = nullptr;
    m_context->CSSetShaderResources(0, 1, &nullSrv);

    m_context->CopyResource(m_yStaging, m_yTex);
    m_context->CopyResource(m_uStaging, m_uTex);
    m_context->CopyResource(m_vStaging, m_vTex);

    D3D11_MAPPED_SUBRESOURCE mappedY = {};
    if (FAILED(m_context->Map(m_yStaging, 0, D3D11_MAP_READ,
        0, &mappedY)))
        return false;

    D3D11_MAPPED_SUBRESOURCE mappedU = {};
    if (FAILED(m_context->Map(m_uStaging, 0, D3D11_MAP_READ,
        0, &mappedU)))
    {
        m_context->Unmap(m_yStaging, 0);
        return false;
    }

    D3D11_MAPPED_SUBRESOURCE mappedV = {};
    if (FAILED(m_context->Map(m_vStaging, 0, D3D11_MAP_READ,
        0, &mappedV)))
    {
        m_context->Unmap(m_uStaging, 0);
        m_context->Unmap(m_yStaging, 0);
        return false;
    }

    for (int y = 0; y < dstHeight; ++y)
    {
        std::memcpy(
            dst->data[0] + (size_t)y * dst->linesize[0],
            (const uint8_t*)mappedY.pData + (size_t)y * mappedY.RowPitch,
            (size_t)dstWidth);
    }

    if (nv12)
    {
        for (int y = 0; y < ch; ++y)
        {
            const uint8_t* uRow =
                (const uint8_t*)mappedU.pData + (size_t)y * mappedU.RowPitch;
            const uint8_t* vRow =
                (const uint8_t*)mappedV.pData + (size_t)y * mappedV.RowPitch;
            uint8_t* uvRow = dst->data[1] + (size_t)y * dst->linesize[1];
            for (int x = 0; x < cw; ++x)
            {
                uvRow[2 * x] = uRow[x];
                uvRow[2 * x + 1] = vRow[x];
            }
        }
    }
    else
    {
        for (int y = 0; y < ch; ++y)
        {
            std::memcpy(
                dst->data[1] + (size_t)y * dst->linesize[1],
                (const uint8_t*)mappedU.pData + (size_t)y * mappedU.RowPitch,
                (size_t)cw);
            std::memcpy(
                dst->data[2] + (size_t)y * dst->linesize[2],
                (const uint8_t*)mappedV.pData + (size_t)y * mappedV.RowPitch,
                (size_t)cw);
        }
    }

    m_context->Unmap(m_vStaging, 0);
    m_context->Unmap(m_uStaging, 0);
    m_context->Unmap(m_yStaging, 0);
    return true;
}
