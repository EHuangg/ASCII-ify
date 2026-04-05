#pragma once

#include "desktop_capture.h"
#include "glyph_atlas.h"

#include <d3d11.h>
#include <wrl/client.h>

class AsciiRenderer {
public:
    bool Initialize(ID3D11Device* device);
    void Resize(UINT outputWidth, UINT outputHeight);
    void ToggleCrosshair();
    void Render(
        ID3D11DeviceContext* context,
        ID3D11RenderTargetView* renderTarget,
        ID3D11ShaderResourceView* sourceFrame,
        UInt2 sourceSize);

private:
    struct FrameConstants {
        float outputSize[2];
        float sourceSize[2];
        UINT gridSize[2];
        UINT glyphCount = 0;
        UINT glyphVertical = 0;
        UINT glyphHorizontal = 0;
        UINT glyphSlash = 0;
        UINT glyphBackslash = 0;
        UINT glyphCross = 0;
        UINT glyphDiagonalCross = 0;
        UINT glyphCenterBlob = 0;
        UINT glyphRing = 0;
        UINT glyphTexture = 0;
        UINT glyphTopHalf = 0;
        UINT glyphBottomHalf = 0;
        UINT glyphLeftHalf = 0;
        UINT glyphRightHalf = 0;
        UINT glyphCornerTopLeft = 0;
        UINT glyphCornerTopRight = 0;
        UINT glyphCornerBottomLeft = 0;
        UINT glyphCornerBottomRight = 0;
        UINT glyphSolidBlock = 0;
        UINT glyphHollowBlock = 0;
        UINT glyphTextureBlock = 0;
        UINT padding2 = 0;
        float invGridSize[2];
        float cellPixelSize[2];
        float centerMarkerSize = 0.0f;
        float centerMarkerThickness = 0.0f;
        float padding1[2]{};
    };

    struct ShapeGlyphIndices {
        UINT vertical = 0;
        UINT horizontal = 0;
        UINT slash = 0;
        UINT backslash = 0;
        UINT cross = 0;
        UINT diagonalCross = 0;
        UINT centerBlob = 0;
        UINT ring = 0;
        UINT texture = 0;
        UINT topHalf = 0;
        UINT bottomHalf = 0;
        UINT leftHalf = 0;
        UINT rightHalf = 0;
        UINT cornerTopLeft = 0;
        UINT cornerTopRight = 0;
        UINT cornerBottomLeft = 0;
        UINT cornerBottomRight = 0;
        UINT solidBlock = 0;
        UINT hollowBlock = 0;
        UINT textureBlock = 0;
    };

    bool CreateShaders(ID3D11Device* device);
    bool CreateStates(ID3D11Device* device);
    void RecalculateGrid();

    UINT m_outputWidth = 0;
    UINT m_outputHeight = 0;
    UINT m_columns = 0;
    UINT m_rows = 0;
    bool m_crosshairEnabled = true;

    GlyphAtlas m_glyphAtlas;
    ShapeGlyphIndices m_shapeGlyphs;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBuffer;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_linearSampler;
};
