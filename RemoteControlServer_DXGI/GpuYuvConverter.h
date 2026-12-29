#pragma once

#include <d3d11.h>
#include <cstdint>

struct AVFrame;

// Converts a BGRA desktop frame to NV12 or YUV420P using a D3D11 compute shader.
// The input is uploaded to a D3D11 texture and the result is read back into an
// FFmpeg AVFrame, so the server still feeds CPU frames to the encoder.
class GpuYuvConverter
{
public:
    GpuYuvConverter();
    ~GpuYuvConverter();

    GpuYuvConverter(const GpuYuvConverter&) = delete;
    GpuYuvConverter& operator=(const GpuYuvConverter&) = delete;

    // If device/context are null, an internal hardware D3D11 device is created.
    // If they are provided, the converter uses them without taking ownership.
    bool Init(ID3D11Device* device = nullptr, ID3D11DeviceContext* context = nullptr);
    void Release();

    bool IsReady() const { return m_shader != nullptr; }

    // bgra: tightly or pitch-padded BGRA8 source.
    // dst: AVFrame with format AV_PIX_FMT_NV12 or AV_PIX_FMT_YUV420P.
    // The destination width/height are taken from dst->width/dst->height.
    bool Convert(const uint8_t* bgra, int srcPitch,
        int srcWidth, int srcHeight, AVFrame* dst);

private:
    bool CompileShader();
    bool EnsureFrameResources(int srcWidth, int srcHeight, int dstWidth, int dstHeight);
    void ReleaseFrameResources();

    ID3D11Device* m_device;
    ID3D11DeviceContext* m_context;
    ID3D11ComputeShader* m_shader;
    ID3D11SamplerState* m_sampler;
    ID3D11Buffer* m_cb;

    ID3D11Texture2D* m_srcTex;
    ID3D11ShaderResourceView* m_srcSrv;

    ID3D11Texture2D* m_yTex;
    ID3D11Texture2D* m_uTex;
    ID3D11Texture2D* m_vTex;
    ID3D11UnorderedAccessView* m_yUav;
    ID3D11UnorderedAccessView* m_uUav;
    ID3D11UnorderedAccessView* m_vUav;

    ID3D11Texture2D* m_yStaging;
    ID3D11Texture2D* m_uStaging;
    ID3D11Texture2D* m_vStaging;

    int m_srcWidth;
    int m_srcHeight;
    int m_dstWidth;
    int m_dstHeight;
};
