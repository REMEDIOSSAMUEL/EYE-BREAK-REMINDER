#pragma once
#include <windows.h>
#include <shellapi.h>
#include <WebView2.h>

namespace eye::web {
inline constexpr wchar_t runtimeRegistration[] = L"Software\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";
inline constexpr wchar_t officialDownload[] = L"https://developer.microsoft.com/microsoft-edge/webview2/#download-section";

inline bool runtimeRegistered(HKEY root, DWORD view) {
    wchar_t version[64]{};
    DWORD size = sizeof(version);
    if (RegGetValueW(root, runtimeRegistration, L"pv", RRF_RT_REG_SZ | view, nullptr, version, &size) != ERROR_SUCCESS)
        return false;
    bool digit = false, positive = false;
    int parts = 1;
    for (const auto* it = version; *it; ++it) {
        if (*it == L'.' && digit) { ++parts; digit = false; }
        else if (*it >= L'0' && *it <= L'9') { digit = true; positive = positive || *it != L'0'; }
        else return false;
    }
    return parts == 4 && digit && positive;
}
inline bool runtimeAvailable() {
    if (!runtimeRegistered(HKEY_CURRENT_USER, 0) && !runtimeRegistered(HKEY_LOCAL_MACHINE, RRF_SUBKEY_WOW6432KEY))
        return false;
    PWSTR version = nullptr;
    const auto status = GetAvailableCoreWebView2BrowserVersionString(nullptr, &version);
    const bool available = SUCCEEDED(status) && version && *version;
    CoTaskMemFree(version);
    return available;
}
inline void offerRuntimeDownload(HWND owner = nullptr) {
    if (MessageBoxW(owner,
        L"Eye Break Reminder requires the Microsoft Evergreen WebView2 Runtime.\n\n"
        L"Open Microsoft's download page? If this PC is offline, download the Evergreen Standalone Installer for x64 on another PC.",
        L"Microsoft WebView2 Runtime required", MB_ICONINFORMATION | MB_YESNO | MB_DEFBUTTON2) == IDYES) {
        const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(owner, L"open", officialDownload, nullptr, nullptr, SW_SHOWNORMAL));
        if (result <= 32) MessageBoxW(owner, officialDownload, L"Microsoft WebView2 Runtime download", MB_OK | MB_ICONINFORMATION);
    }
}
}
