#pragma once

#include <commctrl.h>
#include <dwmapi.h>
#include <iterator>


// Original 24-unit line icons, rendered at the control's current DPI.
namespace eye::fluent {
enum class Icon { Overview, History, Settings, About, Calendar, Audio, Reminder, Appearance, Export };

class PaintBuffer {
    HDC dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    HGDIOBJ defaultBitmap_ = nullptr;
    SIZE size_{};
public:
    PaintBuffer() = default;
    PaintBuffer(const PaintBuffer&) = delete;
    PaintBuffer& operator=(const PaintBuffer&) = delete;
    ~PaintBuffer() {
        if (bitmap_) {
            SelectObject(dc_, defaultBitmap_);
            DeleteObject(bitmap_);
        }
        if (dc_) DeleteDC(dc_);
    }

    HDC acquire(HDC target, int width, int height) {
        if (bitmap_ && width == size_.cx && height == size_.cy) return dc_;
        if (!dc_) dc_ = CreateCompatibleDC(target);
        if (!dc_) return nullptr;
        const auto next = CreateCompatibleBitmap(target, width, height);
        if (!next) return nullptr;
        const auto previous = SelectObject(dc_, next);
        if (!previous || previous == HGDI_ERROR) {
            DeleteObject(next);
            return nullptr;
        }
        if (bitmap_) DeleteObject(bitmap_);
        else defaultBitmap_ = previous;
        bitmap_ = next;
        size_ = {width, height};
        return dc_;
    }
};

inline Gdiplus::Color color(COLORREF value) {
    return {255, GetRValue(value), GetGValue(value), GetBValue(value)};
}

inline LRESULT CALLBACK captionIconProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);

// Use a fresh resource-sized handle on each DPI transition. LR_SHARED can
// return a previously cached icon with the wrong dimensions for this monitor.
inline void setCaptionIcon(HWND window, UINT dpi) {
    if (!window || !dpi) return;
    HICON image = nullptr;
    const int width = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
    const int height = GetSystemMetricsForDpi(SM_CYSMICON, dpi);
    const auto module = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(window, GWLP_HINSTANCE));
    if (width <= 0 || height <= 0 || FAILED(LoadIconWithScaleDown(
        module, MAKEINTRESOURCEW(1), width, height, &image)) || !image) return;
    constexpr UINT_PTR subclass = 1;
    DWORD_PTR old = 0;
    GetWindowSubclass(window, captionIconProc, subclass, &old);
    if (!SetWindowSubclass(window, captionIconProc, subclass, reinterpret_cast<DWORD_PTR>(image))) {
        DestroyIcon(image);
        return;
    }
    SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(image));
    if (old) DestroyIcon(reinterpret_cast<HICON>(old));
}

inline LRESULT CALLBACK captionIconProc(HWND window, UINT message, WPARAM w, LPARAM l,
                                       UINT_PTR id, DWORD_PTR data) {
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, captionIconProc, id);
        const auto result = DefSubclassProc(window, message, w, l);
        DestroyIcon(reinterpret_cast<HICON>(data));
        return result;
    }
    const auto result = DefSubclassProc(window, message, w, l);
    DWORD_PTR current = 0;
    if (message == WM_DPICHANGED && GetWindowSubclass(window, captionIconProc, id, &current))
        setCaptionIcon(window, HIWORD(w));
    return result;
}

// Explicit caption and text colours must agree when Windows changes the
// contrast scheme. Reset both attributes together when normal themes return.
inline void windowFrame(HWND window, bool dark, bool forcedColors) {
    if (!window) return;
    const BOOL immersive = dark && !forcedColors;
    const DWORD corners = forcedColors ? 1 : 2;
    const COLORREF automatic = 0xFFFFFFFF;
    const COLORREF caption = forcedColors ? GetSysColor(COLOR_ACTIVECAPTION) : automatic;
    const COLORREF ink = forcedColors ? GetSysColor(COLOR_CAPTIONTEXT) : automatic;
    DwmSetWindowAttribute(window, 20, &immersive, sizeof(immersive));
    DwmSetWindowAttribute(window, 33, &corners, sizeof(corners));
    DwmSetWindowAttribute(window, 35, &caption, sizeof(caption));
    DwmSetWindowAttribute(window, 36, &ink, sizeof(ink));
}

