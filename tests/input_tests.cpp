// SPDX-License-Identifier: GPL-3.0-only
// Runs the real tools against windows of another process and counts what
// arrives there. Moves the mouse and types, so do not touch the computer.
#include <atomic>
#include <cmath>
#include <functional>
#include <string>
#include <thread>

#include "../src/engine.h"
#include "../src/platform/keys.h"
#include "../src/platform/output.h"
#include "../src/platform/windows_list.h"
#include "check.h"

#include <mmsystem.h>

using namespace mf;

struct Shared {
    HWND window;
    LONG down[4], up[4];           // left, right, middle
    LONG keyDown[256], keyUp[256];  // by scan code
    LONG order[64], orderCount;
    LONG moves, activations;
    LPARAM clickedAt, movedTo;
    LONGLONG clickTime[4096];
    LONG clickTimes;
    // A little Minecraft with a field of 4 x 3 blocks, north and east of 0, 1.
    LONG playing, menu, menuClicks, chat, typed, cut[12], sown[12];
    double x, z, yaw;
    // As Minecraft since 26.3: in front it holds the mouse and reads only the device.
    LONG turned;   // the view, by the raw moves
    LONG pressed;  // the left button is down for the game
    LONG arrow;  // the mouse looks visible all the time, as over a remote connection
    LONG captures, captured, real, missed;
};

static Shared* g_shared;
constexpr UINT kToFront = WM_APP + 1;

static std::atomic<int> g_lefts{0}, g_rights{0};
static std::atomic<bool> g_held[256];
static int g_opens = 0;

static void copyPlace(HWND w) {
    wchar_t text[160];
    int n = swprintf(text, 160, L"/execute in minecraft:overworld run tp @s %.2f 64.94 %.2f %.2f 90.00", g_shared->x, g_shared->z, g_shared->yaw) + 1;
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, n * sizeof(wchar_t));
    memcpy(GlobalLock(mem), text, n * sizeof(wchar_t));
    GlobalUnlock(mem);
    if (!OpenClipboard(w)) return;
    EmptyClipboard();
    SetClipboardData(CF_UNICODETEXT, mem);
    CloseClipboard();
}

