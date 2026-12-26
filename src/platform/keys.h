// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "../core/model.h"
#include "win.h"

namespace mf {

// Name shown to the user. Letters follow the active keyboard layout.
std::string keyName(Key key);

// Translates WM_(SYS)KEYDOWN / WM_(SYS)KEYUP to a key. Returns no key for
// events that do not belong to a real key press.
Key keyFromMessage(WPARAM vk, LPARAM lparam);

// Translates raw keyboard input the same way.
Key keyFromRaw(const RAWKEYBOARD& raw);

// Is the key physically or logically down right now?
bool isKeyDown(Key key);

}  // namespace mf
