// SPDX-License-Identifier: GPL-3.0-only
#include "window_input.h"

#include "output.h"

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

static WPARAM flag(uint16_t button) {
    switch (button) {
        case MouseLeft: return MK_LBUTTON;
        case MouseRight: return MK_RBUTTON;
        case MouseMiddle: return MK_MBUTTON;
        default: return button == MouseX1 ? MK_XBUTTON1 : MK_XBUTTON2;
    }
}

WindowInput::WindowInput(HWND window) : window_(window) {
    wchar_t name[64]{};
    GetClassNameW(window, name, 64);
    messagesOnly_ = !lstrcmpW(name, L"GLFW30") || !lstrcmpW(name, L"LWJGL");  // Minecraft up to 26.2
    holdsMouse_ = !lstrcmpW(name, L"SDL_app");
    hidesMouse_ = messagesOnly_ || holdsMouse_;
    mayShowMouse_ = !lstrcmpW(name, L"LWJGL");
}

// A real click goes to the window under the mouse, whichever is in front.
bool WindowInput::pointsAtGame() const {
    POINT p{};
    return GetCursorPos(&p) && GetAncestor(WindowFromPoint(p), GA_ROOT) == window_;
}

// While the player walks, the game hides the mouse and does not let it out of the window.
// One of the two is enough: over a remote connection the mouse looks visible all the time,
// and in a game that fills the screen nothing tells that the mouse is kept inside.
bool WindowInput::takesMouse() const {
    CURSORINFO c{};
    c.cbSize = sizeof c;
    if (GetCursorInfo(&c) && (!(c.flags & CURSOR_SHOWING) || !c.hCursor)) return true;
    RECT clip{}, r{}, both{};
    if (!GetClipCursor(&clip) || !GetWindowRect(window_, &r)) return false;
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const RECT all{x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    return !EqualRect(&clip, &all) && IntersectRect(&both, &clip, &r) && EqualRect(&both, &clip);
}

bool WindowInput::showsMouse() const { return hidesMouse_ && GetForegroundWindow() == window_ && !takesMouse(); }

WindowInput::Way WindowInput::mouseWay() {
    if (messagesOnly_ || GetForegroundWindow() != window_) return Way::Message;
    if ((takesMouse() || trust_) && pointsAtGame()) {
        holdsMouse_ = true;
        return Way::Real;
    }
    return holdsMouse_ ? Way::Unsure : Way::Message;
}

WPARAM WindowInput::buttons() const {
    WPARAM all = 0;
    for (const Held& h : held_)
        if (h.key.type == Key::Mouse) all |= flag(h.key.code);
    return all;
}

bool WindowInput::press(Key key, double x, double y, bool hover) {
    Held h{key, window_, 0, false};
    BOOL ok = FALSE;
    if (key.type == Key::Keyboard) {
        ok = PostMessageW(h.window, WM_KEYDOWN, virtualKey(key.code), keyInfo(key.code));
    } else if (key.type == Key::Mouse && mouseWay() == Way::Real) {
        h.window = windowAt(window_, x, y, h.point);
        h.real = true;
        ok = sendInput(key, false);
    } else if (key.type == Key::Mouse) {
        const WPARAM all = buttons() | flag(key.code);
        h.window = windowAt(window_, x, y, h.point);
        if (hover) PostMessageW(h.window, WM_MOUSEMOVE, buttons(), h.point);
        switch (key.code) {
            case MouseLeft: ok = PostMessageW(h.window, WM_LBUTTONDOWN, all, h.point); break;
            case MouseRight: ok = PostMessageW(h.window, WM_RBUTTONDOWN, all, h.point); break;
            case MouseMiddle: ok = PostMessageW(h.window, WM_MBUTTONDOWN, all, h.point); break;
            default: ok = PostMessageW(h.window, WM_XBUTTONDOWN, MAKEWPARAM(all, extraButton(key.code)), h.point);
        }
    }
    if (ok) held_.push_back(h);
    return ok;
}

WindowInput::Move WindowInput::moveWay() const {
    if (GetForegroundWindow() == window_ && (takesMouse() || mayShowMouse_)) return Move::Real;
    return hidesMouse_ ? Move::None : Move::Message;
}

void WindowInput::moveTo(double x, double y) {
    LPARAM point = 0;
    const HWND w = windowAt(window_, x, y, point);
    PostMessageW(w, WM_MOUSEMOVE, buttons(), point);
}

void WindowInput::up(const Held& h) {
    if (h.key.type == Key::Keyboard) {
        PostMessageW(h.window, WM_KEYUP, virtualKey(h.key.code), keyInfo(h.key.code) | static_cast<LPARAM>(0xC0000000));
        return;
    }
    // The game may have taken the mouse or let go of it since the button went down.
    const bool real = mouseWay() == Way::Real;
    if (h.real || real) sendInput(h.key, true);
    trust_ = false;
    if (real) return;
    const WPARAM all = buttons() & ~flag(h.key.code);
    switch (h.key.code) {
        case MouseLeft: PostMessageW(h.window, WM_LBUTTONUP, all, h.point); break;
        case MouseRight: PostMessageW(h.window, WM_RBUTTONUP, all, h.point); break;
        case MouseMiddle: PostMessageW(h.window, WM_MBUTTONUP, all, h.point); break;
        default: PostMessageW(h.window, WM_XBUTTONUP, MAKEWPARAM(all, extraButton(h.key.code)), h.point);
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