// Moves the player 20 times a second.
static void playMinecraft() {
    Shared& s = *g_shared;
    timeBeginPeriod(1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    LARGE_INTEGER f, t;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    double vx = 0, vz = 0;
    bool ripe[12];
    for (LONGLONG next = t.QuadPart;;) {
        for (QueryPerformanceCounter(&t); t.QuadPart < next; QueryPerformanceCounter(&t)) Sleep(1);
        next += f.QuadPart / 20;
        int lefts = g_lefts.exchange(0), rights = g_rights.exchange(0);
        if (!s.playing) {
            vx = vz = 0;
            for (bool& r : ripe) r = true;
            continue;
        }
        int column = static_cast<int>(std::floor(s.x)), row = static_cast<int>(std::floor(1 - s.z));
        int at = column >= 0 && column < 4 && row >= 0 && row < 3 ? row * 4 + column : -1;
        if (s.menu) at = -1;
        if (at >= 0 && lefts && ripe[at]) { ripe[at] = false; ++s.cut[at]; }
        if (at >= 0 && rights && !ripe[at]) { ripe[at] = true; ++s.sown[at]; }
        if (s.menu) {
            s.menuClicks += lefts;
            for (auto& held : g_held) held = false;
        }
        double ahead = g_held[0x11] - g_held[0x1F], side = g_held[0x20] - g_held[0x1E];
        double a = ahead && side ? 0.0707 : 0.098, turn = s.yaw * 3.14159265358979 / 180;
        vx += a * (-ahead * std::sin(turn) - side * std::cos(turn));
        vz += a * (ahead * std::cos(turn) - side * std::sin(turn));
        s.x = s.x + vx;
        s.z = s.z + vz;
        vx = std::fabs(vx * 0.546) < 0.003 ? 0 : vx * 0.546;
        vz = std::fabs(vz * 0.546) < 0.003 ? 0 : vz * 0.546;
    }
}

static void capture(HWND w, bool on) {
    RAWINPUTDEVICE d{1, 2, static_cast<DWORD>(on ? 0 : RIDEV_REMOVE), on ? w : nullptr};
    RegisterRawInputDevices(&d, 1, sizeof d);
    if (on) {
        RECT r{};
        GetWindowRect(w, &r);
        ClipCursor(&r);
    } else if (g_shared->captured) {
        ClipCursor(nullptr);
    }
    g_shared->captured = on;
    SetCursor(on && !g_shared->arrow ? nullptr : LoadCursorW(nullptr, IDC_ARROW));
}

static LRESULT CALLBACK targetProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    Shared& s = *g_shared;
    if (s.captures) {
        if (m == WM_SETFOCUS) SetTimer(w, 1, 60, nullptr);  // a frame or two later
        if (m == WM_TIMER && wp == 1) return KillTimer(w, 1), capture(w, GetForegroundWindow() == w && !s.menu), 0;
        if (m == WM_TIMER && wp == 2) {  // the chat or the inventory
            KillTimer(w, 2);
            if (!s.menu) s.menu = 1, s.chat = g_opens == 0x14, capture(w, false);
            else if (!s.chat) s.menu = 0, capture(w, GetForegroundWindow() == w);
            return 0;
        }
        if (m == WM_KEYDOWN && s.playing && !(lp >> 30 & 1)) {
            const int key = static_cast<int>(lp >> 16 & 0xFF);
            // Not Esc, nor the F24 without a scan code from kToFront.
            if (s.menu && key > 1 && !(key == 0x12 && !s.chat)) ++s.typed;
            else if (key == 0x14 || key == 0x12) g_opens = key, SetTimer(w, 2, 50, nullptr);  // with the next tick
        }
        if (m == WM_KILLFOCUS) capture(w, false);
        if (m == WM_SETCURSOR && s.captured) return SetCursor(s.arrow ? LoadCursorW(nullptr, IDC_ARROW) : nullptr), TRUE;
        if (m == WM_INPUT && s.captured) {
            RAWINPUT raw{};
            UINT size = sizeof raw;
            GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &raw, &size, sizeof(RAWINPUTHEADER));
            const USHORT f = raw.data.mouse.usButtonFlags;
            s.turned += raw.data.mouse.lLastX;
            if (f & RI_MOUSE_LEFT_BUTTON_DOWN) ++g_lefts, ++s.down[0], ++s.real, s.pressed = 1;
            if (f & RI_MOUSE_LEFT_BUTTON_UP) ++s.up[0], s.pressed = 0;
            if (f & RI_MOUSE_RIGHT_BUTTON_DOWN) ++g_rights, ++s.down[1], ++s.real;
            if (f & RI_MOUSE_RIGHT_BUTTON_UP) ++s.up[1];
        }
        if (s.captured && m >= WM_LBUTTONDOWN && m <= WM_MBUTTONDBLCLK) return s.missed += !(GetMessageExtraInfo() == kOwnInputTag), 0;
    }
    int scan = static_cast<int>(lp >> 16 & 0xFF);
    switch (m) {
        case WM_LBUTTONDOWN: {
            ++g_lefts;
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            if (s.clickTimes < 4096) s.clickTime[s.clickTimes++] = t.QuadPart;
            ++s.down[0];
            s.pressed = 1;
            s.clickedAt = lp;
            return 0;
        }
        case WM_LBUTTONUP: ++s.up[0]; s.pressed = 0; return 0;
        case WM_RBUTTONDOWN: ++g_rights; ++s.down[1]; return 0;
        case WM_RBUTTONUP: ++s.up[1]; return 0;
        case WM_MBUTTONDOWN: ++s.down[2]; return 0;
        case WM_MBUTTONUP: ++s.up[2]; return 0;
        case WM_MOUSEMOVE: ++s.moves; s.movedTo = lp; return 0;
        case WM_ACTIVATE: s.activations += LOWORD(wp) != WA_INACTIVE; break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (!(lp >> 30 & 1)) {
                ++s.keyDown[scan];
                g_held[scan] = true;
                if (scan == 1 && s.playing) {  // Esc
                    s.menu = !s.menu;
                    s.chat = 0;
                    if (s.captures) capture(w, !s.menu && GetForegroundWindow() == w);
                }
                if (scan == 0x2E && g_held[0x3D] && s.playing) copyPlace(w);
                if (s.orderCount < 64) s.order[s.orderCount++] = scan;
            }
            return 0;
        case WM_KILLFOCUS:  // as Minecraft does
            s.pressed = 0;
            for (auto& held : g_held) held = false;
            return 0;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            ++s.keyUp[scan];
            g_held[scan] = false;
            if (s.orderCount < 64) s.order[s.orderCount++] = -scan;
            return 0;
        case kToFront: {
            INPUT alt[2]{};  // Windows lets a program take the front after a key press
            alt[0].type = alt[1].type = INPUT_KEYBOARD;
            alt[0].ki.wVk = alt[1].ki.wVk = VK_F24;
            alt[1].ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(2, alt, sizeof(INPUT));
            SetForegroundWindow(w);
            return 0;
        }
        case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static Shared* mapShared(const wchar_t* name) {
    HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Shared), name);
    return static_cast<Shared*>(MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Shared)));
}

static int runTarget(const wchar_t* name, int x) {
    g_shared = mapShared(name);
    WNDCLASSW wc{};
    wc.lpfnWndProc = targetProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    g_shared->captures = !lstrcmpW(name, L"MiniFixTestCapture");
    wc.lpszClassName = g_shared->captures ? L"SDL_app" : L"MiniFixTestTarget";
    RegisterClassW(&wc);
    g_shared->window = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, name, WS_POPUP | WS_VISIBLE, x, 100, 300, 300, nullptr, nullptr, wc.hInstance, nullptr);
    std::thread(playMinecraft).detach();
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) DispatchMessageW(&msg);
    return 0;
}

struct Target {
    Shared* s;
    PROCESS_INFORMATION p{};
    int x;
    Target(const std::wstring& exe, const wchar_t* name, int x_) : s(mapShared(name)), x(x_) {
        std::wstring cmd = L"\"" + exe + L"\" --target " + name + L" " + std::to_wstring(x);
        STARTUPINFOW si{};
        si.cb = sizeof si;
        CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &p);
        for (int i = 0; i < 200 && !s->window; ++i) Sleep(50);
    }
    ~Target() { TerminateProcess(p.hProcess, 0); }
    void front() {
        for (int i = 0; i < 40 && GetForegroundWindow() != s->window; ++i) {
            AllowSetForegroundWindow(p.dwProcessId);
            PostMessageW(s->window, kToFront, 0, 0);
            Sleep(50);
        }
        SetCursorPos(x + 150, 250);
        Sleep(60);
    }
    void clear() {
        const HWND w = s->window;
        const LONG captures = s->captures, captured = s->captured;
        ZeroMemory(s, sizeof *s);
        s->window = w;
        s->captures = captures;
        s->captured = captured;
    }
};

