#pragma once

#include <d3d11.h>
#include <string>
#include <string_view>
#include <vector>
#include <wrl/client.h>

class GlyphAtlas {
public:
    bool Initialize(ID3D11Device* device);
    [[nodiscard]] UINT FindGlyphIndex(wchar_t character) const;

    [[nodiscard]] ID3D11ShaderResourceView* GetShaderResourceView() const { return m_glyphSrv.Get(); }
    [[nodiscard]] UINT GetGlyphCount() const { return static_cast<UINT>(m_characters.size()); }
    [[nodiscard]] UINT GetGlyphWidth() const { return m_glyphWidth; }
    [[nodiscard]] UINT GetGlyphHeight() const { return m_glyphHeight; }
    [[nodiscard]] const std::wstring& GetCharacters() const { return m_characters; }

private:
    bool BuildAtlasBitmap(std::wstring_view fontName, std::vector<unsigned int>& pixels, UINT& atlasWidth, UINT& atlasHeight);

    std::wstring m_characters =
        L" .'`^\",:;Il!i~+_-?][}{1)(|\\/tfjrxnuvczXYUJCLQ0OZmwqpdbkhao*#MW&8%B@$"
        L"\u2580\u2584\u258C\u2590\u2588\u2593\u25A0\u25A1\u25A3\u25E4\u25E5\u25E2\u25E3";
    UINT m_glyphWidth = 32;
    UINT m_glyphHeight = 48;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_glyphTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_glyphSrv;
};
