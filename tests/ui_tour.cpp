// SPDX-License-Identifier: GPL-3.0-only
// Starts the real program with empty settings, uses it with mouse and keyboard
// and saves a picture of every page. Then checks the settings it has written.
//   ui_tour.exe <MiniFix.exe> <output folder>
#include "../src/platform/win.h"

#include <psapi.h>
#include <winsafer.h>

#include <cmath>
#include <string>

#include "../src/core/model.h"
#include "../src/platform/system.h"
#include "../src/platform/windows_list.h"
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

// Does Windows know that MiniFix keeps the computer awake?
static bool keepsAwake() {
    std::string all;
    FILE* f = _wpopen(L"powercfg /requests", L"r");
    char buf[512];
    while (f && fgets(buf, sizeof buf, f)) all += buf;
    if (f) _pclose(f);
    size_t system = all.find("SYSTEM:"), end = all.find("AWAYMODE:");
    size_t at = all.find("MiniFix.exe", system == std::string::npos ? 0 : system);
    return at != std::string::npos && at < end;
}

static LONG g_clicks;
static LRESULT CALLBACK gameProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_LBUTTONDOWN) ++g_clicks;
    return DefWindowProcW(w, m, wp, lp);
}
static void pump(DWORD ms) {
    MSG m;
    for (ULONGLONG end = GetTickCount64() + ms; GetTickCount64() < end; Sleep(5))
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
}

// This program runs as administrator. It starts another one without those rights.
static HANDLE startWithoutRights(std::wstring cmd) {
    SAFER_LEVEL_HANDLE level = nullptr;
    HANDLE token = nullptr;
    CHECK(SaferCreateLevel(SAFER_SCOPEID_USER, SAFER_LEVELID_NORMALUSER, SAFER_LEVEL_OPEN, &level, nullptr));
    CHECK(SaferComputeTokenFromLevel(level, nullptr, &token, 0, nullptr));
    SaferCloseLevel(level);
    BYTE sid[SECURITY_MAX_SID_SIZE];
    DWORD size = sizeof sid;
    CHECK(CreateWellKnownSid(WinMediumLabelSid, nullptr, sid, &size));
    TOKEN_MANDATORY_LABEL label{{sid, SE_GROUP_INTEGRITY}};
    CHECK(SetTokenInformation(token, TokenIntegrityLevel, &label, sizeof label + size));
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessAsUserW(token, nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi));
    CloseHandle(token);
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

// The red dot on the bell.
static bool bellIsRed(int w) {
    bool red = false;
    HDC dc = GetDC(nullptr);
    for (int x = w - 340; x < w - 316; ++x) {
        POINT p{x, 21};
        ClientToScreen(g_window, &p);
        COLORREF c = GetPixel(dc, p.x, p.y);
        red |= GetRValue(c) > 180 && GetGValue(c) < 80 && GetBValue(c) < 80;
    }
    ReleaseDC(nullptr, dc);
    return red;
}

