#pragma once

#include <d2d1.h>
#include <dwrite.h>
#include <cstring>

namespace eye::direct_text {

// Load only Windows system libraries. If either rendering API is unavailable,
// the caller uses its ordinary GDI text path.
inline bool drawHeading(HDC dc, const RECT& bounds, const std::wstring& text,
                        HFONT font, COLORREF foreground) {
    if (!dc || !font || text.empty() || bounds.right <= bounds.left || bounds.bottom <= bounds.top)
        return false;

    HMODULE d2d = LoadLibraryExW(L"d2d1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE dwrite = LoadLibraryExW(L"dwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!d2d || !dwrite) {
        if (d2d) FreeLibrary(d2d);
        if (dwrite) FreeLibrary(dwrite);
        return false;
    }

    using CreateD2D = HRESULT (WINAPI *)(D2D1_FACTORY_TYPE, REFIID,
        const D2D1_FACTORY_OPTIONS*, void**);
    using CreateDWrite = HRESULT (WINAPI *)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
    auto d2dAddress = GetProcAddress(d2d, "D2D1CreateFactory");
    auto dwriteAddress = GetProcAddress(dwrite, "DWriteCreateFactory");
    CreateD2D createD2D = nullptr;
    CreateDWrite createDWrite = nullptr;
    static_assert(sizeof(createD2D) == sizeof(d2dAddress));
    static_assert(sizeof(createDWrite) == sizeof(dwriteAddress));
    std::memcpy(&createD2D, &d2dAddress, sizeof(createD2D));
    std::memcpy(&createDWrite, &dwriteAddress, sizeof(createDWrite));

    ID2D1Factory* factory = nullptr;
    IDWriteFactory* writer = nullptr;
    ID2D1DCRenderTarget* target = nullptr;
    IDWriteTextFormat* format = nullptr;
    ID2D1SolidColorBrush* brush = nullptr;
    LOGFONTW logical{};
    bool success = false;
    if (createD2D && createDWrite && GetObjectW(font, sizeof(logical), &logical) == sizeof(logical) &&
        SUCCEEDED(createD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr,
                            reinterpret_cast<void**>(&factory))) &&
        SUCCEEDED(createDWrite(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                               reinterpret_cast<IUnknown**>(&writer)))) {
        D2D1_RENDER_TARGET_PROPERTIES properties{};
        properties.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        properties.pixelFormat.format = DXGI_FORMAT_B8G8R8A8_UNORM;
        properties.pixelFormat.alphaMode = D2D1_ALPHA_MODE_IGNORE;
        properties.dpiX = properties.dpiY = 96;
        properties.usage = D2D1_RENDER_TARGET_USAGE_NONE;
        properties.minLevel = D2D1_FEATURE_LEVEL_DEFAULT;
        const auto weight = static_cast<DWRITE_FONT_WEIGHT>(
            std::clamp<LONG>(logical.lfWeight, DWRITE_FONT_WEIGHT_THIN, DWRITE_FONT_WEIGHT_BLACK));
        const float size = float(std::max<LONG>(1, std::abs(logical.lfHeight)));
        if (SUCCEEDED(factory->CreateDCRenderTarget(&properties, &target)) &&
            SUCCEEDED(writer->CreateTextFormat(logical.lfFaceName, nullptr, weight,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", &format)) &&
            SUCCEEDED(target->BindDC(dc, &bounds))) {
            const D2D1_COLOR_F color{GetRValue(foreground)/255.0f,
                GetGValue(foreground)/255.0f, GetBValue(foreground)/255.0f, 1.0f};
            if (SUCCEEDED(target->CreateSolidColorBrush(color, &brush))) {
                format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
                format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
                target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                const D2D1_RECT_F area{0, 0, float(bounds.right-bounds.left),
                                      float(bounds.bottom-bounds.top)};
                target->BeginDraw();
                target->DrawText(text.c_str(), UINT32(text.size()), format, area, brush);
                success = SUCCEEDED(target->EndDraw());
            }
        }
    }
    if (brush) brush->Release();
    if (format) format->Release();
    if (target) target->Release();
    if (writer) writer->Release();
    if (factory) factory->Release();
    FreeLibrary(dwrite);
    FreeLibrary(d2d);
    return success;
}
} // namespace eye::direct_text
