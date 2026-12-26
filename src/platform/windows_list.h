// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <vector>

#include "win.h"

namespace mf {

struct OpenWindow {
    std::string title;
    std::string exe;
};

// Windows the user can see and switch to, without MiniFix itself.
std::vector<OpenWindow> listOpenWindows();

// File name of the program that owns the window, for example "javaw.exe".
std::string exeOfWindow(HWND window);

bool sameExe(const std::string& a, const std::string& b);

}  // namespace mf
