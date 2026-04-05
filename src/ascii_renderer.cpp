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
    uint GlyphVertical;
    uint GlyphHorizontal;
    uint GlyphSlash;
    uint GlyphBackslash;
    uint GlyphCross;
    uint GlyphDiagonalCross;
    uint GlyphCenterBlob;
    uint GlyphRing;
    uint GlyphTexture;
    uint GlyphTopHalf;
    uint GlyphBottomHalf;
    uint GlyphLeftHalf;
    uint GlyphRightHalf;
    uint GlyphCornerTopLeft;
    uint GlyphCornerTopRight;
    uint GlyphCornerBottomLeft;
    uint GlyphCornerBottomRight;
    uint GlyphSolidBlock;
    uint GlyphHollowBlock;
    uint GlyphTextureBlock;
    uint Padding2;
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
    uint GlyphVertical;
    uint GlyphHorizontal;
    uint GlyphSlash;
    uint GlyphBackslash;
    uint GlyphCross;
    uint GlyphDiagonalCross;
    uint GlyphCenterBlob;
    uint GlyphRing;
    uint GlyphTexture;
    uint GlyphTopHalf;
    uint GlyphBottomHalf;
    uint GlyphLeftHalf;
    uint GlyphRightHalf;
    uint GlyphCornerTopLeft;
    uint GlyphCornerTopRight;
    uint GlyphCornerBottomLeft;
    uint GlyphCornerBottomRight;
    uint GlyphSolidBlock;
    uint GlyphHollowBlock;
    uint GlyphTextureBlock;
    uint Padding2;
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

float Luminance(float3 color)
{
    return dot(color, float3(0.299f, 0.587f, 0.114f));
}

float3 SampleCellPoint(float2 minUv, float2 maxUv, float2 samplePoint)
{
    const float2 uv = lerp(minUv, maxUv, samplePoint);
    return SourceTexture.SampleLevel(LinearClampSampler, uv, 0).rgb;
}

float Max4(float a, float b, float c, float d)
{
    return max(max(a, b), max(c, d));
}

float SecondLargest4(float a, float b, float c, float d)
{
    const float abMax = max(a, b);
    const float abMin = min(a, b);
    const float cdMax = max(c, d);
    const float cdMin = min(c, d);
    return max(min(abMax, cdMax), max(abMin, cdMin));
}

float3 BoostColor(float3 color)
{
    const float luminance = Luminance(color);
    const float maxChannel = max(max(color.r, color.g), color.b);
    const float minChannel = min(min(color.r, color.g), color.b);
    const float chroma = maxChannel - minChannel;
    const float3 grayscale = luminance.xxx;

    // Keep low-saturation colors close to the source so skin tones and warm neutrals
    // do not clip toward yellow, while still giving darker cells a small lift.
    const float saturationBoost = 1.0f + saturate(chroma * 1.4f) * 0.06f;
    const float brightnessLift = (1.0f - luminance) * 0.06f;
    return saturate(lerp(grayscale, color, saturationBoost) + brightnessLift.xxx);
}

