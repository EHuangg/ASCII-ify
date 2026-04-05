#include "ascii_renderer.h"

#include <algorithm>
#include <array>
#include <d3dcompiler.h>
#include <string>
#include <vector>
#include <windows.h>

using Microsoft::WRL::ComPtr;

namespace {
constexpr UINT kApproxCellWidth = 8;
constexpr UINT kApproxCellHeight = 12;

constexpr char kVertexShaderSource[] = R"(
cbuffer FrameConstants : register(b0)
{
    float2 OutputSize;
    float2 SourceSize;
    uint2 GridSize;
    uint GlyphCount;
    uint Padding0;
    float2 InvGridSize;
    float2 CellPixelSize;
    float CenterMarkerSize;
    float CenterMarkerThickness;
    float2 Padding1;
}

struct VSOut
{
    float4 position : SV_Position;
    float2 localUv : TEXCOORD0;
    float2 cellUvMin : TEXCOORD1;
    float2 cellUvMax : TEXCOORD2;
};

VSOut main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    static const float2 quad[6] =
    {
        float2(0.0, 0.0),
        float2(1.0, 0.0),
        float2(0.0, 1.0),
        float2(1.0, 0.0),
        float2(1.0, 1.0),
        float2(0.0, 1.0)
    };

    const uint column = instanceId % GridSize.x;
    const uint row = instanceId / GridSize.x;

    const float2 localUv = quad[vertexId];
    const float2 cellUvMin = float2(column, row) * InvGridSize;
    const float2 cellUvMax = float2(column + 1, row + 1) * InvGridSize;
    const float2 screenUv = lerp(cellUvMin, cellUvMax, localUv);

    VSOut output;
    output.position = float4(screenUv.x * 2.0f - 1.0f, 1.0f - screenUv.y * 2.0f, 0.0f, 1.0f);
    output.localUv = localUv;
    output.cellUvMin = cellUvMin;
    output.cellUvMax = cellUvMax;
    return output;
}
)";

constexpr char kPixelShaderSource[] = R"(
cbuffer FrameConstants : register(b0)
{
    float2 OutputSize;
    float2 SourceSize;
    uint2 GridSize;
    uint GlyphCount;
    uint Padding0;
    float2 InvGridSize;
    float2 CellPixelSize;
    float CenterMarkerSize;
    float CenterMarkerThickness;
    float2 Padding1;
}

Texture2D SourceTexture : register(t0);
Texture2D GlyphAtlas : register(t1);

SamplerState LinearClampSampler : register(s0);

struct VSOut
{
    float4 position : SV_Position;
    float2 localUv : TEXCOORD0;
    float2 cellUvMin : TEXCOORD1;
    float2 cellUvMax : TEXCOORD2;
};

float3 SampleCellColor(float2 minUv, float2 maxUv)
{
    const float2 centerUv = (minUv + maxUv) * 0.5f;
    return SourceTexture.SampleLevel(LinearClampSampler, centerUv, 0).rgb;
}

float3 BoostColor(float3 color, float saturationBoost, float brightnessScale)
{
    const float luminance = dot(color, float3(0.299f, 0.587f, 0.114f));
    const float3 grayscale = luminance.xxx;
    return saturate(lerp(grayscale, color, saturationBoost) * brightnessScale);
}