static void userKey(WORD scan, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wScan = scan;
    in.ki.wVk = static_cast<WORD>(MapVirtualKeyW(scan, MAPVK_VSC_TO_VK));
    in.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    SendInput(1, &in, sizeof in);
}
static void userTap(WORD scan) {
    userKey(scan, false);
    Sleep(30);
    userKey(scan, true);
    Sleep(60);
}
static void userClick() {
    for (DWORD f : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = f;
        SendInput(1, &in, sizeof in);
        Sleep(60);
    }
}
static void userSideButton(bool up) {
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = up ? MOUSEEVENTF_XUP : MOUSEEVENTF_XDOWN;
    in.mi.mouseData = XBUTTON1;
    SendInput(1, &in, sizeof in);
    Sleep(60);
}

static bool waitFor(const std::function<bool()>& f, int ms) {
    for (; ms > 0; ms -= 10, Sleep(10))
        if (f()) return true;
    return f();
}

constexpr WORD F6 = 0x40, F7 = 0x41, F8 = 0x42, W = 0x11, E = 0x12;

int wmain(int argc, wchar_t** argv) {
    if (argc == 4 && !lstrcmpW(argv[1], L"--target")) return runTarget(argv[2], _wtoi(argv[3]));

    wchar_t self[MAX_PATH], temp[MAX_PATH];
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    GetTempPathW(MAX_PATH, temp);
    std::wstring otherExe = std::wstring(temp) + L"minifix_other.exe";
    CopyFileW(self, otherExe.c_str(), FALSE);
    std::string gameExe = utf8(std::wstring(self).substr(std::wstring(self).find_last_of(L'\\') + 1));

    {
        Target game(self, L"MiniFixTestGame", 100), other(otherExe, L"MiniFixTestOther", 500);
        CHECK(game.s->window && other.s->window);
        std::atomic<int> panics{0}, refused{0};
        Engine engine([] {}, [&] { ++panics; }, [&](Tool tool) { refused += tool == Tool::Mouse ? 1 : 100; });
        Profile p = emptyProfile("Test");
        Key panicKey;
        std::string device;
        auto apply = [&] { engine.configure(p, panicKey, device); Sleep(60); };
        auto off = [&](Tool t) { return engine.status(t).state == RunState::Off; };
        auto fresh = [&] { engine.stopAll(); Sleep(50); game.front(); game.clear(); other.clear(); };

        std::printf("clicking\n");
        for (int cps : {5, 20, 100}) {
            p.mouse.autoCps = cps;
            apply();
            fresh();
            FILETIME a, b, k0, u0, k1, u1;
            GetProcessTimes(GetCurrentProcess(), &a, &b, &k0, &u0);
            CHECK(engine.start(Tool::Mouse));
            Sleep(3000);
            long long counted = engine.status(Tool::Mouse).count;
            engine.stop(Tool::Mouse);
            GetProcessTimes(GetCurrentProcess(), &a, &b, &k1, &u1);
            auto ticks = [](FILETIME f) { return static_cast<double>(static_cast<ULONGLONG>(f.dwHighDateTime) << 32 | f.dwLowDateTime); };
            Sleep(100);
            LARGE_INTEGER f;
            QueryPerformanceFrequency(&f);
            double worst = 0;
            for (int i = 1; i < game.s->clickTimes; ++i)
                worst = std::max(worst, std::fabs(static_cast<double>(game.s->clickTime[i] - game.s->clickTime[i - 1]) * 1000 / static_cast<double>(f.QuadPart) - 1000.0 / cps));
            std::printf("  %3d CPS: %ld clicks in 3 s, largest timing error %.1f ms, processor %.2f %% of one core\n", cps, game.s->down[0], worst,
                        (ticks(k1) - ticks(k0) + ticks(u1) - ticks(u0)) / 1e4 / 3000 * 100);
            CHECK(std::abs(game.s->down[0] - cps * 3) <= std::max(2, cps * 3 / 20));
            CHECK(game.s->down[0] == game.s->up[0]);
            CHECK(std::abs(static_cast<long>(counted) - game.s->down[0]) <= 1);
        }

        std::printf("other buttons and the click limit\n");
        p.mouse.button = MouseMiddle;
        p.mouse.manual = p.mouse.limited = p.mouse.random = true;
        p.mouse.manualCps = 40;
        p.mouse.limit = 7;
        apply();
        fresh();
        engine.start(Tool::Mouse);
        CHECK(waitFor([&] { return off(Tool::Mouse); }, 3000));
        Sleep(50);
        CHECK(game.s->down[2] == 7 && game.s->up[2] == 7 && game.s->down[0] == 0);

        std::printf("holding the button\n");
        p.mouse = {};
        p.mouse.button = MouseRight;
        p.mouse.holdButton = true;
        p.mouse.hotkey = keyboardKey(F6);
        apply();
        fresh();
        userTap(F6);
        Sleep(400);
        CHECK(game.s->down[1] == 1 && game.s->up[1] == 0);
        userTap(F6);
        CHECK(game.s->up[1] == 1 && off(Tool::Mouse));

        std::printf("shortcuts\n");
        p.mouse = {};
        p.mouse.hotkey = mouseKey(MouseX1);
        p.mouse.whileHeld = true;
        apply();
        fresh();
        userSideButton(false);
        Sleep(300);
        CHECK(!off(Tool::Mouse) && game.s->down[0] >= 2);
        userSideButton(true);
        CHECK(waitFor([&] { return off(Tool::Mouse); }, 500));
        p.mouse.hotkey = keyboardKey(F6);
        p.mouse.whileHeld = false;
        apply();
        fresh();
        userTap(F6);
        CHECK(!off(Tool::Mouse));
        userTap(F6);
        CHECK(off(Tool::Mouse));
        engine.block(Engine::Block::Everything);
        userTap(F6);
        CHECK(off(Tool::Mouse));
        engine.block(Engine::Block::Nothing);
        Sleep(200);
        device = "a device that is not connected";
        apply();
        userTap(F6);
        CHECK(off(Tool::Mouse));
        device.clear();

        std::printf("keyboard macro\n");
        Macro& m = p.keyboard.current();
        m.actions = {{keyboardKey(W), false, 20}, {keyboardKey(E), false, 20}, {keyboardKey(W), true, 20}, {keyboardKey(E), true, 20}};
        m.mode = RunMode::Times;
        m.times = 3;
        m.hotkey = keyboardKey(F7);
        apply();
        fresh();
        userTap(F7);
        CHECK(waitFor([&] { return off(Tool::Keyboard); }, 3000));
        Sleep(50);
        if (game.s->keyDown[W] != 3 || game.s->keyDown[E] != 3)
            for (int i = 0; i < game.s->orderCount; ++i) std::printf(" %ld", game.s->order[i]);
        CHECK(game.s->keyDown[W] == 3 && game.s->keyUp[W] == 3 && game.s->keyDown[E] == 3 && game.s->keyUp[E] == 3);
        // A macro that types the shortcut of another tool must not start it.
        m.mode = RunMode::Once;
        m.actions = {{keyboardKey(F6), false, 20}, {keyboardKey(F6), true, 20}, {keyboardKey(W), false, 0}};
        apply();
        fresh();
        engine.start(Tool::Keyboard, m.id);
        CHECK(waitFor([&] { return off(Tool::Keyboard); }, 1000));
        Sleep(50);
        CHECK(off(Tool::Mouse) && game.s->keyDown[F6] == 1);
        CHECK(game.s->keyDown[W] == 1 && game.s->keyUp[W] == 1);  // released although the macro does not

        std::printf("anti-afk\n");
        CHECK(!engine.start(Tool::AntiAfk));  // no steps yet
        p.afk.steps = {{StepType::HoldKey, keyboardKey(W), Direction::Right, 0.2}, {StepType::Click, mouseKey(MouseLeft), Direction::Right, 0.1},
                       {StepType::Move, {}, Direction::Right, 0.2}, {StepType::Wait, {}, Direction::Right, 0.1}};
        p.afk.gap = 0.1;
        p.afk.count = 2;
        apply();
        fresh();
        POINT from, to;
        GetCursorPos(&from);
        engine.start(Tool::AntiAfk);
        CHECK(waitFor([&] { return off(Tool::AntiAfk); }, 5000));
        GetCursorPos(&to);
        CHECK(game.s->keyDown[W] == 2 && game.s->keyUp[W] == 2 && game.s->down[0] == 2 && game.s->up[0] == 2 && to.x > from.x);

        std::printf("window lock\n");
        p.lock.on = true;
        p.lock.exe.clear();
        apply();
        CHECK(!engine.start(Tool::Mouse));  // no window chosen
        p.lock.exe = gameExe;
        for (char& c : p.lock.exe) c = static_cast<char>(toupper(c));  // the case of the name does not matter
        apply();
        fresh();
        userTap(F6);
        CHECK(waitFor([&] { return engine.status(Tool::Mouse).state == RunState::Running; }, 500));
        Sleep(200);
        other.front();
        CHECK(waitFor([&] { return off(Tool::Mouse); }, 500));
        CHECK(other.s->down[0] == 0 && game.s->down[0] == game.s->up[0] && game.s->down[0] > 0);
        CHECK(refused == 0);
        userTap(F6);  // pressed in the other program
        CHECK(off(Tool::Mouse) && refused == 1);
        fresh();
        Sleep(300);
        CHECK(off(Tool::Mouse) && game.s->down[0] == 0);  // stays off after returning

        p.lock.resume = true;
        p.mouse.holdButton = true;
        apply();
        fresh();
        userTap(F6);
        CHECK(waitFor([&] { return game.s->down[0] == 1; }, 500));
        other.front();
        CHECK(waitFor([&] { return engine.status(Tool::Mouse).state == RunState::Waiting; }, 500));
        CHECK(game.s->up[0] + other.s->up[0] == 1 && other.s->down[0] == 0);
        game.front();
        CHECK(waitFor([&] { return game.s->down[0] == 2; }, 1000));

        std::printf("panic\n");
        p.lock = {};
        panicKey = keyboardKey(F8);
        p.afk.steps = {{StepType::HoldKey, keyboardKey(E), Direction::Right, 30}};
        apply();
        fresh();
        engine.start(Tool::Mouse);
        engine.start(Tool::AntiAfk);
        CHECK(waitFor([&] { return game.s->keyDown[E] == 1 && game.s->down[0] == 1; }, 1000));
        CHECK(engine.activeCount() == 2);
        device = "a device that is not connected";  // panic ignores the device choice
        apply();
        userTap(F8);
        CHECK(panics == 1 && engine.activeCount() == 0);
        CHECK(waitFor([&] { return game.s->keyUp[E] >= 1 && game.s->up[0] >= 1; }, 300));
        CHECK(!isKeyDown(keyboardKey(E)) && !isKeyDown(mouseKey(MouseLeft)));

        std::printf("background macro\n");
        engine.stopAll();
        p = emptyProfile("Test");
        panicKey = keyboardKey(F8);
        device.clear();
        BackgroundConfig& b = p.background;
        b.hotkey = keyboardKey(F6);
        b.waitInFront = true;
        b.field = false;
        b.steps = {{StepType::Click, mouseKey(MouseLeft), Direction::Right, 0.1, 0.5, 0.25}, {StepType::HoldKey, keyboardKey(W), Direction::Right, 0.1}};
        b.gap = 0.1;
        b.loop = LoopMode::Count;
        b.count = 3;
        apply();
        CHECK(!engine.start(Tool::Background));  // no game chosen
        b.exe = gameExe;
        p.lock.on = true;  // for the other tools; it has no window, but this tool does not need it
        apply();
        // `game` is in the back now, `other` is what the user plays.
        auto play = [&] { engine.stopAll(); Sleep(50); other.front(); Sleep(100); game.clear(); other.clear(); };
        play();
        refused = 0;
        GetCursorPos(&from);
        userTap(F6);
        CHECK(waitFor([&] { return engine.status(Tool::Background).state == RunState::Running; }, 500));
        CHECK(waitFor([&] { return off(Tool::Background); }, 5000));
        Sleep(100);
        GetCursorPos(&to);
        std::printf("  back: %ld clicks at %d,%d, %ld keys\n", game.s->down[0], LOWORD(game.s->clickedAt), HIWORD(game.s->clickedAt), game.s->keyDown[W]);
        CHECK(game.s->down[0] == 3 && game.s->up[0] == 3 && game.s->keyDown[W] == 3 && game.s->keyUp[W] == 3);
        CHECK(game.s->clickedAt == MAKELPARAM(150, 75) && game.s->activations == 0 && refused == 0);
        CHECK(other.s->down[0] == 0 && other.s->keyDown[W] == 0 && GetForegroundWindow() == other.s->window);
        CHECK(from.x == to.x && from.y == to.y);

        std::printf("  the user goes to that game and back, minimizes it, plays with another tool\n");
        b.steps = {{StepType::HoldKey, keyboardKey(W), Direction::Right, 30}};
        b.loop = LoopMode::Unlimited;
        p.lock = {};
        p.mouse.hotkey = keyboardKey(F7);
        apply();
        play();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return game.s->keyDown[W] == 1; }, 1000));
        userTap(F7);
        CHECK(waitFor([&] { return other.s->down[0] >= 3; }, 2000) && game.s->down[0] == 0 && engine.activeCount() == 2 && engine.activeInFront() == 1);
        userTap(F7);
        game.front();
        CHECK(waitFor([&] { return engine.status(Tool::Background).hint == Hint::GameFront && game.s->keyUp[W] == 1; }, 500));
        Sleep(300);
        CHECK(game.s->keyDown[W] == 1 && engine.status(Tool::Background).state == RunState::Waiting);
        other.front();
        CHECK(waitFor([&] { return game.s->keyDown[W] == 2; }, 1000));
        ShowWindowAsync(game.s->window, SW_SHOWMINNOACTIVE);
        CHECK(waitFor([&] { return engine.status(Tool::Background).hint == Hint::GameMinimized && game.s->keyUp[W] == 2; }, 1000));
        ShowWindowAsync(game.s->window, SW_SHOWNOACTIVATE);
        CHECK(waitFor([&] { return game.s->keyDown[W] == 3; }, 1000));
        panics = 0;
        userTap(F8);
        CHECK(panics == 1 && off(Tool::Background) && waitFor([&] { return game.s->keyUp[W] == 3; }, 300));

        std::printf("  holds, lets go and waits, again and again\n");
        b.steps = {{StepType::Click, mouseKey(MouseLeft), Direction::Right, 1, 0.5, 0.25, 1.5}};
        b.gap = 0;
        apply();
        play();
        userTap(F6);
        for (int i = 1; i <= 2; ++i) {
            CHECK(waitFor([&] { return game.s->down[0] == i; }, 1700));
            Sleep(700);
            CHECK(game.s->up[0] == i - 1);
            CHECK(waitFor([&] { return game.s->up[0] == i; }, 600));
            Sleep(1100);
            CHECK(game.s->down[0] == i);  // still waiting
        }
        CHECK(waitFor([&] { return game.s->down[0] == 3; }, 700));
        CHECK(game.s->clickedAt == MAKELPARAM(150, 75) && other.s->down[0] == 0);
        game.front();
        CHECK(waitFor([&] { return game.s->up[0] == 3; }, 500));
        other.front();
        CHECK(waitFor([&] { return game.s->down[0] == 4; }, 1500));
        userTap(F6);
        CHECK(waitFor([&] { return off(Tool::Background) && game.s->up[0] == 4; }, 500));

        std::printf("  goes on while the user is in that game\n");
        b.waitInFront = false;
        b.steps = {{StepType::Click, mouseKey(MouseLeft), Direction::Right, 0.1, 0.5, 0.25, 0.2}};
        apply();
        play();
        userTap(F6);
        CHECK(waitFor([&] { return game.s->down[0] >= 2; }, 2000));
        game.front();
        LONG before = game.s->down[0], moves = game.s->moves;
        CHECK(waitFor([&] { return game.s->down[0] >= before + 4; }, 2500) && engine.status(Tool::Background).state == RunState::Running);
        CHECK(game.s->moves <= moves + 1);  // the view of the user stays as it is
        userTap(F6);
        CHECK(waitFor([&] { return off(Tool::Background) && game.s->up[0] == game.s->down[0]; }, 500));

        std::printf("  a held key is pressed again when the game has let go of it\n");
        b.steps = {{StepType::HoldKey, keyboardKey(W), Direction::Right, 30}};
        apply();
        play();
        game.front();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return game.s->keyDown[W] == 1; }, 1000));
        Sleep(200);
        other.front();
        CHECK(waitFor([&] { return game.s->keyDown[W] == 2; }, 1000) && game.s->keyUp[W] == 1);
        Sleep(500);
        CHECK(game.s->keyDown[W] == 2 && other.s->keyDown[W] == 0);
        engine.stop(Tool::Background);

        std::printf("  moves the mouse in the back\n");
        b.steps = {{StepType::Move, {}, Direction::Right, 0.5}, {StepType::Move, {}, Direction::Up, 0.2}};
        b.loop = LoopMode::Count;
        b.count = 1;
        apply();
        play();
        GetCursorPos(&from);
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return off(Tool::Background); }, 3000));
        Sleep(50);
        GetCursorPos(&to);
        std::printf("    %ld moves to %d,%d\n", game.s->moves, LOWORD(game.s->movedTo), HIWORD(game.s->movedTo));
        CHECK(game.s->moves == 70 && std::abs(LOWORD(game.s->movedTo) - 299) <= 1 && std::abs(HIWORD(game.s->movedTo) - 90) <= 1);
        CHECK(other.s->moves == 0 && from.x == to.x && from.y == to.y);
        b.loop = LoopMode::Unlimited;

        std::printf("  only holds a button down\n");
        b.hold = true;
        b.steps.clear();
        b.holdKey = {};
        apply();
        CHECK(!engine.start(Tool::Background));  // no key chosen
        b.holdKey = mouseKey(MouseLeft);
        apply();
        play();
        userTap(F6);
        CHECK(waitFor([&] { return game.s->down[0] == 1; }, 1000));
        Sleep(2500);
        CHECK(game.s->down[0] == 1 && game.s->up[0] == 0 && game.s->clickedAt == MAKELPARAM(150, 150));  // without a break
        CHECK(other.s->down[0] == 0 && GetForegroundWindow() == other.s->window && engine.status(Tool::Background).state == RunState::Running);
        game.front();
        CHECK(waitFor([&] { return game.s->down[0] == 2; }, 1000) && game.s->up[0] == 1);
        Sleep(500);
        CHECK(game.s->down[0] == 2 && game.s->up[0] == 1);
        userClick();  // the user lets go of the same button
        CHECK(waitFor([&] { return game.s->down[0] == 4 && game.s->up[0] == 3; }, 1000));
        other.front();
        CHECK(waitFor([&] { return game.s->down[0] == 5 && game.s->up[0] == 4; }, 1000));
        Sleep(500);
        CHECK(game.s->down[0] == 5 && game.s->up[0] == 4 && other.s->down[0] == 0);
        userTap(F6);
        CHECK(waitFor([&] { return off(Tool::Background) && game.s->up[0] == 5; }, 500));
        {
            std::wstring java = std::wstring(temp) + L"javaw.exe";
            CopyFileW(self, java.c_str(), FALSE);
            {
                Target mc(java, L"MiniFixTestCapture", 900);
                Shared& s = *mc.s;
                b.exe = "javaw.exe";
                apply();
                play();
                mc.clear();
                s.playing = 1;
                auto held = [&](const char* when) {
                    bool ok = waitFor([&] { return s.pressed == 1; }, 1500);
                    Sleep(700);
                    const LONG down = s.down[0], up = s.up[0];
                    Sleep(700);
                    ok = ok && s.pressed && s.down[0] == down && s.up[0] == up;  // not let go of in between
                    std::printf("    %s: held %ld, %ld down, %ld up, %ld real, %ld in the menu\n", when, s.pressed, s.down[0], s.up[0], s.real, s.menuClicks);
                    return ok;
                };
                CHECK(engine.start(Tool::Background));
                CHECK(held("in the back"));
                for (int i = 0; i < 2; ++i) {
                    mc.front();
                    CHECK(held("in front") && s.real > 0);
                    other.front();
                    CHECK(held("in the back"));
                }
                mc.front();
                CHECK(held("in front"));
                userTap(0x12);  // the inventory
                CHECK(waitFor([&] { return engine.status(Tool::Background).hint == Hint::GameMenu; }, 1000));
                Sleep(500);
                CHECK(s.menu == 1 && s.menuClicks == 0 && !s.pressed && !isKeyDown(mouseKey(MouseLeft)));
                userTap(0x12);
                CHECK(waitFor([&] { return s.menu == 0; }, 1000) && held("the inventory was open") && s.menuClicks == 0);
                other.front();
                CHECK(held("in the back"));
                engine.stop(Tool::Background);
                CHECK(waitFor([&] { return !s.pressed; }, 500) && !isKeyDown(mouseKey(MouseLeft)));
                // The view turns in front only, and the step takes as long in the back.
                b.hold = false;
                b.steps = {{StepType::Move, {}, Direction::Right, 0.5}};
                b.loop = LoopMode::Count;
                b.count = 1;
                apply();
                for (bool front : {false, true}) {
                    if (front) mc.front();
                    Sleep(300);
                    const LONG turned = s.turned, moves = s.moves;
                    const DWORD began = GetTickCount();
                    CHECK(engine.start(Tool::Background));
                    CHECK(waitFor([&] { return off(Tool::Background); }, 3000));
                    const DWORD took = GetTickCount() - began;
                    Sleep(50);
                    std::printf("    turned by %ld in %lu ms, %s\n", s.turned - turned, took, front ? "in front" : "in the back");
                    CHECK(s.turned - turned == (front ? 150 : 0) && took >= 450 && (front || s.moves == moves));
                }
                b.steps.clear();
                b.loop = LoopMode::Unlimited;
            }
            Sleep(200);
            DeleteFileW(java.c_str());
        }
        b.exe = gameExe;
        b.hold = false;
        apply();

        std::printf("  a field of 4 x 3 blocks\n");
        auto copy = [&](const wchar_t* text) {
            size_t n = (wcslen(text) + 1) * sizeof(wchar_t);
            HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, n);
            memcpy(GlobalLock(mem), text, n);
            GlobalUnlock(mem);
            CHECK(OpenClipboard(other.s->window));
            EmptyClipboard();
            SetClipboardData(CF_UNICODETEXT, mem);
            CloseClipboard();
        };
        auto copied = [&](const wchar_t* text) {
            if (!OpenClipboard(nullptr)) return false;
            HANDLE h = GetClipboardData(CF_UNICODETEXT);
            bool same = h && !wcscmp(static_cast<const wchar_t*>(GlobalLock(h)), text);
            if (h) GlobalUnlock(h);
            CloseClipboard();
            return same;
        };
        b.field = true;
        b.columns = 4;
        b.rows = 3;
        apply();
        copy(L"what the user copied");
        // Three tries: this computer is shared, and a late key can cost a block.
        bool good = false;
        for (int tries = 0; tries < 3 && !good; ++tries) {
            play();
            game.s->x = 0.3;
            game.s->z = 0.7;
            game.s->yaw = 180;
            game.s->playing = 1;
            CHECK(engine.start(Tool::Background));
            if (!waitFor([&] { return off(Tool::Background); }, 30000)) break;
            Sleep(150);
            LONG cut = 0, sown = 0;
            for (int k = 0; k < 12; ++k) { cut += game.s->cut[k] > 0; sown += game.s->sown[k] > 0; }
            std::printf("  hint %d, %ld cut, %ld sown, player at %.2f %.2f\n", static_cast<int>(engine.status(Tool::Background).hint), cut, sown, game.s->x, game.s->z);
            good = engine.status(Tool::Background).hint == Hint::FieldDone && cut == 12 && sown == 12;
        }
        CHECK(good && engine.fieldLeftAt() == 0);
        CHECK(copied(L"what the user copied"));
        CHECK(other.s->down[0] == 0 && other.s->keyDown[W] == 0 && GetForegroundWindow() == other.s->window);

        std::printf("  the field is stopped and goes on, also with the game in front\n");
        play();
        game.s->x = game.s->z = 0.5;
        game.s->yaw = 180;
        game.s->playing = 1;
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return engine.status(Tool::Background).count >= 5; }, 15000));
        engine.stop(Tool::Background);
        int left = engine.fieldLeftAt();
        CHECK(left >= 5 && left < 12);
        Sleep(400);
        ZeroMemory(game.s->cut, sizeof game.s->cut);
        game.front();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return off(Tool::Background); }, 30000) && engine.status(Tool::Background).hint == Hint::FieldDone);
        CHECK(game.s->cut[0] == 0);

        std::printf("  the user leaves the game while the player walks\n");
        b.columns = 1;  // one long way
        b.rows = 12;
        apply();
        good = false;
        for (int tries = 0; tries < 3 && !good; ++tries) {
            play();
            game.s->x = game.s->z = 0.5;
            game.s->yaw = 180;
            game.s->playing = 1;
            game.front();
            CHECK(engine.start(Tool::Background));
            CHECK(waitFor([&] { return engine.status(Tool::Background).count >= 5; }, 15000));
            other.front();
            const LONG before = game.s->down[0];
            if (!waitFor([&] { return off(Tool::Background); }, 30000)) break;
            std::printf("  hint %d, %ld more clicks, player at %.2f %.2f\n", static_cast<int>(engine.status(Tool::Background).hint), game.s->down[0] - before, game.s->x, game.s->z);
            good = engine.status(Tool::Background).hint == Hint::FieldDone && game.s->down[0] - before <= 11 && std::fabs(game.s->z + 10.5) < 0.5;
        }
        CHECK(good && other.s->down[0] == 0 && other.s->keyDown[W] == 0);

        std::printf("  the user opens the menu of the game and leaves it\n");
        play();
        game.s->x = game.s->z = 0.5;
        game.s->yaw = 180;
        game.s->playing = 1;
        game.front();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return engine.status(Tool::Background).count >= 5; }, 15000));
        userTap(1);  // Esc
        CHECK(waitFor([&] { return game.s->menu == 1; }, 500));
        Sleep(1000);
        other.front();
        CHECK(waitFor([&] { return off(Tool::Background); }, 40000) && engine.status(Tool::Background).hint == Hint::FieldDone);
        std::printf("  menu %ld, %ld clicks in it, player at %.2f %.2f\n", game.s->menu, game.s->menuClicks, game.s->x, game.s->z);
        CHECK(game.s->menu == 0 && game.s->menuClicks <= 2 && std::fabs(game.s->z + 10.5) < 0.5);
        b.columns = 4;
        b.rows = 3;
        apply();

        std::printf("  a player who looks the wrong way, and a game without an answer\n");
        play();
        game.s->x = game.s->z = 0.5;
        game.s->yaw = 150;
        game.s->playing = 1;
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return off(Tool::Background); }, 3000) && engine.status(Tool::Background).hint == Hint::FieldLook);
        game.s->playing = 0;
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return off(Tool::Background); }, 4000) && engine.status(Tool::Background).hint == Hint::FieldNoPlace);
        CHECK(copied(L"what the user copied"));
        b.field = false;

        std::printf("  trial\n");
        b.steps = {{StepType::Wait, {}, Direction::Right, 5}, {StepType::Click, mouseKey(MouseRight), Direction::Right, 0.1, 0.5, 0.5}};
        apply();
        play();
        CHECK(engine.start(Tool::Background, kTryRun));
        Sleep(2000);
        CHECK(game.s->down[1] == 0 && engine.status(Tool::Background).count == 0);
        CHECK(waitFor([&] { return off(Tool::Background); }, 12000));
        Sleep(50);
        CHECK(game.s->down[1] == kTryCount && game.s->up[1] == kTryCount && engine.status(Tool::Background).hint == Hint::TryDone);

        std::printf("  two windows of one program, and a game that closes\n");
        {
            Target second(self, L"MiniFixTestSecond", 900);
            CHECK(!engine.start(Tool::Background));  // which one?
            b.title = "MiniFixTestSecond";
            apply();
            CHECK(findGame(b.exe, b.title, nullptr).window == second.s->window);
            b.title.clear();
            b.window = reinterpret_cast<UINT_PTR>(second.s->window);
            b.gap = 0;
            b.steps.erase(b.steps.begin());
            apply();
            play();
            CHECK(engine.start(Tool::Background));
            CHECK(waitFor([&] { return second.s->down[1] >= 2; }, 2000) && game.s->down[1] == 0);
            TerminateProcess(second.p.hProcess, 0);
            CHECK(waitFor([&] { return off(Tool::Background); }, 1000) && engine.status(Tool::Background).hint == Hint::GameClosed);
        }

        std::printf("  a game that reads the mouse itself while it is in front\n");
        {
            Target fresh26(self, L"MiniFixTestCapture", 900);
            Shared& s = *fresh26.s;
            b.window = 0;
            b.title = "MiniFixTestCapture";
            b.waitInFront = false;
            b.field = true;
            b.columns = 4;
            b.rows = 3;
            apply();
            // In front all the time, then to and fro, then with the menu, the chat or the
            // inventory open for a while. At last the user leaves the game with that open. Then again to and fro and
            // with the chat, while the mouse looks visible. And Alt+Tab that leads right back.
            for (int kind = 0; kind < 10; ++kind) {
                good = false;
                for (int tries = 0; tries < 3 && !good; ++tries) {
                    play();
                    other.front();
                    fresh26.clear();
                    s.arrow = kind == 7 || kind == 8;
                    fresh26.front();
                    CHECK(waitFor([&] { return s.captured == 1; }, 1000));
                    s.x = 0.3;
                    s.z = 0.7;
                    s.yaw = 180;
                    s.playing = 1;
                    CHECK(engine.start(Tool::Background));
                    int switches = 0;
                    if (kind >= 2 && kind != 7 && kind != 9) {
                        const WORD opens = kind == 2 ? 1 : kind % 2 || kind == 8 ? 0x14 : 0x12;
                        CHECK(waitFor([&] { return engine.status(Tool::Background).count >= 5; }, 15000));
                        userTap(opens);
                        CHECK(waitFor([&] { return s.menu == 1; }, 500));
                        CHECK(waitFor([&] { return engine.status(Tool::Background).hint == Hint::GameMenu; }, 500));
                        Sleep(1500);
                        if (kind < 5 || kind == 8) userTap(kind == 4 ? opens : 1);
                        else other.front();
                    }
                    for (const DWORD until = GetTickCount() + 40000; !off(Tool::Background) && GetTickCount() < until;) {
                        if ((kind != 1 && kind != 7 && kind != 9) || waitFor([&] { return off(Tool::Background); }, 900)) { Sleep(20); continue; }
                        if (kind == 9) ++switches, other.front(), fresh26.front();
                        else if (++switches % 2) other.front();
                        else fresh26.front();
                    }
                    CHECK(off(Tool::Background));
                    Sleep(150);
                    LONG cut = 0, sown = 0;
                    for (int k = 0; k < 12; ++k) cut += s.cut[k] > 0, sown += s.sown[k] > 0;
                    std::printf("    hint %d, %ld cut, %ld sown, %ld real clicks, %ld missed, %ld in the menu, %ld typed, %d switches\n", static_cast<int>(engine.status(Tool::Background).hint), cut, sown, s.real, s.missed, s.menuClicks, s.typed, switches);
                    good = engine.status(Tool::Background).hint == Hint::FieldDone && cut == 12 && sown == 12 && s.real > 0 && !s.menuClicks && !s.typed && !s.menu && (kind || !s.missed);
                    CHECK(other.s->down[0] == 0 && other.s->down[1] == 0);
                    CHECK(!isKeyDown(mouseKey(MouseLeft)) && !isKeyDown(mouseKey(MouseRight)));
                }
                CHECK(good);
            }
            std::printf("    teleported and back\n");
            play();
            fresh26.clear();
            fresh26.front();
            CHECK(waitFor([&] { return s.captured == 1; }, 1000));
            s.x = 0.3;
            s.z = 0.7;
            s.yaw = 180;
            s.playing = 1;
            CHECK(engine.start(Tool::Background));
            CHECK(waitFor([&] { return engine.status(Tool::Background).count >= 5; }, 15000));
            do s.x = s.x + 60; while (Sleep(60), s.x < 30);  // the player walks at the same time
            CHECK(waitFor([&] { return engine.status(Tool::Background).hint == Hint::FieldOutside; }, 6000));
            const LONG clicks = s.down[0] + s.down[1];
            Sleep(2000);
            CHECK(s.down[0] + s.down[1] == clicks && !off(Tool::Background));
            s.x = s.x - 60;
            CHECK(waitFor([&] { return off(Tool::Background); }, 30000) && engine.status(Tool::Background).hint == Hint::FieldDone);
            // Another field was worked on before, but this start does not get as far as a field.
            s.playing = 0;
            CHECK(engine.start(Tool::Background));
            CHECK(waitFor([&] { return off(Tool::Background); }, 4000) && engine.status(Tool::Background).hint == Hint::FieldNoPlace);
            b.title.clear();
            b.field = false;
        }
        refused = 0;
        b.exe = "not-open.exe";
        apply();
        userTap(F6);
        CHECK(off(Tool::Background) && refused == 100);
    }
    Sleep(100);
    DeleteFileW(otherExe.c_str());
    return testResult();
}
