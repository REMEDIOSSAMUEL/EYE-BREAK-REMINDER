#pragma once

#include <d2d1.h>
#include <dwrite.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <utility>

namespace eye::direct_text {

template<typename Interface>
class ComResource {
    Interface* value_ = nullptr;
public:
    ComResource() = default;
    ComResource(const ComResource&) = delete;
    ComResource& operator=(const ComResource&) = delete;
    ~ComResource() { reset(); }
    Interface* get() const { return value_; }
    Interface* operator->() const { return value_; }
    explicit operator bool() const { return value_ != nullptr; }
    Interface** put() { reset(); return &value_; }
    void reset() {
        if (value_) std::exchange(value_, nullptr)->Release();
    }
};

// App-owned, opaque GDI surfaces share one software DC target on the UI thread.
// All coordinates are already physical pixels. A lost target is recreated on the
// next paint, and callers keep their native GDI path for any failed operation.
class Renderer {
    HMODULE d2d_ = nullptr;
    HMODULE dwrite_ = nullptr;
    bool initialized_ = false;
    ComResource<ID2D1Factory> factory_;
    ComResource<IDWriteFactory> writer_;
    ComResource<ID2D1DCRenderTarget> target_;
    ComResource<ID2D1SolidColorBrush> brush_;

    struct Font {
        LOGFONTW logical{};
        ComResource<IDWriteTextFormat> format;
        std::array<ComResource<IDWriteTextLayout>, 11> glyphs;
        std::array<float, 11> advances{};
        float cell = 0, height = 0;

        void reset() {
            for (auto& glyph : glyphs) glyph.reset();
            format.reset();
            cell = height = 0;
        }
    };
    Font heading_, work_, rest_;
    ComResource<IDWriteTextLayout> headingLayout_;
    std::wstring headingText_;
    SIZE headingSize_{};

    template<typename Fn>
    static Fn entry(HMODULE module, const char* name) {
        const auto address = GetProcAddress(module, name);
        Fn procedure = nullptr;
        static_assert(sizeof(procedure) == sizeof(address));
        std::memcpy(&procedure, &address, sizeof(procedure));
        return procedure;
    }

    bool initialize() {
        if (!initialized_) {
            initialized_ = true;
            d2d_ = LoadLibraryExW(L"d2d1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            dwrite_ = LoadLibraryExW(L"dwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
            if (!d2d_ || !dwrite_) return false;
            using CreateD2D = HRESULT (WINAPI *)(D2D1_FACTORY_TYPE, REFIID,
                const D2D1_FACTORY_OPTIONS*, void**);
            using CreateDWrite = HRESULT (WINAPI *)(DWRITE_FACTORY_TYPE, REFIID, IUnknown**);
            const auto createD2D = entry<CreateD2D>(d2d_, "D2D1CreateFactory");
            const auto createDWrite = entry<CreateDWrite>(dwrite_, "DWriteCreateFactory");
            if (createD2D && createDWrite) {
                createD2D(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory),
                    nullptr, reinterpret_cast<void**>(factory_.put()));
                createDWrite(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                    reinterpret_cast<IUnknown**>(writer_.put()));
            }
        }
        return factory_ && writer_;
    }

    static D2D1_COLOR_F color(COLORREF value) {
        return {GetRValue(value) / 255.0f, GetGValue(value) / 255.0f,
            GetBValue(value) / 255.0f, 1.0f};
    }

    bool prepare(HDC dc, const RECT& bounds, COLORREF ink, COLORREF background) {
        if (!target_) {
            const auto properties = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
            if (FAILED(factory_->CreateDCRenderTarget(&properties, target_.put()))) return false;
        }
        if (!brush_ && FAILED(target_->CreateSolidColorBrush(color(ink), brush_.put()))) return false;
        if (FAILED(target_->BindDC(dc, &bounds))) {
            brush_.reset();
            target_.reset();
            return false;
        }
        brush_->SetColor(color(ink));
        target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target_->BeginDraw();
        target_->Clear(color(background));
        return true;
    }

    bool complete() {
        if (SUCCEEDED(target_->EndDraw())) return true;
        brush_.reset();
        target_.reset();
        return false;
    }

