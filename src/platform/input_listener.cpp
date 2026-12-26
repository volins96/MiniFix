// SPDX-License-Identifier: GPL-3.0-only
#include "input_listener.h"

#include "devices.h"
#include "keys.h"
#include "output.h"

namespace mf {

constexpr UINT kMsgListen = WM_APP + 1, kMsgForget = WM_APP + 2;
constexpr USHORT kUsagePageGeneric = 1, kUsageMouse = 2, kUsageKeyboard = 6;

InputListener::InputListener(Handler handler) : handler_(std::move(handler)) {
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    thread_ = std::thread([this, ready] { threadMain(ready); });
    WaitForSingleObject(ready, INFINITE);
    CloseHandle(ready);
}

InputListener::~InputListener() {
    if (window_) PostMessageW(window_, WM_CLOSE, 0, 0);
    thread_.join();
}

void InputListener::listenTo(bool keyboard, bool mouse) { PostMessageW(window_, kMsgListen, keyboard, mouse); }
void InputListener::forgetDevices() { PostMessageW(window_, kMsgForget, 0, 0); }

void InputListener::apply(bool keyboard, bool mouse) {
    auto set = [this](USHORT usage, bool on) {
        RAWINPUTDEVICE d{kUsagePageGeneric, usage, on ? RIDEV_INPUTSINK : static_cast<DWORD>(RIDEV_REMOVE), on ? window_ : nullptr};
        return RegisterRawInputDevices(&d, 1, sizeof d) != 0;
    };
    if (keyboard != keyboard_ && set(kUsageKeyboard, keyboard)) keyboard_ = keyboard;
    if (mouse != mouse_ && set(kUsageMouse, mouse)) mouse_ = mouse;
}

void InputListener::threadMain(HANDLE ready) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"MiniFixInput";
    RegisterClassW(&wc);
    window_ = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, this);
    SetEvent(ready);
    MSG msg;
    while (window_ && GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
}

LRESULT CALLBACK InputListener::proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<InputListener*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    switch (m) {
        case WM_INPUT: self->onRaw(reinterpret_cast<HRAWINPUT>(lp)); break;
        case kMsgListen: self->apply(wp != 0, lp != 0); return 0;
        case kMsgForget: self->ids_.clear(); return 0;
        case WM_CLOSE: self->apply(false, false); DestroyWindow(w); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

void InputListener::onRaw(HRAWINPUT input) {
    RAWINPUT raw;
    UINT size = sizeof raw;
    if (GetRawInputData(input, RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)) return;
    HANDLE device = raw.header.hDevice;
    auto id = [this, device]() -> std::string {
        auto it = ids_.find(device);
        if (it == ids_.end()) it = ids_.emplace(device, deviceIdOf(device)).first;
        return it->second;
    };
    if (raw.header.dwType == RIM_TYPEMOUSE) {
        const RAWMOUSE& m = raw.data.mouse;
        if (!m.usButtonFlags || m.ulExtraInformation == kOwnInputTag) return;
        static const struct { USHORT down, up; uint16_t button; } map[] = {
            {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, MouseMiddle},
            {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, MouseX1},
            {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, MouseX2},
        };
        for (const auto& b : map) {
            if (m.usButtonFlags & b.down) handler_(mouseKey(b.button), true, id);
            if (m.usButtonFlags & b.up) handler_(mouseKey(b.button), false, id);
        }
    } else if (raw.header.dwType == RIM_TYPEKEYBOARD) {
        const RAWKEYBOARD& k = raw.data.keyboard;
        if (k.ExtraInformation == kOwnInputTag) return;
        if (Key key = keyFromRaw(k)) handler_(key, !(k.Flags & RI_KEY_BREAK), id);
    }
}

}  // namespace mf
