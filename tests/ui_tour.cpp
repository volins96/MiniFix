// SPDX-License-Identifier: GPL-3.0-only
// Starts the real program with empty settings, uses it with mouse and keyboard
// and saves a picture of every page. Then checks the settings it has written.
//   ui_tour.exe <MiniFix.exe> <output folder>
#include "../src/platform/win.h"

#include <psapi.h>

#include <string>

#include "../src/core/model.h"
#include "../src/platform/system.h"
#include "check.h"

using namespace mf;

static HWND g_window;
static std::wstring g_out;

static void picture(const wchar_t* name, POINT p, SIZE r) {
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), r.cx, -r.cy, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ old = SelectObject(dc, bmp);
    BitBlt(dc, 0, 0, r.cx, r.cy, screen, p.x, p.y, SRCCOPY);
    GdiFlush();
    DWORD size = static_cast<DWORD>(r.cx * r.cy * 4);
    BITMAPFILEHEADER fh{0x4D42, static_cast<DWORD>(sizeof fh + sizeof bi.bmiHeader + size), 0, 0, sizeof fh + sizeof bi.bmiHeader};
    std::string file(reinterpret_cast<char*>(&fh), sizeof fh);
    file.append(reinterpret_cast<char*>(&bi.bmiHeader), sizeof bi.bmiHeader);
    file.append(static_cast<char*>(bits), size);
    CHECK(writeFile(g_out + L"\\" + name + L".bmp", file));
    SelectObject(dc, old);
    DeleteObject(bmp);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

static void shot(const wchar_t* name) {
    Sleep(250);
    RECT r;
    GetClientRect(g_window, &r);
    POINT p{0, 0};
    ClientToScreen(g_window, &p);
    picture(name, p, {r.right, r.bottom});
}

static void taskbar(const wchar_t* name) {
    Sleep(1000);
    RECT r{};
    CHECK(GetWindowRect(FindWindowW(L"Shell_TrayWnd", nullptr), &r));
    picture(name, {r.left, r.top}, {r.right - r.left, r.bottom - r.top});
}

static LRESULT windowIcon() { return SendMessageW(g_window, WM_GETICON, ICON_BIG, 0); }

static void mouse(DWORD flags) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof in);
    Sleep(60);
}
static void moveTo(int x, int y) {
    int dpi = static_cast<int>(GetDpiForWindow(g_window));
    POINT p{x * dpi / 96, y * dpi / 96};
    ClientToScreen(g_window, &p);
    SetCursorPos(p.x, p.y);
    Sleep(60);
}
static void click(int x, int y) {
    moveTo(x, y);
    mouse(MOUSEEVENTF_LEFTDOWN);
    mouse(MOUSEEVENTF_LEFTUP);
    Sleep(100);
}
static void key(WORD vk, int times = 1) {
    for (; times > 0; --times) {
        for (DWORD up : {0u, static_cast<unsigned>(KEYEVENTF_KEYUP)}) {
            INPUT in{};
            in.type = INPUT_KEYBOARD;
            in.ki.wVk = vk;
            in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
            in.ki.dwFlags = up;
            SendInput(1, &in, sizeof in);
            Sleep(40);
        }
    }
}

static void memory(HANDLE process, const char* when) {
    PROCESS_MEMORY_COUNTERS_EX m{};
    m.cb = sizeof m;
    K32GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
    std::printf("memory while %s: %.1f MB private, %.1f MB working set\n", when, static_cast<double>(m.PrivateUsage) / 1048576, static_cast<double>(m.WorkingSetSize) / 1048576);
}

static void processorTime(HANDLE process, const char* when) {
    FILETIME a, b, k0, u0, k1, u1;
    GetProcessTimes(process, &a, &b, &k0, &u0);
    Sleep(5000);
    GetProcessTimes(process, &a, &b, &k1, &u1);
    std::printf("processor time in 5 s, %s: %.1f ms\n", when, (k1.dwLowDateTime - k0.dwLowDateTime + u1.dwLowDateTime - u0.dwLowDateTime) / 1e4);
}

