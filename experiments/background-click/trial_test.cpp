// SPDX-License-Identifier: GPL-3.0-only
// Starts the trial program, presses its buttons and checks what a game in the
// back and a game in front really receive.
//   trial_test <MiniFix-ArkaPlanDenemesi.exe> [picture.bmp]
#include <windows.h>

#include <cstdio>
#include <string>
#include <vector>

#include "resource.h"

struct Seen { int downs, ups, keyDowns, keyUps, moves, activations, deactivations; POINT last; };
static Seen back, front;
static HWND backWindow, frontWindow, trial;
static bool jump = false;
static int failures = 0;

static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_SYSCOMMAND && (wp & 0xFFF0) == SC_KEYMENU) return 0;  // menu mode would swallow clicks
    if (w == backWindow || w == frontWindow) {
        Seen& s = w == backWindow ? back : front;
        switch (m) {
        case WM_LBUTTONDOWN:
            ++s.downs;
            s.last = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            if (jump && w == backWindow) SetForegroundWindow(w);
            break;
        case WM_LBUTTONUP: ++s.ups; break;
        case WM_KEYDOWN: ++s.keyDowns; break;
        case WM_KEYUP: ++s.keyUps; break;
        case WM_MOUSEMOVE: ++s.moves; break;
        case WM_ACTIVATE: ++(LOWORD(wp) ? s.activations : s.deactivations); break;
        }
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    std::fflush(stdout);
    if (!ok) ++failures;
}

template <class F> static bool waitFor(F done, DWORD ms) {
    for (DWORD end = GetTickCount() + ms; static_cast<int>(end - GetTickCount()) > 0;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        if (done()) return true;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    }
    return false;
}
static void rest(DWORD ms) { waitFor([] { return false; }, ms); }

static std::wstring textOf(int id) {
    wchar_t buf[600] = L"";
    SendDlgItemMessageW(trial, id, WM_GETTEXT, ARRAYSIZE(buf), reinterpret_cast<LPARAM>(buf));
    return buf;
}
// BM_CLICK is not reliable while the dialog is behind another window.
static void click(int id) { PostMessageW(trial, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(trial, id))); }
static bool visible(int id) { return IsWindowVisible(GetDlgItem(trial, id)); }

static void toFront(HWND w) {
    // Windows only lets the program with the latest input change the front window.
    INPUT key[2]{};
    key[0].type = key[1].type = INPUT_KEYBOARD;
    key[0].ki.wVk = key[1].ki.wVk = 0xE8;  // means nothing to any program
    key[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, key, sizeof(INPUT));
    SetForegroundWindow(w);
    waitFor([&] { return GetForegroundWindow() == w; }, 2000);
}

static bool startWith(int actionIndex) {
    SendDlgItemMessageW(trial, IDC_ACTION, CB_SETCURSEL, actionIndex, 0);
    click(IDC_START);
    bool waiting = waitFor([] { return textOf(IDC_START) == L"Durdur"; }, 3000);
    toFront(frontWindow);
    rest(300);
    back = front = {};
    return waiting;
}
static bool finished(DWORD ms) { return waitFor([] { return visible(IDC_YES); }, ms); }