inline void roundedPath(Gdiplus::GraphicsPath& path, float x, float y,
                        float width, float height, float diameter) {
    diameter = std::min({diameter, width, height});
    if (diameter <= 0) return;
    path.AddArc(x, y, diameter, diameter, 180, 90);
    path.AddArc(x + width - diameter, y, diameter, diameter, 270, 90);
    path.AddArc(x + width - diameter, y + height - diameter, diameter, diameter, 0, 90);
    path.AddArc(x, y + height - diameter, diameter, diameter, 90, 90);
    path.CloseFigure();
}

// App.svg artwork in its original coordinate space. The Shell uses App.ico.
inline void appMark(HDC dc, float x, float y, float size) {
    if (size <= 0) return;
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias8x8);
    graphics.TranslateTransform(x, y);
    graphics.ScaleTransform(size / 256.0f, size / 256.0f);
    Gdiplus::SolidBrush blue(color(RGB(23, 104, 173)));
    Gdiplus::Pen white(color(RGB(255, 255, 255)), 10.0f);
    Gdiplus::Pen clock(color(RGB(224, 242, 255)), 8.0f);

    Gdiplus::GraphicsPath tile;
    roundedPath(tile, 12, 12, 232, 232, 104);
    graphics.FillPath(&blue, &tile);
    Gdiplus::GraphicsPath eye;
    eye.AddBezier(42, 120, 83, 59, 161, 59, 208, 120);
    eye.AddBezier(208, 120, 161, 179, 83, 179, 42, 120);
    eye.CloseFigure();
    white.SetLineJoin(Gdiplus::LineJoinRound);
    graphics.DrawPath(&white, &eye);
    graphics.DrawEllipse(&white, 96, 91, 54, 54);

    graphics.FillEllipse(&blue, 147.5f, 148.0f, 69.0f, 69.0f);
    graphics.DrawEllipse(&clock, 147.5f, 148.0f, 69.0f, 69.0f);
    clock.SetWidth(7.0f);
    clock.SetLineJoin(Gdiplus::LineJoinRound);
    const Gdiplus::Point hands[]{{182, 163}, {182, 184}, {196, 191}};
    graphics.DrawLines(&clock, hands, 3);
}

inline void focusOutline(HDC dc, RECT bounds, int dpi, COLORREF ink, bool square) {
    const int inset = std::max(2, MulDiv(4, dpi, 96));
    InflateRect(&bounds, -inset, -inset);
    const float width = float(bounds.right - bounds.left - 1);
    const float height = float(bounds.bottom - bounds.top - 1);
    if (width <= 0 || height <= 0) return;
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    const float weight = float(std::max(1, MulDiv(1, dpi, 96)));
    Gdiplus::Pen pen(color(ink), weight);
    if (square) graphics.DrawRectangle(&pen, float(bounds.left), float(bounds.top), width, height);
    else {
        Gdiplus::GraphicsPath path;
        roundedPath(path, float(bounds.left), float(bounds.top), width, height, float(inset * 2));
        graphics.DrawPath(&pen, &path);
    }
}

