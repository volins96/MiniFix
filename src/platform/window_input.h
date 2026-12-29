// SPDX-License-Identifier: GPL-3.0-only
// Sends clicks and key presses to one window with ordinary window messages.
// The mouse and the window in front are not touched. Games that read the
// devices directly do not see these messages.
#pragma once
#include <vector>

#include "../core/model.h"
#include "win.h"

namespace mf {

class WindowInput {
public:
    explicit WindowInput(HWND window) : window_(window) {}
    ~WindowInput() { releaseAll(); }
    WindowInput(const WindowInput&) = delete;
    WindowInput& operator=(const WindowInput&) = delete;

    // x and y are shares of the client area, for mouse buttons. False when
    // Windows refuses the message.
    // `hover`: move the mouse there first, as far as the window can tell.
    bool press(Key key, double x, double y, bool hover = true);
    void release(Key key);
    void releaseAll();

private:
    struct Held { Key key; HWND window; LPARAM point; };
    static void up(const Held& h);

    HWND window_;
    std::vector<Held> held_;
};

}  // namespace mf