static void savePicture(const wchar_t* path) {
    RECT r;
    GetWindowRect(trial, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(dc, bmp);
    BitBlt(dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY);
    SelectObject(dc, old);
    BITMAPINFOHEADER info{sizeof info, w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
    std::vector<char> bits(static_cast<size_t>(w) * h * 4);
    GetDIBits(dc, bmp, 0, h, bits.data(), reinterpret_cast<BITMAPINFO*>(&info), DIB_RGB_COLORS);
    BITMAPFILEHEADER file{0x4D42, static_cast<DWORD>(sizeof file + sizeof info + bits.size()), 0, 0, sizeof file + sizeof info};
    if (FILE* f = _wfopen(path, L"wb")) {
        fwrite(&file, sizeof file, 1, f);
        fwrite(&info, sizeof info, 1, f);
        fwrite(bits.data(), 1, bits.size(), f);
        fclose(f);
    }
    DeleteDC(dc);
    DeleteObject(bmp);
    ReleaseDC(nullptr, screen);
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW c{};
    c.lpfnWndProc = proc;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"TrialTestGame";
    c.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassW(&c);
    backWindow = CreateWindowW(c.lpszClassName, L"Arkadaki oyun", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 420, 320, nullptr, nullptr, c.hInstance, nullptr);
    frontWindow = CreateWindowW(c.lpszClassName, L"Öndeki oyun", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 340, 420, 320, nullptr, nullptr, c.hInstance, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    std::wstring command = L"\"" + std::wstring(argv[1]) + L"\"";
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 2;
    waitFor([] { return (trial = FindWindowW(nullptr, L"MiniFix arka plan denemesi")) && IsWindowVisible(trial); }, 15000);
    check(trial != nullptr, "the program opens");
    if (!trial) return 1;
    // Never leaves the program behind when something hangs.
    CreateThread(nullptr, 0, [](void* process) -> DWORD {
        Sleep(100000);
        std::printf("FAIL  took too long\n");
        std::fflush(stdout);
        TerminateProcess(process, 1);
        ExitProcess(1);
    }, pi.hProcess, 0, nullptr);
    // Beside the two games, so that it does not cover them.
    SetWindowPos(trial, nullptr, 430, 0, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    rest(500);

    click(IDC_START);
    check(waitFor([] { return textOf(IDC_STATUS).find(L"Önce listeden") == 0; }, 2000), "asks for a game when none is chosen");
    LRESULT index = SendDlgItemMessageW(trial, IDC_WINDOWS, CB_SELECTSTRING, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(L"Arkadaki oyun"));
    check(index != CB_ERR, "lists the game");
    if (index == CB_ERR) { TerminateProcess(pi.hProcess, 1); return 1; }

    click(IDC_START);
    check(waitFor([] { return textOf(IDC_STATUS).find(L"Önce Yeri göster") == 0; }, 2000), "asks for the spot when none is chosen");

    // Spot
    POINT spot{100, 60}, onScreen = spot;
    ClientToScreen(backWindow, &onScreen);
    toFront(trial);
    click(IDC_SPOT);
    rest(1000);
    SetCursorPos(onScreen.x, onScreen.y);
    check(waitFor([] { return textOf(IDC_SPOT_TEXT).find(L"soldan") != std::wstring::npos; }, 8000), "saves the spot under the mouse");

    // Clicks
    check(startWith(0), "waits for the main game");
    SetCursorPos(onScreen.x + 200, onScreen.y + 400);
    rest(200);
    front.moves = 0;
    POINT before, after;
    GetCursorPos(&before);
    check(finished(15000), "the trial ends");
    GetCursorPos(&after);
    std::printf("      back: %d down, %d up at %ld,%ld; front: %d down, %d lost focus\n", back.downs, back.ups, back.last.x, back.last.y, front.downs, front.deactivations);
    check(back.downs == 10 && back.ups == 10, "the game in the back gets 10 whole clicks");
    check(abs(back.last.x - spot.x) <= 1 && abs(back.last.y - spot.y) <= 1, "at the chosen spot");
    check(back.activations == 0 && front.deactivations == 0 && GetForegroundWindow() == frontWindow, "the main game stays in front");
    check(front.downs == 0 && front.keyDowns == 0, "the main game gets nothing");
    check(before.x == after.x && before.y == after.y, "the mouse does not move");

    toFront(trial);
    rest(300);
    if (argc > 2) savePicture(argv[2]);
    click(IDC_YES);
    check(waitFor([] { return visible(IDC_COPY) && !visible(IDC_YES); }, 2000), "the answer leads to the result");
    click(IDC_COPY);
    check(waitFor([] { return textOf(IDC_STATUS).find(L"Kopyalandı") == 0; }, 2000), "copies the result");
    std::wstring copied;
    if (OpenClipboard(nullptr)) {
        if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) copied = static_cast<const wchar_t*>(GlobalLock(data));
        CloseClipboard();
    }
    check(copied.find(L"Sonuç: Çalıştı\r\n") != std::wstring::npos && copied.find(L"10 x Sol tıklama") != std::wstring::npos && copied.find(L"Yer: soldan %24") != std::wstring::npos, "the result is complete");

    // Keys
    check(startWith(1) && finished(15000) && back.keyDowns == 10 && back.keyUps == 10 && front.keyDowns == 0, "keys go to the back only");

    // A game that jumps to the front
    jump = true;
    check(startWith(0), "starts again");
    bool stopped = finished(15000);
    rest(300);
    std::printf("      stopped %d, back: %d down, %d up, in front %d\n", stopped, back.downs, back.ups, GetForegroundWindow() == backWindow);
    check(stopped && back.downs == 1 && back.ups == 1, "stops when the game jumps to the front");
    jump = false;

    // Stopping, and a minimized game
    bool two = startWith(0) && waitFor([] { return back.downs == 2; }, 10000);
    click(IDC_START);
    stopped = finished(2000);
    rest(700);
    check(two && stopped && back.downs == back.ups && back.downs < 4, "Durdur stops at once and releases the button");
    ShowWindow(backWindow, SW_SHOWMINNOACTIVE);
    click(IDC_START);
    check(waitFor([] { return textOf(IDC_STATUS).find(L"Bu oyun küçültülmüş") == 0; }, 2000), "a minimized game is refused");

    PostMessageW(trial, WM_CLOSE, 0, 0);
    check(waitFor([&] { return WaitForSingleObject(pi.hProcess, 0) == WAIT_OBJECT_0; }, 3000), "the program closes");
    std::printf("%d failures\n", failures);
    return failures != 0;
}
