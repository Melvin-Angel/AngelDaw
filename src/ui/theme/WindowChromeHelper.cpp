#include "WindowChromeHelper.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace angeldaw {

void applyDarkTitleBar(juce::TopLevelWindow* window) {
#ifdef _WIN32
    if (!window) return;
    if (auto* peer = window->getPeer()) {
        HWND hwnd = static_cast<HWND>(peer->getNativeHandle());
        if (!hwnd) return;
        const BOOL useDark = TRUE;
        constexpr DWORD kDarkModeAttr = 20;
        constexpr DWORD kDarkModeAttrFallback = 19;
        if (FAILED(::DwmSetWindowAttribute(hwnd, kDarkModeAttr, &useDark, sizeof(useDark)))) {
            ::DwmSetWindowAttribute(hwnd, kDarkModeAttrFallback, &useDark, sizeof(useDark));
        }
        constexpr DWORD kCaptionColorAttr = 35;
        const COLORREF captionColor = RGB(0x19, 0x1C, 0x20); // #191C20
        ::DwmSetWindowAttribute(hwnd, kCaptionColorAttr, &captionColor, sizeof(captionColor));
    }
#else
    juce::ignoreUnused(window);
#endif
}

} // namespace angeldaw
