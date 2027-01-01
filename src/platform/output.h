// SPDX-License-Identifier: GPL-3.0-only
// Sends clicks and key presses with the documented SendInput function and
// remembers what is held down, so that everything can always be released.
#pragma once
#include <vector>

#include "../core/model.h"
#include "win.h"

namespace mf {

// Marks the program's own input so that a macro can never trigger a shortcut.
constexpr ULONG_PTR kOwnInputTag = 0x4D694669;

// One press or release. False when Windows refuses it.
bool sendInput(Key key, bool up);

class Output {
public:
    ~Output() { releaseAll(); }
    void press(Key key);
    void release(Key key);
    void moveMouse(int dx, int dy);
    void releaseAll();
    bool holdsAnything() const { return !held_.empty(); }

private:
    std::vector<Key> held_;
};

}  // namespace mf
