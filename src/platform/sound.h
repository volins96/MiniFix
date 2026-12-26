// SPDX-License-Identifier: GPL-3.0-only
// The short sounds for turning a tool on and off.
#pragma once
#include <string>

#include "win.h"

namespace mf {

// Plays without waiting: the file, or the sound inside the program when the
// path is empty or cannot be played.
void playSound(const std::wstring& path, int resource);

// Saves the first ten seconds of a sound file as a plain WAV file, so that
// playing it later needs no decoder. False when Windows cannot read it.
bool importSound(const std::wstring& from, const std::wstring& to);

}  // namespace mf