float4 main(VSOut input) : SV_Target
{
    const float2 p00 = float2(1.0f / 6.0f, 1.0f / 6.0f);
    const float2 p10 = float2(3.0f / 6.0f, 1.0f / 6.0f);
    const float2 p20 = float2(5.0f / 6.0f, 1.0f / 6.0f);
    const float2 p01 = float2(1.0f / 6.0f, 3.0f / 6.0f);
    const float2 p11 = float2(3.0f / 6.0f, 3.0f / 6.0f);
    const float2 p21 = float2(5.0f / 6.0f, 3.0f / 6.0f);
    const float2 p02 = float2(1.0f / 6.0f, 5.0f / 6.0f);
    const float2 p12 = float2(3.0f / 6.0f, 5.0f / 6.0f);
    const float2 p22 = float2(5.0f / 6.0f, 5.0f / 6.0f);

    const float3 s00 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p00);
    const float3 s10 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p10);
    const float3 s20 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p20);
    const float3 s01 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p01);
    const float3 s11 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p11);
    const float3 s21 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p21);
    const float3 s02 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p02);
    const float3 s12 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p12);
    const float3 s22 = SampleCellPoint(input.cellUvMin, input.cellUvMax, p22);

    const float l00 = Luminance(s00);
    const float l10 = Luminance(s10);
    const float l20 = Luminance(s20);
    const float l01 = Luminance(s01);
    const float l11 = Luminance(s11);
    const float l21 = Luminance(s21);
    const float l02 = Luminance(s02);
    const float l12 = Luminance(s12);
    const float l22 = Luminance(s22);

    const float3 averageColor = (s00 + s10 + s20 + s01 + s11 + s21 + s02 + s12 + s22) / 9.0f;
    const float averageLuminance = saturate((l00 + l10 + l20 + l01 + l11 + l21 + l02 + l12 + l22) / 9.0f);
    const float minLuminance = min(min(min(l00, l10), min(l20, l01)), min(min(l11, l21), min(l02, min(l12, l22))));
    const float maxLuminance = max(max(max(l00, l10), max(l20, l01)), max(max(l11, l21), max(l02, max(l12, l22))));
    const float contrast = maxLuminance - minLuminance;

    const float3 topHalfColor = (s00 + s10 + s20 + s01 + s11 + s21) / 6.0f;
    const float3 bottomHalfColor = (s01 + s11 + s21 + s02 + s12 + s22) / 6.0f;
    const float3 leftHalfColor = (s00 + s10 + s01 + s11 + s02 + s12) / 6.0f;
    const float3 rightHalfColor = (s10 + s20 + s11 + s21 + s12 + s22) / 6.0f;
    const float3 mainDiagonalColor = (s00 + s11 + s22) / 3.0f;
    const float3 antiDiagonalColor = (s20 + s11 + s02) / 3.0f;
    const float3 nonMainDiagonalColor = (s10 + s20 + s01 + s21 + s02 + s12) / 6.0f;
    const float3 nonAntiDiagonalColor = (s00 + s10 + s01 + s21 + s12 + s22) / 6.0f;

    const float topHalf = (l00 + l10 + l20 + l01 + l11 + l21) / 6.0f;
    const float bottomHalf = (l01 + l11 + l21 + l02 + l12 + l22) / 6.0f;
    const float leftHalf = (l00 + l10 + l01 + l11 + l02 + l12) / 6.0f;
    const float rightHalf = (l10 + l20 + l11 + l21 + l12 + l22) / 6.0f;

    const float centerColumn = (l10 + l11 + l12) / 3.0f;
    const float outerColumns = (l00 + l01 + l02 + l20 + l21 + l22) / 6.0f;
    const float centerRow = (l01 + l11 + l21) / 3.0f;
    const float outerRows = (l00 + l10 + l20 + l02 + l12 + l22) / 6.0f;
    const float mainDiagonal = (l00 + l11 + l22) / 3.0f;
    const float antiDiagonal = (l20 + l11 + l02) / 3.0f;
    const float nonMainDiagonal = (l10 + l20 + l01 + l21 + l02 + l12) / 6.0f;
    const float nonAntiDiagonal = (l00 + l10 + l01 + l21 + l12 + l22) / 6.0f;
    const float edgeAverage = (l00 + l10 + l20 + l01 + l21 + l02 + l12 + l22) / 8.0f;

    const float3 centerColumnColor = (s10 + s11 + s12) / 3.0f;
    const float3 centerRowColor = (s01 + s11 + s21) / 3.0f;
    const float3 edgeColor = (s00 + s10 + s20 + s01 + s21 + s02 + s12 + s22) / 8.0f;
    const float3 cornerTopLeftColor = (s00 + s10 + s01 + s11) / 4.0f;
    const float3 cornerTopRightColor = (s10 + s20 + s11 + s21) / 4.0f;
    const float3 cornerBottomLeftColor = (s01 + s11 + s02 + s12) / 4.0f;
    const float3 cornerBottomRightColor = (s11 + s21 + s12 + s22) / 4.0f;

    const float cornerTopLeft = (l00 + l10 + l01 + l11) / 4.0f;
    const float cornerTopRight = (l10 + l20 + l11 + l21) / 4.0f;
    const float cornerBottomLeft = (l01 + l11 + l02 + l12) / 4.0f;
    const float cornerBottomRight = (l11 + l21 + l12 + l22) / 4.0f;

    const float verticalEnergy =
        max(abs(leftHalf - rightHalf), abs(centerColumn - outerColumns) * 0.9f) +
        length(leftHalfColor - rightHalfColor) * 0.25f;
    const float horizontalEnergy =
        max(abs(topHalf - bottomHalf), abs(centerRow - outerRows) * 0.9f) +
        length(topHalfColor - bottomHalfColor) * 0.25f;
    const float backslashEnergy =
        abs(mainDiagonal - nonMainDiagonal) +
        length(mainDiagonalColor - nonMainDiagonalColor) * 0.25f;
    const float slashEnergy =
        abs(antiDiagonal - nonAntiDiagonal) +
        length(antiDiagonalColor - nonAntiDiagonalColor) * 0.25f;
    const float crossEnergy = min(abs(centerColumn - outerColumns), abs(centerRow - outerRows)) + contrast * 0.12f;
    const float diagonalCrossEnergy = min(abs(mainDiagonal - nonMainDiagonal), abs(antiDiagonal - nonAntiDiagonal)) + contrast * 0.12f;
    const float centerDeviation = abs(l11 - ((l10 + l01 + l21 + l12) * 0.25f));
    const float ringEnergy = abs(((l00 + l10 + l20 + l01 + l21 + l02 + l12 + l22) / 8.0f) - l11);
    const float textureEnergy =
        contrast +
        (abs(l00 - l10) + abs(l10 - l20) + abs(l01 - l11) + abs(l11 - l21) +
         abs(l02 - l12) + abs(l12 - l22) + abs(l00 - l01) + abs(l01 - l02) +
         abs(l10 - l11) + abs(l11 - l12) + abs(l20 - l21) + abs(l21 - l22)) / 12.0f;
    const float dominantOrientation = Max4(verticalEnergy, horizontalEnergy, backslashEnergy, slashEnergy);
    const float runnerUpOrientation = SecondLargest4(verticalEnergy, horizontalEnergy, backslashEnergy, slashEnergy);
    const bool stableOrientation =
        dominantOrientation > 0.105f &&
        dominantOrientation > runnerUpOrientation * 1.08f;

    const float brightestCorner = Max4(cornerTopLeft, cornerTopRight, cornerBottomLeft, cornerBottomRight);
    const float secondBrightestCorner = SecondLargest4(cornerTopLeft, cornerTopRight, cornerBottomLeft, cornerBottomRight);
    const float cornerDominance = brightestCorner - secondBrightestCorner;

    uint glyphIndex = min(GlyphCount - 1, (uint)round(averageLuminance * (GlyphCount - 1)));
    float3 glyphBaseColor = averageColor;

    if (averageLuminance > 0.90f && contrast < 0.035f)
    {
        glyphIndex = GlyphSolidBlock;
        glyphBaseColor = averageColor;
    }
    else if (ringEnergy > 0.19f && contrast > 0.11f)
    {
        glyphIndex = GlyphRing;
        glyphBaseColor = edgeColor;
    }
    else if (ringEnergy > 0.135f && contrast > 0.08f)
    {
        glyphIndex = GlyphHollowBlock;
        glyphBaseColor = edgeColor;
    }
    else if (centerDeviation > 0.11f && l11 > edgeAverage + 0.05f)
    {
        glyphIndex = (centerDeviation > 0.18f || l11 > averageLuminance + 0.09f) ? GlyphSolidBlock : GlyphCenterBlob;
        glyphBaseColor = s11;
    }
    else if (crossEnergy > 0.13f && crossEnergy > diagonalCrossEnergy * 1.05f)
    {
        glyphIndex = GlyphCross;
        glyphBaseColor = (centerColumnColor + centerRowColor) * 0.5f;
    }
    else if (diagonalCrossEnergy > 0.13f && diagonalCrossEnergy > crossEnergy * 1.02f)
    {
        glyphIndex = GlyphDiagonalCross;
        glyphBaseColor = (mainDiagonalColor + antiDiagonalColor) * 0.5f;
    }
    else if (cornerDominance > 0.055f && contrast > 0.08f)
    {
        if (brightestCorner == cornerTopLeft)
        {
            glyphIndex = GlyphCornerTopLeft;
            glyphBaseColor = cornerTopLeftColor;
        }
        else if (brightestCorner == cornerTopRight)
        {
            glyphIndex = GlyphCornerTopRight;
            glyphBaseColor = cornerTopRightColor;
        }
        else if (brightestCorner == cornerBottomLeft)
        {
            glyphIndex = GlyphCornerBottomLeft;
            glyphBaseColor = cornerBottomLeftColor;
        }
        else
        {
            glyphIndex = GlyphCornerBottomRight;
            glyphBaseColor = cornerBottomRightColor;
        }
    }
    else if (stableOrientation)
    {
        if (dominantOrientation == verticalEnergy)
        {
            const bool useHalfBlock = abs(leftHalf - rightHalf) > 0.045f || verticalEnergy > 0.18f;
            if (useHalfBlock)
            {
                const bool leftDominant = leftHalf >= rightHalf;
                glyphIndex = leftDominant ? GlyphLeftHalf : GlyphRightHalf;
                glyphBaseColor = leftDominant ? leftHalfColor : rightHalfColor;
            }
            else
            {
                glyphIndex = GlyphVertical;
                glyphBaseColor = centerColumnColor;
            }
        }
        else if (dominantOrientation == horizontalEnergy)
        {
            const bool useHalfBlock = abs(topHalf - bottomHalf) > 0.045f || horizontalEnergy > 0.18f;
            if (useHalfBlock)
            {
                const bool topDominant = topHalf >= bottomHalf;
                glyphIndex = topDominant ? GlyphTopHalf : GlyphBottomHalf;
                glyphBaseColor = topDominant ? topHalfColor : bottomHalfColor;
            }
            else
            {
                glyphIndex = GlyphHorizontal;
                glyphBaseColor = centerRowColor;
            }
        }
        else if (dominantOrientation == backslashEnergy)
        {
            glyphIndex = GlyphBackslash;
            glyphBaseColor = mainDiagonalColor;
        }
        else
        {
            glyphIndex = GlyphSlash;
            glyphBaseColor = antiDiagonalColor;
        }
    }
    else if (textureEnergy > 0.21f && contrast > 0.07f)
    {
        glyphIndex = GlyphTextureBlock;
        glyphBaseColor = averageColor;
    }
    else if (textureEnergy > 0.16f && contrast > 0.06f)
    {
        glyphIndex = GlyphTexture;
        glyphBaseColor = averageColor;
    }

    const float2 atlasUv = float2((glyphIndex + input.localUv.x) / GlyphCount, input.localUv.y);
    float mask = GlyphAtlas.SampleLevel(LinearClampSampler, atlasUv, 0).r;
    mask = saturate((mask - 0.05f) * 1.25f);

    const float3 foregroundColor = BoostColor(glyphBaseColor);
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
    m_shapeGlyphs.vertical = m_glyphAtlas.FindGlyphIndex(L'|');
    m_shapeGlyphs.horizontal = m_glyphAtlas.FindGlyphIndex(L'=');
    m_shapeGlyphs.slash = m_glyphAtlas.FindGlyphIndex(L'/');
    m_shapeGlyphs.backslash = m_glyphAtlas.FindGlyphIndex(L'\\');
    m_shapeGlyphs.cross = m_glyphAtlas.FindGlyphIndex(L'+');
    m_shapeGlyphs.diagonalCross = m_glyphAtlas.FindGlyphIndex(L'x');
    m_shapeGlyphs.centerBlob = m_glyphAtlas.FindGlyphIndex(L'\u25A0');
    m_shapeGlyphs.ring = m_glyphAtlas.FindGlyphIndex(L'\u25A3');
    m_shapeGlyphs.texture = m_glyphAtlas.FindGlyphIndex(L'%');
    m_shapeGlyphs.topHalf = m_glyphAtlas.FindGlyphIndex(L'\u2580');
    m_shapeGlyphs.bottomHalf = m_glyphAtlas.FindGlyphIndex(L'\u2584');
    m_shapeGlyphs.leftHalf = m_glyphAtlas.FindGlyphIndex(L'\u258C');
    m_shapeGlyphs.rightHalf = m_glyphAtlas.FindGlyphIndex(L'\u2590');
    m_shapeGlyphs.cornerTopLeft = m_glyphAtlas.FindGlyphIndex(L'\u25E4');
    m_shapeGlyphs.cornerTopRight = m_glyphAtlas.FindGlyphIndex(L'\u25E5');
    m_shapeGlyphs.cornerBottomLeft = m_glyphAtlas.FindGlyphIndex(L'\u25E3');
    m_shapeGlyphs.cornerBottomRight = m_glyphAtlas.FindGlyphIndex(L'\u25E2');
    m_shapeGlyphs.solidBlock = m_glyphAtlas.FindGlyphIndex(L'\u2588');
    m_shapeGlyphs.hollowBlock = m_glyphAtlas.FindGlyphIndex(L'\u25A1');
    m_shapeGlyphs.textureBlock = m_glyphAtlas.FindGlyphIndex(L'\u2593');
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
    constants->glyphVertical = m_shapeGlyphs.vertical;
    constants->glyphHorizontal = m_shapeGlyphs.horizontal;
    constants->glyphSlash = m_shapeGlyphs.slash;
    constants->glyphBackslash = m_shapeGlyphs.backslash;
    constants->glyphCross = m_shapeGlyphs.cross;
    constants->glyphDiagonalCross = m_shapeGlyphs.diagonalCross;
    constants->glyphCenterBlob = m_shapeGlyphs.centerBlob;
    constants->glyphRing = m_shapeGlyphs.ring;
    constants->glyphTexture = m_shapeGlyphs.texture;
    constants->glyphTopHalf = m_shapeGlyphs.topHalf;
    constants->glyphBottomHalf = m_shapeGlyphs.bottomHalf;
    constants->glyphLeftHalf = m_shapeGlyphs.leftHalf;
    constants->glyphRightHalf = m_shapeGlyphs.rightHalf;
    constants->glyphCornerTopLeft = m_shapeGlyphs.cornerTopLeft;
    constants->glyphCornerTopRight = m_shapeGlyphs.cornerTopRight;
    constants->glyphCornerBottomLeft = m_shapeGlyphs.cornerBottomLeft;
    constants->glyphCornerBottomRight = m_shapeGlyphs.cornerBottomRight;
    constants->glyphSolidBlock = m_shapeGlyphs.solidBlock;
    constants->glyphHollowBlock = m_shapeGlyphs.hollowBlock;
    constants->glyphTextureBlock = m_shapeGlyphs.textureBlock;
    constants->padding2 = 0;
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
