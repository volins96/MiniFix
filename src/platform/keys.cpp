// SPDX-License-Identifier: GPL-3.0-only
#include "keys.h"

namespace mf {

static const struct { uint16_t scan; const char* name; } kNames[] = {
    {0x01, "Esc"}, {0x0E, "Backspace"}, {0x0F, "Tab"}, {0x1C, "Enter"}, {0x1D, "Left Ctrl"}, {0x2A, "Left Shift"},
    {0x36, "Right Shift"}, {0x37, "Num *"}, {0x38, "Left Alt"}, {0x39, "Space"}, {0x3A, "Caps Lock"},
    {0x3B, "F1"}, {0x3C, "F2"}, {0x3D, "F3"}, {0x3E, "F4"}, {0x3F, "F5"}, {0x40, "F6"}, {0x41, "F7"}, {0x42, "F8"},
    {0x43, "F9"}, {0x44, "F10"}, {0x57, "F11"}, {0x58, "F12"}, {0x64, "F13"}, {0x65, "F14"}, {0x66, "F15"},
    {0x67, "F16"}, {0x68, "F17"}, {0x69, "F18"}, {0x6A, "F19"}, {0x6B, "F20"}, {0x6C, "F21"}, {0x6D, "F22"},
    {0x6E, "F23"}, {0x76, "F24"}, {0x45, "Num Lock"}, {0x46, "Scroll Lock"},
    {0x47, "Num 7"}, {0x48, "Num 8"}, {0x49, "Num 9"}, {0x4A, "Num -"}, {0x4B, "Num 4"}, {0x4C, "Num 5"},
    {0x4D, "Num 6"}, {0x4E, "Num +"}, {0x4F, "Num 1"}, {0x50, "Num 2"}, {0x51, "Num 3"}, {0x52, "Num 0"},
    {0x53, "Num ."}, {0xE01C, "Num Enter"}, {0xE035, "Num /"}, {0xE01D, "Right Ctrl"}, {0xE038, "Right Alt"},
    {0xE037, "Print Screen"}, {kScanPause, "Pause"}, {0xE047, "Home"}, {0xE048, "Arrow Up"}, {0xE049, "Page Up"},
    {0xE04B, "Arrow Left"}, {0xE04D, "Arrow Right"}, {0xE04F, "End"}, {0xE050, "Arrow Down"}, {0xE051, "Page Down"},
    {0xE052, "Insert"}, {0xE053, "Delete"}, {0xE05B, "Left Windows"}, {0xE05C, "Right Windows"}, {0xE05D, "Menu"},
    {0xE020, "Volume Mute"}, {0xE02E, "Volume Down"}, {0xE030, "Volume Up"}, {0xE022, "Play/Pause"},
    {0xE024, "Media Stop"}, {0xE010, "Previous Track"}, {0xE019, "Next Track"},
};

std::string keyName(Key key) {
    if (key.type == Key::Mouse) {
        static const char* const names[] = {"", "Left", "Right", "Middle", "Mouse 4", "Mouse 5"};
        return key.code <= MouseX2 ? names[key.code] : "";
    }
    if (key.type != Key::Keyboard) return {};
    for (const auto& n : kNames)
        if (n.scan == key.code) return n.name;
    if (key.code < 0x80) {
        HKL layout = GetKeyboardLayout(0);
        UINT vk = MapVirtualKeyExW(key.code, MAPVK_VSC_TO_VK, layout);
        UINT ch = vk ? MapVirtualKeyExW(vk, MAPVK_VK_TO_CHAR, layout) & 0x7FFFFFFF : 0;
        if (ch > 0x20 && ch < 0xFFFF) return utf8(std::wstring(1, static_cast<wchar_t>(ch)));
    }
    char buf[16];
    wsprintfA(buf, "Key %02X", key.code);
    return buf;
}

Key keyFromMessage(WPARAM vk, LPARAM lparam) {
    uint16_t scan = static_cast<uint16_t>(lparam >> 16 & 0xFF);
    bool extended = (lparam >> 24 & 1) != 0;
    // Windows reports these two keys with swapped codes in window messages.
    if (vk == VK_PAUSE) return keyboardKey(kScanPause);
    if (vk == VK_NUMLOCK) return keyboardKey(0x45);
    if (vk == VK_SHIFT) extended = false;
    if (scan == 0) {
        UINT full = MapVirtualKeyW(static_cast<UINT>(vk), MAPVK_VK_TO_VSC_EX);
        if (!full) return {};
        scan = static_cast<uint16_t>(full & 0xFF);
        extended = full >> 8 == 0xE0;
    }
    if (scan >= 0x80) return {};
    return keyboardKey(static_cast<uint16_t>(scan | (extended ? 0xE000 : 0)));
}

Key keyFromRaw(const RAWKEYBOARD& raw) {
    if (raw.VKey == 0xFF) return {};  // part of a multi-byte sequence, not a key
    if (raw.VKey == VK_PAUSE || raw.Flags & RI_KEY_E1) return keyboardKey(kScanPause);
    uint16_t scan = raw.MakeCode & 0x7F;
    bool extended = (raw.Flags & RI_KEY_E0) != 0;
    if (scan == 0) {
        UINT full = MapVirtualKeyW(raw.VKey, MAPVK_VK_TO_VSC_EX);
        if (!full) return {};
        scan = static_cast<uint16_t>(full & 0x7F);
        extended = full >> 8 == 0xE0;
    }
    if (raw.VKey == VK_NUMLOCK) extended = false;
    return keyboardKey(static_cast<uint16_t>(scan | (extended ? 0xE000 : 0)));
}

bool isKeyDown(Key key) {
    int vk = 0;
    if (key.type == Key::Mouse) {
        static const int vks[] = {0, VK_LBUTTON, VK_RBUTTON, VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2};
        if (key.code <= MouseX2) vk = vks[key.code];
    } else if (key.type == Key::Keyboard) {
        vk = key.code == kScanPause ? VK_PAUSE : static_cast<int>(MapVirtualKeyW(key.code, MAPVK_VSC_TO_VK_EX));
    }
    return vk && GetAsyncKeyState(vk) < 0;
}

}  // namespace mf
