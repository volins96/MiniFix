// SPDX-License-Identifier: GPL-3.0-only
// Sends clicks and key presses to one window with ordinary window messages.
// The mouse and the window in front are not touched. Games that read the
// devices directly do not see these messages. Some do so only while they are in
// front and hold the mouse, Minecraft since 26.3 for example. Such a game gets
// real clicks for as long as that lasts.
#pragma once
#include <vector>

#include "../core/model.h"
#include "win.h"

namespace mf {

class WindowInput {
public:
    explicit WindowInput(HWND window);
    ~WindowInput() { releaseAll(); }
    WindowInput(const WindowInput&) = delete;
    WindowInput& operator=(const WindowInput&) = delete;

    // x and y are shares of the client area, for mouse buttons. False when
    // Windows refuses the message.
    // `hover`: move the mouse there first, as far as the window can tell.
    bool press(Key key, double x, double y, bool hover = true);

    // How a click reaches the game now. Unsure: the game is in front without holding
    // the mouse, so it has a menu open or is just taking the mouse or letting go of it.
    enum class Way { Message, Real, Unsure };
    Way mouseWay();
    bool readsMouse() const { return holdsMouse_; }  // itself, while it is in front
    // For the next click: the game surely holds the mouse although it does not look like it.
    void trustMouse() { trust_ = true; }
    // Minecraft in front lets go of the mouse only while a menu, the chat or the inventory is open.
    bool showsMouse() const;
    bool hidesMouse() const { return hidesMouse_; }
    // How a mouse move reaches the game now. None: a game that turns the view with the
    // mouse gets no moves in the background, and with a menu open there is no view to turn.
    enum class Move { None, Message, Real };
    Move moveWay() const;
    void moveTo(double x, double y);  // shares of the client area, as a message
    void release(Key key);
    void releaseAll();

private:
    struct Held { Key key; HWND window; LPARAM point; bool real; };
    void up(const Held& h);
    WPARAM buttons() const;  // the held ones
    bool pointsAtGame() const;
    bool takesMouse() const;

    HWND window_;
    bool hidesMouse_ = false;     // this kind of window hides the mouse while the player walks
    bool mayShowMouse_ = false;   // hides it in a way that cannot be seen from outside
    bool messagesOnly_ = false;   // this kind of window takes messages at all times
    bool holdsMouse_ = false;     // the game reads the mouse itself while it is in front
    bool trust_ = false;
    std::vector<Held> held_;
};

}  // namespace mf