inline void countdown(HDC dc, RECT bounds, const std::wstring& value, HFONT font, COLORREF ink) {
    const int saved = SaveDC(dc);
    if (!saved) return;
    SelectObject(dc, font);
    SetTextColor(dc, ink);
    SetBkMode(dc, TRANSPARENT);
    const int length = int(value.size());
    SIZE extent{};
    int advances[16]{}, digits[10]{};
    if (length > 0 && length <= int(std::size(advances)) &&
        GetTextExtentExPointW(dc, value.data(), length, 0, nullptr, advances, &extent) &&
        GetCharWidth32W(dc, L'0', L'9', digits)) {
        const int cell = *std::max_element(std::begin(digits), std::end(digits));
        int total = 0;
        for (int i = length - 1; i >= 0; --i) {
            const int width = advances[i] - (i ? advances[i - 1] : 0);
            const bool digit = value[i] >= L'0' && value[i] <= L'9';
            advances[i] = digit ? cell : width;
            total += advances[i];
        }
        int x = bounds.left + (bounds.right - bounds.left - total) / 2;
        const int y = bounds.top + (bounds.bottom - bounds.top - extent.cy) / 2;
        for (int i = 0; i < length; ++i) {
            const bool digit = value[i] >= L'0' && value[i] <= L'9';
            const int adjust = digit ? (cell - digits[value[i] - L'0']) / 2 : 0;
            ExtTextOutW(dc, x + adjust, y, ETO_CLIPPED, &bounds, value.data() + i, 1, nullptr);
            x += advances[i];
        }
    } else {
        DrawTextW(dc, value.c_str(), length, &bounds, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    RestoreDC(dc, saved);
}

inline void icon(Gdiplus::Graphics& graphics, Icon glyph, float x, float y, float size, COLORREF ink) {
    const auto state = graphics.Save();
    graphics.TranslateTransform(x, y);
    graphics.ScaleTransform(size / 24.0f, size / 24.0f);
    Gdiplus::Pen pen(color(ink), 1.65f);
    pen.SetStartCap(Gdiplus::LineCapRound);
    pen.SetEndCap(Gdiplus::LineCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    switch (glyph) {
    case Icon::Overview:
        graphics.DrawEllipse(&pen, 3, 3, 18, 18);
        graphics.DrawLine(&pen, 12, 7, 12, 12);
        graphics.DrawLine(&pen, 12, 12, 16, 14);
        break;
    case Icon::History:
        graphics.DrawLine(&pen, 4, 4, 4, 20);
        graphics.DrawLine(&pen, 4, 20, 21, 20);
        graphics.DrawLine(&pen, 9, 15, 9, 11);
        graphics.DrawLine(&pen, 14, 15, 14, 7);
        graphics.DrawLine(&pen, 19, 15, 19, 4);
        break;
    case Icon::Settings:
        for (int i = 0; i < 3; ++i) {
            const int row = 5 + i * 7;
            const int knob = i == 1 ? 15 : 8;
            graphics.DrawLine(&pen, 3, row, knob - 3, row);
            graphics.DrawEllipse(&pen, knob - 2, row - 2, 4, 4);
            graphics.DrawLine(&pen, knob + 3, row, 21, row);
        }
        break;
    case Icon::About:
        graphics.DrawEllipse(&pen, 3, 3, 18, 18);
        graphics.DrawEllipse(&pen, 11, 7, 2, 2);
        graphics.DrawLine(&pen, 12, 12, 12, 17);
        break;
    case Icon::Calendar:
        graphics.DrawRectangle(&pen, 4, 6, 16, 14);
        graphics.DrawLine(&pen, 4, 10, 20, 10);
        graphics.DrawLine(&pen, 8, 4, 8, 7);
        graphics.DrawLine(&pen, 16, 4, 16, 7);
        graphics.DrawLine(&pen, 8, 14, 10, 14);
        graphics.DrawLine(&pen, 14, 14, 16, 14);
        break;
    case Icon::Audio: {
        const Gdiplus::Point points[] = {{4, 9}, {8, 9}, {12, 5}, {12, 19}, {8, 15}, {4, 15}};
        graphics.DrawPolygon(&pen, points, 6);
        graphics.DrawArc(&pen, 11, 7, 9, 10, -55, 110);
        graphics.DrawArc(&pen, 11, 4, 12, 16, -55, 110);
        break;
    }
    case Icon::Reminder:
        graphics.DrawArc(&pen, 7, 4, 10, 12, 180, 180);
        graphics.DrawLine(&pen, 7, 10, 6, 16);
        graphics.DrawLine(&pen, 17, 10, 18, 16);
        graphics.DrawLine(&pen, 6, 16, 18, 16);
        graphics.DrawArc(&pen, 10, 16, 4, 4, 0, 180);
        break;
    case Icon::Appearance:
        graphics.DrawEllipse(&pen, 4, 4, 16, 16);
        graphics.DrawLine(&pen, 12, 4, 12, 20);
        graphics.DrawLine(&pen, 12, 7, 15, 7);
        graphics.DrawLine(&pen, 12, 11, 17, 11);
        graphics.DrawLine(&pen, 12, 15, 16, 15);
        break;
    case Icon::Export:
        graphics.DrawLine(&pen, 12, 4, 12, 15);
        graphics.DrawLine(&pen, 8, 11, 12, 15);
        graphics.DrawLine(&pen, 12, 15, 16, 11);
        graphics.DrawLine(&pen, 4, 15, 4, 20);
        graphics.DrawLine(&pen, 4, 20, 20, 20);
        graphics.DrawLine(&pen, 20, 20, 20, 15);
        break;
    }
    graphics.Restore(state);
}
}
