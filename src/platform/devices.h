// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>
#include <vector>

#include "win.h"

namespace mf {

struct Device {
    std::string id;  // stable between restarts
    std::string name;
    bool mouse = false;
    bool keyboard = false;
};

// Connected mice and keyboards. A device that shows up several times in
// Windows (a mouse with side buttons that type keys, for example) is one entry.
std::vector<Device> listDevices();

// Identifier of the device behind a raw input handle, or "" when unknown.
std::string deviceIdOf(HANDLE rawDevice);

}  // namespace mf
