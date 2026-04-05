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
        UINT padding0 = 0;
        float invGridSize[2];
        float cellPixelSize[2];
        float centerMarkerSize = 0.0f;
        float centerMarkerThickness = 0.0f;
        float padding1[2]{};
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
    Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader;
    Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBuffer;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> m_linearSampler;
};