// Exits like the menu next to the clock does.
static void quit(HANDLE process) {
    PostMessageW(g_window, RegisterWindowMessageW(L"MiniFix.Quit"), 0, 0);
    CHECK(WaitForSingleObject(process, 5000) == WAIT_OBJECT_0);
    CloseHandle(process);
}

static HANDLE start(const wchar_t* exe) {
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(exe, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    g_window = nullptr;
    for (int i = 0; i < 200 && !(g_window && IsWindowVisible(g_window)); ++i, Sleep(50)) g_window = FindWindowW(L"MiniFixWindow", nullptr);
    CHECK(g_window != nullptr);
    Sleep(800);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    g_out = argv[2];
    CreateDirectoryW(g_out.c_str(), nullptr);
    std::wstring data = g_out + L"\\data";
    CreateDirectoryW(data.c_str(), nullptr);
    std::wstring settings = data + L"\\settings.json";
    DeleteFileW(settings.c_str());
    SetEnvironmentVariableW(L"MINIFIX_DATA", data.c_str());
    SetEnvironmentVariableW(L"MINIFIX_OFFLINE", L"1");

    DEVMODEW mode{};
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 1920;
    mode.dmPelsHeight = 1080;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    if (GetSystemMetrics(SM_CXSCREEN) < 1300) ChangeDisplaySettingsW(&mode, 0);

    std::wstring cmd = L"\"" + std::wstring(argv[1]) + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(argv[1], cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    for (int i = 0; i < 200 && !(g_window && IsWindowVisible(g_window)); ++i, Sleep(50)) g_window = FindWindowW(L"MiniFixWindow", nullptr);
    CHECK(g_window != nullptr);
    if (!g_window) return testResult();
    Sleep(800);
    RECT rc;
    GetClientRect(g_window, &rc);
    int w = rc.right * 96 / static_cast<int>(GetDpiForWindow(g_window));
    int h = rc.bottom * 96 / static_cast<int>(GetDpiForWindow(g_window));
    std::printf("window %ld x %ld\n", rc.right, rc.bottom);

    // Accept the warning with the keyboard only.
    shot(L"01-welcome");
    key(VK_TAB, 5);
    key(VK_RETURN);
    shot(L"02-mouse");

    click(130, 120);
    click(420, 222);  // shortcut
    shot(L"03-listening");
    key(VK_F6);
    int right = 262 + (w - 288 + 16) / 2;
    click(right + 280, 495);  // speed slider
    key(VK_RIGHT, 2);
    shot(L"04-speed");
    click(right + 30, 186);  // window lock
    click(w - 90, 230);      // choose a window
    shot(L"05-windows");
    key(VK_ESCAPE);
    shot(L"06-lock");

    click(130, 220);
    shot(L"07-keyboard");
    INPUT wheel{};
    wheel.type = INPUT_MOUSE;
    wheel.mi.dwFlags = MOUSEEVENTF_WHEEL;
    wheel.mi.mouseData = static_cast<DWORD>(-20 * WHEEL_DELTA);
    moveTo(262 + (w - 288) / 2, 80);
    SendInput(1, &wheel, sizeof wheel);
    Sleep(200);
    click(400, h - 58);  // the record button ends 28 above the end of the page
    key('W');
    key(VK_SPACE);
    shot(L"08-recording");
    key(VK_ESCAPE);
    shot(L"09-recorded");

    click(130, 320);
    shot(L"10-anti-afk");
    click(214, 30);  // tools tab keeps the tool
    click(290, 30);
    shot(L"11-profiles");
    click(375, 30);
    shot(L"12-settings");
    click(130, h - 105);
    shot(L"13-devices");

    click(130, 120);
    click(w - 183, 30);  // language list
    shot(L"14-language");
    click(w - 183, 125);  // Turkish
    click(w - 336, 30);   // bell
    shot(L"15-turkish-bell");
    key(VK_ESCAPE);

    // Longest texts, light theme and the smallest window.
    click(w - 183, 30);
    click(w - 183, 205);  // Russian
    click(w - 396, 30);   // sun
    click(right + 30, 186);  // window lock off
    click(right + 400, 390);  // manual speed
    shot(L"16-manual-russian-light");
    taskbar(L"22-taskbar-ready");
    LRESULT ready = windowIcon();
    CHECK(ready != 0);
    click(w - 90, 110);  // start; waits because MiniFix itself is in front
    click(130, 220);
    click(w - 90, 110);
    shot(L"17-two-tools");
    taskbar(L"23-taskbar-running");
    CHECK(windowIcon() != ready);  // with the green dot
    click(w - 90, 170);            // it stays until the last tool stops; the warning moves the button
    CHECK(windowIcon() != ready);
    click(130, 120);
    click(w - 90, 110);
    CHECK(windowIcon() == ready);
    taskbar(L"24-taskbar-stopped");
    click(w - 90, 110);
    click(130, 220);
    click(w - 90, 110);
    Sleep(300);
    memory(pi.hProcess, "open");
    SetWindowPos(g_window, nullptr, 0, 0, 960, 600, SWP_NOMOVE | SWP_NOZORDER);
    Sleep(200);
    shot(L"18-small-keyboard");
    click(130, 320);
    shot(L"19-small-anti-afk");
    click(130, 120);
    shot(L"20-small-mouse");
    click(330, 30);
    shot(L"21-small-profiles");
    Sleep(1000);

    std::string text;
    Settings s;
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    CHECK(s.riskAccepted);
    CHECK(s.profile().mouse.hotkey == keyboardKey(0x40));
    std::printf("speed %d, language %d, actions %d\n", s.profile().mouse.autoCps, static_cast<int>(s.lang), static_cast<int>(s.profile().keyboard.current().actions.size()));
    CHECK(s.profile().mouse.autoCps > 50);
    CHECK(!s.profile().lock.on && s.profile().mouse.manual);
    CHECK(s.profile().keyboard.current().actions.size() == 4);
    CHECK(s.lang == Lang::Russian && s.lightTheme);

    // Closing keeps the program next to the clock.
    PostMessageW(g_window, WM_CLOSE, 0, 0);
    Sleep(500);
    CHECK(!IsWindowVisible(g_window) && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT);
    // A second start only brings the first one back.
    PROCESS_INFORMATION second{};
    CreateProcessW(argv[1], cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &second);
    CHECK(WaitForSingleObject(second.hProcess, 5000) == WAIT_OBJECT_0);
    Sleep(500);
    CHECK(IsWindowVisible(g_window));

    // What it costs next to the clock, first with the tools still on, then with nothing running.
    PostMessageW(g_window, WM_CLOSE, 0, 0);
    Sleep(1000);
    processorTime(pi.hProcess, "tools on");
    CreateProcessW(argv[1], cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &second);
    CHECK(WaitForSingleObject(second.hProcess, 5000) == WAIT_OBJECT_0);
    Sleep(500);
    GetClientRect(g_window, &rc);
    click(rc.right * 96 / static_cast<int>(GetDpiForWindow(g_window)) - 275, 30);  // panic
    CHECK(windowIcon() == ready);
    PostMessageW(g_window, WM_CLOSE, 0, 0);
    Sleep(1000);
    processorTime(pi.hProcess, "nothing running");
    memory(pi.hProcess, "next to the clock");
    quit(pi.hProcess);

    // The window lock survives closing the window, but is off after the next start.
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    s.profile().lock.exe = "game.exe";
    CHECK(writeFile(settings, settingsToText(s)));
    HANDLE process = start(argv[1]);
    click(right + 30, 186);
    shot(L"25-lock-on");
    PostMessageW(g_window, WM_CLOSE, 0, 0);
    Sleep(500);
    CHECK(!IsWindowVisible(g_window));
    CloseHandle(start(argv[1]));
    quit(process);
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    CHECK(s.profile().lock.on && s.profile().lock.exe == "game.exe");
    process = start(argv[1]);
    shot(L"26-lock-after-restart");
    quit(process);
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    CHECK(!s.profile().lock.on && s.profile().lock.exe == "game.exe");
    return testResult();
}
