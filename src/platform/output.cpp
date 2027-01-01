// SPDX-License-Identifier: GPL-3.0-only
#include "output.h"

#include <algorithm>

namespace mf {

bool sendInput(Key key, bool up) {
    INPUT in{};
    if (key.type == Key::Mouse) {
        uint16_t button = key.code;
        // SendInput speaks about physical buttons; follow the "swap buttons" setting.
        if (button <= MouseRight && GetSystemMetrics(SM_SWAPBUTTON)) button = button == MouseLeft ? MouseRight : MouseLeft;
        in.type = INPUT_MOUSE;
        switch (button) {
            case MouseLeft: in.mi.dwFlags = up ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_LEFTDOWN; break;
            case MouseRight: in.mi.dwFlags = up ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_RIGHTDOWN; break;
            case MouseMiddle: in.mi.dwFlags = up ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_MIDDLEDOWN; break;
            default:
                in.mi.dwFlags = up ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
                in.mi.mouseData = button == MouseX1 ? XBUTTON1 : XBUTTON2;
        }
        in.mi.dwExtraInfo = kOwnInputTag;
    } else if (key.type == Key::Keyboard) {
        in.type = INPUT_KEYBOARD;
        in.ki.dwExtraInfo = kOwnInputTag;
        in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        if (key.code == kScanPause) {
            in.ki.wVk = VK_PAUSE;
        } else {
            // Scan codes also reach games that read the keyboard directly.
            in.ki.wScan = key.code & 0xFF;
            in.ki.dwFlags |= KEYEVENTF_SCANCODE | (key.code >> 8 == 0xE0 ? KEYEVENTF_EXTENDEDKEY : 0);
        }
    } else {
        return false;
    }
    return SendInput(1, &in, sizeof in) == 1;
}

void Output::press(Key key) {
    if (std::find(held_.begin(), held_.end(), key) == held_.end()) held_.push_back(key);
    sendInput(key, false);
}

void Output::release(Key key) {
    auto it = std::find(held_.begin(), held_.end(), key);
    if (it != held_.end()) held_.erase(it);
    sendInput(key, true);
}

void Output::moveMouse(int dx, int dy) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = dx;
    in.mi.dy = dy;
    in.mi.dwFlags = MOUSEEVENTF_MOVE;
    in.mi.dwExtraInfo = kOwnInputTag;
    SendInput(1, &in, sizeof in);
}

void Output::releaseAll() {
    while (!held_.empty()) {
        Key k = held_.back();
        held_.pop_back();
        sendInput(k, true);
    }
}

}  // namespace mf
