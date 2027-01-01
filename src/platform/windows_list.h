// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <vector>

#include "win.h"

namespace mf {

struct OpenWindow {
    std::string title;
    std::string exe;
    HWND window = nullptr;
};

// Windows the user can see and switch to, without MiniFix itself.
std::vector<OpenWindow> listOpenWindows();

// The window of the background macro: the chosen one while it is open, otherwise
// the one of that program. `several`: more than one fits and the user has to choose.
struct GameWindow {
    HWND window = nullptr;
    bool several = false;
};
GameWindow findGame(const std::vector<OpenWindow>& open, const std::string& exe, const std::string& title, HWND chosen);
GameWindow findGame(const std::string& exe, const std::string& title, HWND chosen);

// File name of the program that owns the window, for example "javaw.exe".
std::string exeOfWindow(HWND window);

// True when the program of the window runs with more rights than MiniFix, for
// example as administrator. Windows then drops all input MiniFix sends to it.
// Programs that belong to Windows itself, like the Task Manager, do not count.
bool blocksInput(HWND window);

bool coversScreen(HWND window);

bool sameExe(const std::string& a, const std::string& b);
inline bool isJava(const std::string& exe) { return sameExe(exe, "javaw.exe") || sameExe(exe, "java.exe"); }

}  // namespace mf