    bool setFont(Font& cached, HFONT font) {
        LOGFONTW logical{};
        if (GetObjectW(font, sizeof(logical), &logical) != sizeof(logical)) return false;
        if (cached.format && cached.logical.lfHeight == logical.lfHeight &&
            cached.logical.lfWeight == logical.lfWeight &&
            std::wcscmp(cached.logical.lfFaceName, logical.lfFaceName) == 0) return true;
        cached.reset();
        if (&cached == &heading_) headingLayout_.reset();
        cached.logical = logical;
        const auto weight = static_cast<DWRITE_FONT_WEIGHT>(
            std::clamp<LONG>(logical.lfWeight, DWRITE_FONT_WEIGHT_THIN, DWRITE_FONT_WEIGHT_BLACK));
        const float size = float(std::max<LONG>(1, std::abs(logical.lfHeight)));
        if (FAILED(writer_->CreateTextFormat(logical.lfFaceName, nullptr, weight,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"", cached.format.put())))
            return false;
        cached.format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        return true;
    }

    bool usable(HDC dc, const RECT& bounds, HFONT font) {
        BOOL smoothing = FALSE;
        return dc && font && bounds.right > bounds.left && bounds.bottom > bounds.top &&
            SystemParametersInfoW(SPI_GETFONTSMOOTHING, 0, &smoothing, 0) && smoothing && initialize();
    }

public:
    ~Renderer() {
        headingLayout_.reset();
        heading_.reset();
        work_.reset();
        rest_.reset();
        brush_.reset();
        target_.reset();
        writer_.reset();
        factory_.reset();
        if (dwrite_) FreeLibrary(dwrite_);
        if (d2d_) FreeLibrary(d2d_);
    }

    bool heading(HDC dc, const RECT& bounds, const std::wstring& text, HFONT font,
                 COLORREF ink, COLORREF background) {
        if (text.empty() || !usable(dc, bounds, font) || !setFont(heading_, font)) return false;
        const SIZE size{bounds.right - bounds.left, bounds.bottom - bounds.top};
        if (!headingLayout_ || headingText_ != text || headingSize_.cx != size.cx || headingSize_.cy != size.cy) {
            if (FAILED(writer_->CreateTextLayout(text.c_str(), UINT32(text.size()), heading_.format.get(),
                float(size.cx), float(size.cy), headingLayout_.put()))) return false;
            headingLayout_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            DWRITE_TEXT_METRICS metrics{};
            DWRITE_OVERHANG_METRICS inkBounds{};
            // A line's metrics include spacing outside the visible glyphs. Center
            // the ink in the native label and fall back only if it would clip.
            if (FAILED(headingLayout_->GetMetrics(&metrics)) || metrics.width > size.cx ||
                FAILED(headingLayout_->GetOverhangMetrics(&inkBounds)) ||
                inkBounds.top > 0 || inkBounds.bottom > 0) {
                headingLayout_.reset();
                return false;
            }
            headingText_ = text;
            headingSize_ = size;
        }
        if (!prepare(dc, bounds, ink, background)) return false;
        target_->DrawTextLayout(D2D1::Point2F(), headingLayout_.get(), brush_.get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        return complete();
    }

    bool countdown(HDC dc, const RECT& bounds, const std::wstring& text, HFONT font,
                   COLORREF ink, COLORREF background, bool isBreak) {
        if (text.empty() || text.find_first_not_of(L"0123456789:") != std::wstring::npos ||
            !usable(dc, bounds, font)) return false;
        Font& cached = isBreak ? rest_ : work_;
        if (!setFont(cached, font)) return false;
        if (!cached.cell) {
            constexpr wchar_t glyphs[] = L"0123456789:";
            const float extent = cached.format->GetFontSize() * 2;
            float cell = 0;
            for (std::size_t i = 0; i < cached.glyphs.size(); ++i) {
                if (FAILED(writer_->CreateTextLayout(glyphs + i, 1, cached.format.get(),
                    extent, extent, cached.glyphs[i].put()))) return false;
                DWRITE_TEXT_METRICS metrics{};
                if (FAILED(cached.glyphs[i]->GetMetrics(&metrics))) return false;
                cached.advances[i] = metrics.width;
                cached.height = std::max(cached.height, metrics.height);
                if (i < 10) cell = std::max(cell, metrics.width);
            }
            cached.cell = cell;
        }

        const float width = float(bounds.right - bounds.left), height = float(bounds.bottom - bounds.top);
        float total = 0;
        for (auto glyph : text) total += glyph == L':' ? cached.advances[10] : cached.cell;
        if (total > width || cached.height > height || !prepare(dc, bounds, ink, background)) return false;
        float x = (width - total) / 2;
        const float y = (height - cached.height) / 2;
        for (auto glyph : text) {
            const auto index = glyph == L':' ? 10u : unsigned(glyph - L'0');
            const float advance = index == 10 ? cached.advances[index] : cached.cell;
            target_->DrawTextLayout(D2D1::Point2F(x + (advance - cached.advances[index]) / 2, y),
                cached.glyphs[index].get(), brush_.get());
            x += advance;
        }
        return complete();
    }
};
} // namespace eye::direct_text
