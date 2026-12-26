// SPDX-License-Identifier: GPL-3.0-only
// Notices shortcut keys with Raw Input. Unlike a keyboard hook this does not
// sit between the keyboard and the games, so it cannot slow them down.
#pragma once
#include <functional>
#include <string>
#include <thread>
#include <unordered_map>

#include "../core/model.h"
#include "win.h"

namespace mf {

class InputListener {
public:
    // Called on the listener thread. `deviceId` looks up the source on demand.
    using Handler = std::function<void(Key key, bool down, const std::function<std::string()>& deviceId)>;

    explicit InputListener(Handler handler);
    ~InputListener();

    // Only listens to what has a shortcut assigned. Without any, Windows
    // sends nothing and the thread sleeps.
    void listenTo(bool keyboard, bool mouse);
    void forgetDevices();  // call when a device was connected or removed

private:
    void threadMain(HANDLE ready);
    static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
    void onRaw(HRAWINPUT input);
    void apply(bool keyboard, bool mouse);

    Handler handler_;
    HWND window_ = nullptr;
    bool keyboard_ = false, mouse_ = false;
    std::unordered_map<HANDLE, std::string> ids_;
    std::thread thread_;
};

}  // namespace mf
