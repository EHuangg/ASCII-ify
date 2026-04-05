#include "glyph_atlas.h"

#include <algorithm>
#include <vector>
#include <windows.h>

using Microsoft::WRL::ComPtr;

namespace {
bool FontHasGlyph(HDC dc, HFONT font, wchar_t character) {
    if (!dc || !font) {
        return false;
    }

    const HGDIOBJ previousFont = SelectObject(dc, font);
    WORD glyphIndex = 0;
    const BOOL result = GetGlyphIndicesW(dc, &character, 1, &glyphIndex, GGI_MARK_NONEXISTING_GLYPHS);
    SelectObject(dc, previousFont);
    return result != GDI_ERROR && glyphIndex != 0xFFFF;
}

HFONT CreateAtlasFont(std::wstring_view fontName, LONG height) {
    return CreateFontW(
        height,
        0,
        0,
        0,
        FW_BOLD,
        FALSE,
        FALSE,
        FALSE,
        DEFAULT_CHARSET,
        OUT_OUTLINE_PRECIS,
        CLIP_DEFAULT_PRECIS,
        ANTIALIASED_QUALITY,
        FIXED_PITCH | FF_MODERN,
        fontName.data());
}
} // namespace

bool GlyphAtlas::Initialize(ID3D11Device* device) {
    if (!device) {
        return false;
    }

    std::vector<unsigned int> pixels;
    UINT atlasWidth = 0;
    UINT atlasHeight = 0;
    if (!BuildAtlasBitmap(L"Consolas", pixels, atlasWidth, atlasHeight)) {
        return false;
    }

    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = atlasWidth;
    textureDesc.Height = atlasHeight;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initialData{};
    initialData.pSysMem = pixels.data();
    initialData.SysMemPitch = atlasWidth * sizeof(unsigned int);

    if (FAILED(device->CreateTexture2D(&textureDesc, &initialData, &m_glyphTexture))) {
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = textureDesc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    return SUCCEEDED(device->CreateShaderResourceView(m_glyphTexture.Get(), &srvDesc, &m_glyphSrv));
}

UINT GlyphAtlas::FindGlyphIndex(wchar_t character) const {
    const auto iterator = std::find(m_characters.begin(), m_characters.end(), character);
    if (iterator == m_characters.end()) {
        return 0;
    }

    return static_cast<UINT>(std::distance(m_characters.begin(), iterator));
}

bool GlyphAtlas::BuildAtlasBitmap(std::wstring_view fontName, std::vector<unsigned int>& pixels, UINT& atlasWidth, UINT& atlasHeight) {
    atlasWidth = m_glyphWidth * static_cast<UINT>(m_characters.size());
    atlasHeight = m_glyphHeight;

    BITMAPINFO bitmapInfo{};
    bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bitmapInfo.bmiHeader.biWidth = static_cast<LONG>(atlasWidth);
    bitmapInfo.bmiHeader.biHeight = -static_cast<LONG>(atlasHeight);
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* dibPixels = nullptr;
    const HDC screenDc = GetDC(nullptr);
    if (!screenDc) {
        return false;
    }

    const HDC memoryDc = CreateCompatibleDC(screenDc);
    const HBITMAP dib = CreateDIBSection(screenDc, &bitmapInfo, DIB_RGB_COLORS, &dibPixels, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (!memoryDc || !dib || !dibPixels) {
        if (dib) {
            DeleteObject(dib);
        }
        if (memoryDc) {
            DeleteDC(memoryDc);
        }
        return false;
    }

    const HGDIOBJ previousBitmap = SelectObject(memoryDc, dib);
    const HFONT asciiFont = CreateAtlasFont(fontName, -static_cast<int>(m_glyphHeight * 0.78f));
    const HFONT symbolFont = CreateAtlasFont(L"Segoe UI Symbol", -static_cast<int>(m_glyphHeight * 0.86f));
    const HGDIOBJ previousFont = SelectObject(memoryDc, asciiFont);

    RECT fullRect{0, 0, static_cast<LONG>(atlasWidth), static_cast<LONG>(atlasHeight)};
    FillRect(memoryDc, &fullRect, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
    SetBkColor(memoryDc, RGB(0, 0, 0));
    SetTextColor(memoryDc, RGB(255, 255, 255));
    SetBkMode(memoryDc, OPAQUE);

    for (size_t index = 0; index < m_characters.size(); ++index) {
        HFONT activeFont = asciiFont;
        if (m_characters[index] > 0x7F && FontHasGlyph(memoryDc, symbolFont, m_characters[index])) {
            activeFont = symbolFont;
        }
        SelectObject(memoryDc, activeFont);

        RECT glyphRect{
            static_cast<LONG>(index * m_glyphWidth),
            0,
            static_cast<LONG>((index + 1) * m_glyphWidth),
            static_cast<LONG>(m_glyphHeight)};
        DrawTextW(
            memoryDc,
            &m_characters[index],
            1,
            &glyphRect,
            DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    pixels.assign(
        static_cast<unsigned int*>(dibPixels),
        static_cast<unsigned int*>(dibPixels) + (atlasWidth * atlasHeight));

    SelectObject(memoryDc, previousFont);
    SelectObject(memoryDc, previousBitmap);
    DeleteObject(symbolFont);
    DeleteObject(asciiFont);
    DeleteObject(dib);
    DeleteDC(memoryDc);
    return true;
}
