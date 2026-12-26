// SPDX-License-Identifier: GPL-3.0-only
// Files, start with Windows, and the check for new versions.
#pragma once
#include <functional>
#include <string>

#include "win.h"

namespace mf {

// Folder of the settings: next to the program when a file named "portable.txt"
// is there, otherwise %APPDATA%\MiniFix.
std::wstring dataFolder();

bool readFile(const std::wstring& path, std::string& out);
// Writes a new file first and then swaps it in, so a crash never leaves half a file.
bool writeFile(const std::wstring& path, const std::string& text);

// While on, Windows does not go to sleep by itself. The screen may still turn off.
void keepAwake(bool on);

bool startsWithWindows();
bool setStartWithWindows(bool on);

// Asks GitHub for the newest release on a short-lived thread and calls back
// there with its version, "1.1.0". Does not call back when it cannot be reached.
void checkForUpdate(std::function<void(std::string)> found);

}  // namespace mf