// A "game" that runs as administrator while MiniFix does not.
static void adminGame(const wchar_t* exe, const wchar_t* self) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = gameProc;
    wc.lpszClassName = L"AdminGame";
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    HWND game = CreateWindowExW(WS_EX_TOPMOST, L"AdminGame", L"Admin game", WS_POPUP, 0, 0, 500, 400, nullptr, nullptr, nullptr, nullptr);

    DWORD answer = 9;
    HANDLE probe = startWithoutRights(L"\"" + std::wstring(self) + L"\" --probe " + std::to_wstring(reinterpret_cast<UINT_PTR>(game)));
    pump(1500);
    GetExitCodeProcess(probe, &answer);
    CloseHandle(probe);
    std::printf("seen from a normal program: %lu\n", answer);
    CHECK(answer == 1);
    CHECK(!blocksInput(game));  // with the same rights nothing is blocked

    g_window = nullptr;
    HANDLE process = startWithoutRights(L"\"" + std::wstring(exe) + L"\"");
    for (int i = 0; i < 200 && !(g_window && IsWindowVisible(g_window)); ++i, Sleep(50)) g_window = FindWindowW(L"MiniFixWindow", nullptr);
    CHECK(g_window != nullptr);
    Sleep(800);
    RECT rc;
    GetClientRect(g_window, &rc);
    int w = rc.right * 96 / static_cast<int>(GetDpiForWindow(g_window));
    click(w - 90, 110);  // start
    ShowWindow(game, SW_SHOW);
    SetForegroundWindow(game);
    CHECK(GetForegroundWindow() == game);
    SetCursorPos(200, 200);
    pump(2500);
    std::printf("clicks that reached it: %ld\n", g_clicks);
    taskbar(L"27-admin-taskbar");
    shot(L"28-admin-status");
    ShowWindow(game, SW_HIDE);
    SetForegroundWindow(g_window);
    Sleep(300);
    click(w - 90, 110);  // stop
    shot(L"29-admin-dot");
    CHECK(bellIsRed(w));
    click(w - 336, 30);
    shot(L"30-admin-bell");
    key(VK_ESCAPE);
    CHECK(!bellIsRed(w));

    // Without a running tool only a game that fills the screen counts: its shortcuts do not arrive.
    for (bool full : {false, true}) {
        PostMessageW(g_window, WM_CLOSE, 0, 0);
        pump(500);
        if (full) SetWindowPos(game, nullptr, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(game, SW_SHOW);
        SetForegroundWindow(game);
        pump(2500);
        if (full) taskbar(L"31-admin-balloon");
        ShowWindow(game, SW_HIDE);
        PostMessageW(g_window, RegisterWindowMessageW(L"MiniFix.Show"), 0, 0);
        Sleep(800);
        CHECK(bellIsRed(w) == full);
    }
    quit(process);
    DestroyWindow(game);
}