float4 main(VSOut input) : SV_Target
{
    const float3 averageColor = SampleCellColor(input.cellUvMin, input.cellUvMax);
    const float luminance = saturate(dot(averageColor, float3(0.299f, 0.587f, 0.114f)));
    const uint glyphIndex = min(GlyphCount - 1, (uint)round(luminance * (GlyphCount - 1)));

    const float2 atlasUv = float2((glyphIndex + input.localUv.x) / GlyphCount, input.localUv.y);
    float mask = GlyphAtlas.SampleLevel(LinearClampSampler, atlasUv, 0).r;
    mask = saturate((mask - 0.05f) * 1.25f);

    const float3 foregroundColor = BoostColor(averageColor, 1.85f, 1.30f);
    float3 finalColor = foregroundColor * mask;

    const float2 center = OutputSize * 0.5f;
    const float2 delta = abs(input.position.xy - center);
    const bool inCrossOutline =
        ((delta.x <= CenterMarkerSize && delta.y <= CenterMarkerThickness + 1.5f) ||
         (delta.y <= CenterMarkerSize && delta.x <= CenterMarkerThickness + 1.5f));
    const bool inCrossInner =
        ((delta.x <= CenterMarkerSize && delta.y <= CenterMarkerThickness) ||
         (delta.y <= CenterMarkerSize && delta.x <= CenterMarkerThickness));

    if (inCrossOutline)
    {
        finalColor = float3(0.0f, 0.0f, 0.0f);
    }
    if (inCrossInner)
    {
        finalColor = float3(0.95f, 1.0f, 0.35f);
    }

    return float4(finalColor, 1.0f);
}
)";

bool CompileShader(std::string_view source, const char* entryPoint, const char* profile, ComPtr<ID3DBlob>& shaderBlob) {
    UINT compileFlags = D3DCOMPILE_ENABLE_STRICTNESS;
#if defined(_DEBUG)
    compileFlags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#else
    compileFlags |= D3DCOMPILE_OPTIMIZATION_LEVEL3;
#endif

    ComPtr<ID3DBlob> errorBlob;
    const HRESULT result = D3DCompile(
        source.data(),
        source.size(),
        nullptr,
        nullptr,
        nullptr,
        entryPoint,
        profile,
        compileFlags,
        0,
        &shaderBlob,
        &errorBlob);

    if (FAILED(result) && errorBlob) {
        OutputDebugStringA(static_cast<const char*>(errorBlob->GetBufferPointer()));
    }

    return SUCCEEDED(result);
}

void ReportRendererFailure(const wchar_t* message) {
    OutputDebugStringW(message);
    OutputDebugStringW(L"\n");
}
} // namespace

bool AsciiRenderer::Initialize(ID3D11Device* device) {
    if (!device) {
        ReportRendererFailure(L"AsciiRenderer::Initialize: device was null.");
        return false;
    }

    if (!m_glyphAtlas.Initialize(device)) {
        ReportRendererFailure(L"AsciiRenderer::Initialize: glyph atlas initialization failed.");
        return false;
    }
    if (!CreateShaders(device)) {
        ReportRendererFailure(L"AsciiRenderer::Initialize: shader creation failed.");
        return false;
    }
    if (!CreateStates(device)) {
        ReportRendererFailure(L"AsciiRenderer::Initialize: sampler state creation failed.");
        return false;
    }

    static_assert((sizeof(FrameConstants) % 16) == 0, "FrameConstants must be 16-byte aligned.");

    D3D11_BUFFER_DESC bufferDesc{};
    bufferDesc.ByteWidth = sizeof(FrameConstants);
    bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    const HRESULT hr = device->CreateBuffer(&bufferDesc, nullptr, &m_constantBuffer);
    if (FAILED(hr)) {
        ReportRendererFailure(L"AsciiRenderer::Initialize: constant buffer creation failed.");
        return false;
    }

    return true;
}

void AsciiRenderer::Resize(UINT outputWidth, UINT outputHeight) {
    m_outputWidth = outputWidth;
    m_outputHeight = outputHeight;
    RecalculateGrid();
}

void AsciiRenderer::ToggleCrosshair() {
    m_crosshairEnabled = !m_crosshairEnabled;
}

