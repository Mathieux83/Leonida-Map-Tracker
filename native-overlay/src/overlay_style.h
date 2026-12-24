#pragma once
#include <windows.h>

namespace lmap {

// Extended styles of the overlay window. Menu closed: the mouse must reach the game's window below.
// WS_EX_TRANSPARENT alone does not let it through to a window of another thread: without
// WS_EX_LAYERED, Windows sends the wheel (always for the window under the cursor) to the overlay.
// WS_EX_LAYERED stays on with the menu open, where the window takes the mouse again.
// copied: the picture is copied to the window with UpdateLayeredWindow instead of DirectComposition,
// which Wine has not (Proton, #8). Such a window needs its redirection bitmap.
inline constexpr DWORD overlayExStyle(bool menuOpen, bool copied = false) {
    const DWORD base = (copied ? 0 : WS_EX_NOREDIRECTIONBITMAP) | WS_EX_TOPMOST | WS_EX_TOOLWINDOW |
                       WS_EX_LAYERED;
    return menuOpen ? base : base | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
}

// Sets the styles on the window (new or existing); the caller applies them with SWP_FRAMECHANGED.
inline void applyOverlayStyle(HWND hwnd, bool menuOpen, bool copied = false) {
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, static_cast<LONG_PTR>(overlayExStyle(menuOpen, copied)));
    // A layered window is not shown without it; a copied one would no longer take UpdateLayeredWindow
    if (!copied) SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
}

// Whether `upper` is above `lower` in the desktop's order of windows. The overlay is "always on top", but so
// is a game that puts itself there when it takes the focus back: the last one to do it wins (#24).
inline bool windowAbove(HWND upper, HWND lower) {
#ifndef _WIN32
    return true;  // PengVIn (Linux): the mod draws in the launcher's own window, there is no order to lose
#else
    int steps = 0;
    for (HWND h = GetWindow(lower, GW_HWNDPREV); h && steps < 4096; h = GetWindow(h, GW_HWNDPREV), ++steps) {
        if (h == upper) return true;
    }
    return false;
#endif
}

}  // namespace lmap
