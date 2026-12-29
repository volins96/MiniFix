// SPDX-License-Identifier: GPL-3.0-only
// Runs the real tools against windows of another process and counts what
// arrives there. Moves the mouse and types, so do not touch the computer.
#include <cmath>
#include <functional>
#include <string>

#include "../src/engine.h"
#include "../src/platform/keys.h"
#include "../src/platform/output.h"
#include "../src/platform/windows_list.h"
#include "check.h"

using namespace mf;

struct Shared {
    HWND window;
    LONG down[4], up[4];           // left, right, middle
    LONG keyDown[256], keyUp[256];  // by scan code
    LONG order[64], orderCount;
    LONG moves, activations;
    LPARAM clickedAt;
    LONGLONG clickTime[4096];
    LONG clickTimes;
};

static Shared* g_shared;
constexpr UINT kToFront = WM_APP + 1;

static LRESULT CALLBACK targetProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    Shared& s = *g_shared;
    int scan = static_cast<int>(lp >> 16 & 0xFF);
    switch (m) {
        case WM_LBUTTONDOWN: {
            LARGE_INTEGER t;
            QueryPerformanceCounter(&t);
            if (s.clickTimes < 4096) s.clickTime[s.clickTimes++] = t.QuadPart;
            ++s.down[0];
            s.clickedAt = lp;
            return 0;
        }
        case WM_LBUTTONUP: ++s.up[0]; return 0;
        case WM_RBUTTONDOWN: ++s.down[1]; return 0;
        case WM_RBUTTONUP: ++s.up[1]; return 0;
        case WM_MBUTTONDOWN: ++s.down[2]; return 0;
        case WM_MBUTTONUP: ++s.up[2]; return 0;
        case WM_MOUSEMOVE: ++s.moves; return 0;
        case WM_ACTIVATE: s.activations += LOWORD(wp) != WA_INACTIVE; break;
        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (!(lp >> 30 & 1)) {
                ++s.keyDown[scan];
                if (s.orderCount < 64) s.order[s.orderCount++] = scan;
            }
            return 0;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            ++s.keyUp[scan];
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
    wc.lpszClassName = L"MiniFixTestTarget";
    RegisterClassW(&wc);
    g_shared->window = CreateWindowExW(WS_EX_TOPMOST, wc.lpszClassName, name, WS_POPUP | WS_VISIBLE, x, 100, 300, 300, nullptr, nullptr, wc.hInstance, nullptr);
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
        HWND w = s->window;
        ZeroMemory(s, sizeof *s);
        s->window = w;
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

        std::printf("  a field of 2 x 2 blocks\n");
        b.field = true;
        b.columns = b.rows = 2;
        b.sneak = keyboardKey(0x1D);  // the player can have changed it
        apply();
        play();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return off(Tool::Background); }, 9000) && engine.status(Tool::Background).hint == Hint::FieldDone);
        Sleep(50);
        CHECK(game.s->down[0] == 4 && game.s->up[0] == 4 && game.s->down[1] == 4 && game.s->up[1] == 4);
        for (WORD k : {0x02, 0x11, 0x1F, 0x20, 0x1D}) CHECK(game.s->keyDown[k] == 1 && game.s->keyUp[k] == 1);  // 1, W, S, D, Ctrl
        CHECK(other.s->down[0] == 0 && other.s->keyDown[W] == 0 && GetForegroundWindow() == other.s->window);
        play();
        CHECK(engine.start(Tool::Background));
        CHECK(waitFor([&] { return game.s->keyDown[W] == 1; }, 2000));
        game.front();  // the way is lost
        CHECK(waitFor([&] { return off(Tool::Background); }, 500) && engine.status(Tool::Background).hint == Hint::FieldLeft);
        CHECK(waitFor([&] { return game.s->keyUp[W] == 1 && game.s->keyUp[0x1D] == 1; }, 300));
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