// The background macro: chooses a game and a place, adds the click and tries it.
static void backgroundPage(const wchar_t* exe, const std::wstring& settings, const Settings& before) {
    WNDCLASSW wc{};
    wc.lpfnWndProc = gameProc;
    wc.lpszClassName = L"TourGame";
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    RegisterClassW(&wc);
    HWND game = CreateWindowExW(0, L"TourGame", L"Minecraft 1.21.11", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 700, 500, nullptr, nullptr, nullptr, nullptr);
    HWND front = CreateWindowExW(0, L"TourGame", L"Main game", WS_OVERLAPPEDWINDOW, 900, 300, 500, 400, nullptr, nullptr, nullptr, nullptr);
    pump(300);

    Settings s = before;
    s.lang = Lang::Turkish;
    s.lightTheme = false;
    CHECK(s.profile().background.field && s.profile().background.work == FieldWork::Both && s.profile().background.seedSlots == 4);  // the first thing a new user sees
    s.profile().background.field = false;
    CHECK(writeFile(settings, settingsToText(s)));
    HANDLE process = start(exe);
    RECT rc;
    GetClientRect(g_window, &rc);
    int w = rc.right * 96 / static_cast<int>(GetDpiForWindow(g_window));
    click(130, 420);
    shot(L"41-background");

    click(w - 100, 295);  // choose a window
    shot(L"41b-choose-game");
    quit(process);

    // Show the place, add the click, try it while another window is in front, and answer.
    s.profile().background.exe = "ui_tour.exe";
    s.profile().background.title = "Tour game";
    SetWindowTextW(game, L"Tour game");
    CHECK(writeFile(settings, settingsToText(s)));
    process = start(exe);
    click(130, 420);
    click(355, 295);  // the shortcut
    key(VK_F11);
    shot(L"53-shortcut");
    auto toEnd = [&] {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_WHEEL;
        in.mi.mouseData = static_cast<DWORD>(-20 * WHEEL_DELTA);
        moveTo(262 + (w - 288) / 2, 80);
        SendInput(1, &in, sizeof in);
        Sleep(300);
    };
    int h = rc.bottom * 96 / static_cast<int>(GetDpiForWindow(g_window)), half = (w - 304) / 2;
    toEnd();
    shot(L"47-before-place");
    click(389, h - 338);  // show the place
    POINT place{200, 100};
    ClientToScreen(game, &place);
    pump(500);  // the game comes to the front first
    SetCursorPos(place.x, place.y);
    pump(1000);
    POINT reached;
    CHECK(GetCursorPos(&reached) && reached.x == place.x && reached.y == place.y);
    CHECK(GetForegroundWindow() == game);
    picture(L"48-place", {0, 0}, {GetSystemMetrics(SM_CXSCREEN), 700});
    pump(4500);
    shot(L"49-place-saved");
    click(300, h - 286);  // hold instead of clicking
    toEnd();
    shot(L"54-hold");
    click(262 + half - 120, h - 161);  // add
    g_clicks = 0;
    click(w - 110, h - 69);  // try
    shot(L"50-trying");
    ShowWindow(front, SW_SHOW);
    SetForegroundWindow(front);
    CHECK(GetForegroundWindow() == front);
    pump(2000);
    CHECK(g_clicks == 0);
    pump(22500);
    std::printf("clicks in the back: %ld\n", g_clicks);
    CHECK(g_clicks == 10 && GetForegroundWindow() == front);
    ShowWindow(front, SW_HIDE);
    SetForegroundWindow(g_window);
    Sleep(300);
    toEnd();
    shot(L"51-ask");
    click(330, h - 66);  // it worked
    Sleep(1200);
    toEnd();
    shot(L"52-answered");
    quit(process);
    std::string text;
    Settings r;
    CHECK(readFile(settings, text) && settingsFromText(text, r));
    const BackgroundConfig& b = r.profile().background;
    CHECK(b.tried == BackgroundConfig::Worked && b.steps.size() == 1);
    CHECK(b.steps.size() == 1 && b.steps[0].seconds == 1 && b.steps[0].after == 1);
    CHECK(b.hotkey == keyboardKey(0x57) && r.profile().keyboard.current().hotkey == before.profile().keyboard.current().hotkey);
    GetClientRect(game, &rc);
    CHECK(b.steps.size() == 1 && std::abs(b.steps[0].x * rc.right - 200) < 2 && std::abs(b.steps[0].y * rc.bottom - 100) < 2);

    // The rest of the page, filled in.
    s.profile().background.exe = "javaw.exe";
    s.profile().background.title = "Minecraft 1.21.11";
    s.profile().background.steps = {{StepType::Click, mouseKey(MouseLeft), Direction::Right, 2.25, 0.5, 0.5, 1.5}, {StepType::Wait, {}, Direction::Right, 1}, {StepType::HoldKey, keyboardKey(0x39), Direction::Right, 0.1, -1, -1, 0.5}};
    for (Lang lang : {Lang::Turkish, Lang::Russian}) {
        s.lang = lang;
        s.profile().background.tried = lang == Lang::Turkish ? BackgroundConfig::Worked : BackgroundConfig::Failed;
        if (lang == Lang::Russian) s.profile().background.exe = "RobloxPlayerBeta.exe";
        CHECK(writeFile(settings, settingsToText(s)));
        process = start(exe);
        click(130, 420);
        shot(lang == Lang::Turkish ? L"42-background-filled" : L"44-background-russian");
        INPUT wheel{};
        wheel.type = INPUT_MOUSE;
        wheel.mi.dwFlags = MOUSEEVENTF_WHEEL;
        wheel.mi.mouseData = static_cast<DWORD>(-20 * WHEEL_DELTA);
        moveTo(262 + (w - 288) / 2, 80);
        SendInput(1, &wheel, sizeof wheel);
        shot(lang == Lang::Turkish ? L"43-background-end" : L"45-background-russian-end");
        if (lang == Lang::Russian) {
            SetWindowPos(g_window, nullptr, 0, 0, 960, 600, SWP_NOMOVE | SWP_NOZORDER);
            shot(L"46-background-small");
        }
        quit(process);
    }

    // Only hold: the first of the three ways.
    s.lang = Lang::Turkish;
    s.profile().background.exe = "javaw.exe";
    s.profile().background.hold = true;
    s.profile().background.holdKey = {};
    CHECK(writeFile(settings, settingsToText(s)));
    process = start(exe);
    click(130, 420);
    toEnd();
    shot(L"61-hold-only");
    quit(process);
    s.profile().background.holdKey = mouseKey(MouseLeft);
    for (Lang lang : {Lang::Russian, Lang::Turkish}) {
        s.lang = lang;
        CHECK(writeFile(settings, settingsToText(s)));
        process = start(exe);
        click(130, 420);
        toEnd();
        shot(lang == Lang::Russian ? L"62-hold-russian" : L"63-hold-turkish");
        quit(process);
    }
    s.profile().background.hold = false;

    // The field.
    s.profile().background.field = true;
    s.profile().background.exe = "javaw.exe";
    for (Lang lang : {Lang::Russian, Lang::Turkish}) {
        s.lang = lang;
        CHECK(writeFile(settings, settingsToText(s)));
        process = start(exe);
        click(130, 420);
        if (lang == Lang::Turkish) shot(L"55-field");
        toEnd();
        shot(lang == Lang::Turkish ? L"56-field-end" : L"57-field-russian");
        if (lang == Lang::Turkish) {
            click(444, h - 202);  // the 12th column, the 4th row
            shot(L"58-field-resized");
            quit(process);
            CHECK(readFile(settings, text) && settingsFromText(text, r));
            CHECK(r.profile().background.columns == 12 && r.profile().background.rows == 4 && r.profile().background.work == FieldWork::Both);
            for (FieldWork work : {FieldWork::Harvest, FieldWork::Collect}) {
                s.profile().background.work = work;
                CHECK(writeFile(settings, settingsToText(s)));
                process = start(exe);
                click(130, 420);
                toEnd();
                shot(work == FieldWork::Harvest ? L"59-field-break" : L"60-field-collect");
                if (work == FieldWork::Harvest) quit(process);
            }
        }
        quit(process);
    }
    CHECK(readFile(settings, text) && settingsFromText(text, r));
    CHECK(r.profile().background.field && r.profile().background.work == FieldWork::Collect);
    DestroyWindow(front);
    DestroyWindow(game);
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && lstrcmpW(argv[1], L"--probe") == 0)
        return blocksInput(reinterpret_cast<HWND>(static_cast<UINT_PTR>(_wcstoui64(argv[2], nullptr, 10)))) ? 1 : 0;
    if (argc < 3) return 2;
    g_out = argv[2];
    CreateDirectoryW(g_out.c_str(), nullptr);
    std::wstring data = g_out + L"\\data";
    CreateDirectoryW(data.c_str(), nullptr);
    std::wstring settings = data + L"\\settings.json";
    std::wstring backup = data + L"\\settings.backup.json";
    DeleteFileW(settings.c_str());
    DeleteFileW(backup.c_str());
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
    moveTo(w - 270, 30);
    shot(L"15b-turkish-panic");
    click(375, 30);
    moveTo(262 + (w - 288) / 2, 300);
    wheel.mi.mouseData = static_cast<DWORD>(-3 * WHEEL_DELTA);
    SendInput(1, &wheel, sizeof wheel);
    shot(L"15c-turkish-sound");
    click(130, 120);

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
    CHECK(keepsAwake());
    CreateProcessW(argv[1], cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &second);
    CHECK(WaitForSingleObject(second.hProcess, 5000) == WAIT_OBJECT_0);
    Sleep(500);
    GetClientRect(g_window, &rc);
    click(rc.right * 96 / static_cast<int>(GetDpiForWindow(g_window)) - 275, 30);  // panic
    CHECK(windowIcon() == ready);
    CHECK(!keepsAwake());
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
    ready = windowIcon();
    click(w - 90, 110);  // start: it waits for the game
    LRESULT waiting = windowIcon();
    CHECK(waiting != ready);
    shot(L"34-lock-waiting");
    taskbar(L"35-taskbar-waiting");
    SetWindowPos(g_window, nullptr, 0, 0, 960, 600, SWP_NOMOVE | SWP_NOZORDER);
    shot(L"36-lock-waiting-small");
    SetWindowPos(g_window, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER);
    Sleep(200);
    RECT now;
    GetClientRect(g_window, &now);
    int nw = now.right * 96 / static_cast<int>(GetDpiForWindow(g_window));
    click(nw - 230, 110);  // turn the lock off
    shot(L"37-unlocked");
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    key(VK_F24);
    SetForegroundWindow(bar);
    SetCursorPos(300, GetSystemMetrics(SM_CYSCREEN) - 20);  // an empty part of the taskbar
    Sleep(500);
    CHECK(windowIcon() != ready && windowIcon() != waiting);  // working: the green dot
    taskbar(L"38-taskbar-working");
    SetForegroundWindow(g_window);
    Sleep(200);
    click(nw - 90, 110);  // stop
    for (int i = 0; i < 20 && windowIcon() != ready; ++i) Sleep(100);  // the icon follows a moment later
    CHECK(windowIcon() == ready);
    int side = 262 + (nw - 288 + 16) / 2;
    click(side + 30, 186);  // lock on again
    // The test computer has "Do not disturb" on, which hides messages. Turn it off in the notification center.
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    for (POINT p : {POINT{sw - 60, sh - 24}, POINT{sw - 41, sh - 379}}) {
        SetCursorPos(p.x, p.y);
        Sleep(100);
        mouse(MOUSEEVENTF_LEFTDOWN);
        mouse(MOUSEEVENTF_LEFTUP);
        Sleep(2000);
    }
    picture(L"38b-do-not-disturb", {sw - 700, 0}, {700, sh});
    key(VK_ESCAPE);
    Sleep(500);
    key(VK_F24);
    SetForegroundWindow(bar);
    Sleep(300);
    key(VK_F6);  // the shortcut in another window: nothing starts, but the user is told
    Sleep(500);
    CHECK(windowIcon() == ready);
    Sleep(1500);
    picture(L"39-refused", {GetSystemMetrics(SM_CXSCREEN) - 700, 0}, {700, GetSystemMetrics(SM_CYSCREEN)});
    key(VK_ESCAPE);
    SetForegroundWindow(g_window);
    shot(L"40-refused");
    PostMessageW(g_window, WM_CLOSE, 0, 0);
    Sleep(500);
    CHECK(!IsWindowVisible(g_window));
    CloseHandle(start(argv[1]));
    quit(process);
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    CHECK(s.profile().lock.on && s.profile().lock.exe == "game.exe");
    for (Profile& p : s.profiles) p.mouse.holdButton = true;  // the same for holding the button
    CHECK(writeFile(settings, settingsToText(s)));
    process = start(argv[1]);
    shot(L"26-lock-after-restart");
    quit(process);
    CHECK(readFile(settings, text) && settingsFromText(text, s));
    CHECK(!s.profile().lock.on && s.profile().lock.exe == "game.exe");
    for (const Profile& p : s.profiles) CHECK(!p.mouse.holdButton);

    // A damaged settings file: everything comes back from the backup.
    s.lang = Lang::Turkish;
    s.profile().name = "Kurtar beni";
    CHECK(writeFile(settings, settingsToText(s)));
    quit(start(argv[1]));  // makes the backup
    for (const std::string& bad : {std::string(3000, '\0'), std::string(), text.substr(0, text.size() / 2)}) {
        CHECK(writeFile(settings, bad));
        process = start(argv[1]);
        CHECK(bellIsRed(w));
        click(w - 336, 30);
        shot(L"32-restored");
        CHECK(readFile(settings, text) && settingsFromText(text, s) && s.profile().name == "Kurtar beni");
        quit(process);
    }
    process = start(argv[1]);
    CHECK(!bellIsRed(w));  // told only once
    quit(process);
    // Both files damaged: default settings, and the user is told.
    CHECK(writeFile(settings, "broken") && writeFile(backup, "broken"));
    process = start(argv[1]);
    key(VK_TAB, 5);
    key(VK_RETURN);  // the warning of the first start
    CHECK(bellIsRed(w));
    click(w - 336, 30);
    shot(L"33-reset");
    quit(process);
    Settings fresh;
    CHECK(readFile(settings, text) && settingsFromText(text, fresh) && fresh.profiles.size() == 4 && fresh.panicKey == keyboardKey(kScanF9));
    CHECK(readFile(settings + L".damaged", text) && text == "broken");

    CHECK(writeFile(settings, settingsToText(s)));
    backgroundPage(argv[1], settings, s);
    CHECK(writeFile(settings, settingsToText(s)));
    adminGame(argv[1], argv[0]);
    return testResult();
}
