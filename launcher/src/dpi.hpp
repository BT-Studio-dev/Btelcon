#pragma once

// The per-window DPI calls came with Windows 10: they are looked up when the program runs, so that it still starts on Windows 7 and 8,
// where the whole screen has one DPI.

#include <windows.h>

namespace launcher {

inline UINT screenDpi() {
    const HDC screen = GetDC(nullptr);
    const int dpi = screen != nullptr ? GetDeviceCaps(screen, LOGPIXELSX) : 0;
    if (screen != nullptr) ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<UINT>(dpi) : 96;
}

inline UINT dpiOfWindow(HWND window) {
    using Fn = UINT(WINAPI*)(HWND);
    static const auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow")));
    return fn != nullptr && window != nullptr ? fn(window) : screenDpi();
}

inline void adjustWindowRect(RECT& rect, DWORD style, UINT dpi) {
    using Fn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static const auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi")));
    if (fn != nullptr) fn(&rect, style, FALSE, 0, dpi);
    else AdjustWindowRectEx(&rect, style, FALSE, 0);
}

}  // namespace launcher