void AsciiRenderer::Render(
    ID3D11DeviceContext* context,
    ID3D11RenderTargetView* renderTarget,
    ID3D11ShaderResourceView* sourceFrame,
    UInt2 sourceSize) {
    if (!context || !renderTarget || !sourceFrame || !m_constantBuffer || !m_linearSampler) {
        return;
    }

    if (m_columns == 0 || m_rows == 0 || sourceSize.x == 0 || sourceSize.y == 0) {
        return;
    }

    D3D11_MAPPED_SUBRESOURCE mappedResource{};
    if (FAILED(context->Map(m_constantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedResource))) {
        return;
    }

    auto* constants = static_cast<FrameConstants*>(mappedResource.pData);
    constants->outputSize[0] = static_cast<float>(m_outputWidth);
    constants->outputSize[1] = static_cast<float>(m_outputHeight);
    constants->sourceSize[0] = static_cast<float>(sourceSize.x);
    constants->sourceSize[1] = static_cast<float>(sourceSize.y);
    constants->gridSize[0] = m_columns;
    constants->gridSize[1] = m_rows;
    constants->glyphCount = m_glyphAtlas.GetGlyphCount();
    constants->padding0 = 0;
    constants->invGridSize[0] = 1.0f / static_cast<float>(m_columns);
    constants->invGridSize[1] = 1.0f / static_cast<float>(m_rows);
    constants->cellPixelSize[0] = static_cast<float>(sourceSize.x) / static_cast<float>(m_columns);
    constants->cellPixelSize[1] = static_cast<float>(sourceSize.y) / static_cast<float>(m_rows);
    constants->centerMarkerSize = m_crosshairEnabled ? 10.0f : 0.0f;
    constants->centerMarkerThickness = m_crosshairEnabled ? 1.0f : 0.0f;
    constants->padding1[0] = 0.0f;
    constants->padding1[1] = 0.0f;
    context->Unmap(m_constantBuffer.Get(), 0);

    D3D11_VIEWPORT viewport{};
    viewport.Width = static_cast<float>(m_outputWidth);
    viewport.Height = static_cast<float>(m_outputHeight);
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;

    ID3D11ShaderResourceView* shaderResources[] = {
        sourceFrame,
        m_glyphAtlas.GetShaderResourceView(),
    };
    ID3D11Buffer* constantBuffers[] = {m_constantBuffer.Get()};

    context->OMSetRenderTargets(1, &renderTarget, nullptr);
    context->RSSetViewports(1, &viewport);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(m_vertexShader.Get(), nullptr, 0);
    context->PSSetShader(m_pixelShader.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, constantBuffers);
    context->PSSetConstantBuffers(0, 1, constantBuffers);
    context->PSSetSamplers(0, 1, m_linearSampler.GetAddressOf());
    context->PSSetShaderResources(0, 2, shaderResources);
    context->DrawInstanced(6, m_columns * m_rows, 0, 0);

    ID3D11ShaderResourceView* nullSrvs[] = {nullptr, nullptr};
    context->PSSetShaderResources(0, 2, nullSrvs);
}

bool AsciiRenderer::CreateShaders(ID3D11Device* device) {
    ComPtr<ID3DBlob> vertexShaderBlob;
    if (!CompileShader(kVertexShaderSource, "main", "vs_5_0", vertexShaderBlob)) {
        return false;
    }

    if (FAILED(device->CreateVertexShader(
            vertexShaderBlob->GetBufferPointer(),
            vertexShaderBlob->GetBufferSize(),
            nullptr,
            &m_vertexShader))) {
        return false;
    }

    ComPtr<ID3DBlob> pixelShaderBlob;
    if (!CompileShader(kPixelShaderSource, "main", "ps_5_0", pixelShaderBlob)) {
        return false;
    }

    return SUCCEEDED(device->CreatePixelShader(
        pixelShaderBlob->GetBufferPointer(),
        pixelShaderBlob->GetBufferSize(),
        nullptr,
        &m_pixelShader));
}

bool AsciiRenderer::CreateStates(ID3D11Device* device) {
    D3D11_SAMPLER_DESC samplerDesc{};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;

    return SUCCEEDED(device->CreateSamplerState(&samplerDesc, &m_linearSampler));
}

void AsciiRenderer::RecalculateGrid() {
    m_columns = std::max(128u, m_outputWidth / kApproxCellWidth);
    m_rows = std::max(72u, m_outputHeight / kApproxCellHeight);
}
