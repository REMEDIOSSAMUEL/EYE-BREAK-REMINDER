#pragma once

namespace eye {

struct FullscreenRect {
    long left = 0, top = 0, right = 0, bottom = 0;
};

struct FullscreenWindow {
    FullscreenRect frame, monitor;
    bool visible = false;
    bool minimized = false;
    bool cloaked = false;
    bool desktopOrShell = false;
    bool ownProcess = false;
    bool auxiliary = false;
    bool framed = false;
};

inline bool isFullscreenCandidate(const FullscreenWindow& window) {
    return window.visible && !window.minimized && !window.cloaked &&
           !window.desktopOrShell && !window.ownProcess && !window.auxiliary && !window.framed;
}

inline bool isFullscreenWindow(const FullscreenWindow& window) {
    const auto& frame = window.frame;
    const auto& monitor = window.monitor;
    return isFullscreenCandidate(window) && monitor.left < monitor.right && monitor.top < monitor.bottom &&
           frame.left == monitor.left && frame.top == monitor.top &&
           frame.right == monitor.right && frame.bottom == monitor.bottom;
}

} // namespace eye

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>

namespace eye {

// Called on the app's PerMonitorV2 UI thread so all screen rectangles are in physical pixels.
inline bool foregroundFullscreen() {
    const HWND foreground = GetForegroundWindow();
    if (!foreground) return false;

    DWORD process = 0;
    if (!GetWindowThreadProcessId(foreground, &process)) return false;

    const auto style = static_cast<DWORD>(GetWindowLongW(foreground, GWL_STYLE));
    if (!style) return false;
    SetLastError(ERROR_SUCCESS);
    const auto extraStyle = static_cast<DWORD>(GetWindowLongW(foreground, GWL_EXSTYLE));
    if (!extraStyle && GetLastError() != ERROR_SUCCESS) return false;

    FullscreenWindow window;
    window.visible = IsWindowVisible(foreground) != FALSE;
    window.minimized = IsIconic(foreground) != FALSE;
    window.desktopOrShell = foreground == GetDesktopWindow() || foreground == GetShellWindow();
    window.ownProcess = process == GetCurrentProcessId();
    window.auxiliary = (style & WS_CHILD) || (extraStyle & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE));
    // Browser full-screen transitions remove their chrome but can retain WS_MAXIMIZE.
    window.framed = (style & (WS_CAPTION | WS_THICKFRAME)) ||
                    (extraStyle & (WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE));
    if (!isFullscreenCandidate(window)) return false;

    DWORD cloaked = 0;
    window.cloaked = SUCCEEDED(DwmGetWindowAttribute(foreground, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked;
    if (window.cloaked) return false;

    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const HMONITOR monitor = MonitorFromWindow(foreground, MONITOR_DEFAULTTONULL);
    if (!monitor || !GetMonitorInfoW(monitor, &info)) return false;

    RECT frame{};
    if (FAILED(DwmGetWindowAttribute(foreground, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) &&
        !GetWindowRect(foreground, &frame)) return false;

    window.frame = {frame.left, frame.top, frame.right, frame.bottom};
    const RECT& bounds = info.rcMonitor;
    window.monitor = {bounds.left, bounds.top, bounds.right, bounds.bottom};
    return isFullscreenWindow(window) && GetForegroundWindow() == foreground;
}

} // namespace eye
#endif
