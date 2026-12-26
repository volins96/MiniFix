// SPDX-License-Identifier: GPL-3.0-only
#include "ui/app.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int) {
    // Only load system libraries from the Windows folder, never from the
    // folder the program was downloaded to.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    // Keep precise timers while the window is minimized or behind a game.
    PROCESS_POWER_THROTTLING_STATE power{};
    power.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    power.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | 0x4 /* IGNORE_TIMER_RESOLUTION */;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &power, sizeof power);

    static mf::App app;
    return app.run(instance, wcsstr(args, L"--tray") != nullptr);
}
