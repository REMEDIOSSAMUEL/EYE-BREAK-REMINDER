#pragma once

// Original 24-unit line icons, rendered at the control's current DPI.
namespace eye::fluent {
enum class Icon { Overview, History, Settings, About, Calendar, Audio, Reminder, Appearance, Export };

inline Gdiplus::Color color(COLORREF value) {
    return {255, GetRValue(value), GetGValue(value), GetBValue(value)};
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
