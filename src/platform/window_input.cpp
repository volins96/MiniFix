// SPDX-License-Identifier: GPL-3.0-only
#include "window_input.h"

#include <algorithm>

namespace mf {

// The innermost window at the spot, and the spot inside it.
static HWND windowAt(HWND top, double x, double y, LPARAM& point) {
    RECT r{};
    GetClientRect(top, &r);
    POINT p{std::min(static_cast<LONG>(r.right * x), r.right - 1), std::min(static_cast<LONG>(r.bottom * y), r.bottom - 1)};
    HWND w = top;
    for (;;) {
        HWND child = ChildWindowFromPointEx(w, p, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!child || child == w) break;
        MapWindowPoints(w, child, &p, 1);
        w = child;
    }
    point = MAKELPARAM(p.x, p.y);
    return w;
}

static UINT virtualKey(uint16_t scan) {
    if (scan == kScanPause) return VK_PAUSE;
    // The number pad shares its scan codes with the arrow keys.
    static const BYTE pad[] = {VK_NUMPAD7, VK_NUMPAD8, VK_NUMPAD9, VK_SUBTRACT, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6,
                               VK_ADD, VK_NUMPAD1, VK_NUMPAD2, VK_NUMPAD3, VK_NUMPAD0, VK_DECIMAL};
    if (scan >= 0x47 && scan <= 0x53) return pad[scan - 0x47];
    return MapVirtualKeyW(scan, MAPVK_VSC_TO_VK_EX);
}

static LPARAM keyInfo(uint16_t scan) {
    if (scan == kScanPause) return 1 | 0x45 << 16;
    return 1 | (scan & 0xFF) << 16 | (scan >> 8 == 0xE0 ? 1 << 24 : 0);
}

static WPARAM extraButton(uint16_t button) { return button == MouseX1 ? XBUTTON1 : XBUTTON2; }

bool WindowInput::press(Key key, double x, double y, bool hover) {
    Held h{key, window_, 0};
    BOOL ok = FALSE;
    if (key.type == Key::Keyboard) {
        ok = PostMessageW(h.window, WM_KEYDOWN, virtualKey(key.code), keyInfo(key.code));
    } else if (key.type == Key::Mouse) {
        h.window = windowAt(window_, x, y, h.point);
        if (hover) PostMessageW(h.window, WM_MOUSEMOVE, 0, h.point);
        switch (key.code) {
            case MouseLeft: ok = PostMessageW(h.window, WM_LBUTTONDOWN, MK_LBUTTON, h.point); break;
            case MouseRight: ok = PostMessageW(h.window, WM_RBUTTONDOWN, MK_RBUTTON, h.point); break;
            case MouseMiddle: ok = PostMessageW(h.window, WM_MBUTTONDOWN, MK_MBUTTON, h.point); break;
            default: ok = PostMessageW(h.window, WM_XBUTTONDOWN, MAKEWPARAM(key.code == MouseX1 ? MK_XBUTTON1 : MK_XBUTTON2, extraButton(key.code)), h.point);
        }
    }
    if (ok) held_.push_back(h);
    return ok;
}

void WindowInput::up(const Held& h) {
    if (h.key.type == Key::Keyboard) {
        PostMessageW(h.window, WM_KEYUP, virtualKey(h.key.code), keyInfo(h.key.code) | static_cast<LPARAM>(0xC0000000));
        return;
    }
    switch (h.key.code) {
        case MouseLeft: PostMessageW(h.window, WM_LBUTTONUP, 0, h.point); break;
        case MouseRight: PostMessageW(h.window, WM_RBUTTONUP, 0, h.point); break;
        case MouseMiddle: PostMessageW(h.window, WM_MBUTTONUP, 0, h.point); break;
        default: PostMessageW(h.window, WM_XBUTTONUP, MAKEWPARAM(0, extraButton(h.key.code)), h.point);
    }
}

void WindowInput::release(Key key) {
    auto it = std::find_if(held_.begin(), held_.end(), [&](const Held& h) { return h.key == key; });
    if (it == held_.end()) return;
    up(*it);
    held_.erase(it);
}

void WindowInput::releaseAll() {
    for (; !held_.empty(); held_.pop_back()) up(held_.back());
}

}  // namespace mf
