#include <windows.h>
#include <cstdio>
#include <string>
#include <vector>
#include "resource.h"
static HWND target, cover;
static POINT spot{100, 100};
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcW(w, m, a, b); }
static void rest(DWORD ms) {
    for (DWORD s = GetTickCount(); GetTickCount() - s < ms;) {
        MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
        MsgWaitForMultipleObjects(0, nullptr, FALSE, 10, QS_ALLINPUT);
    }
}
static BOOL CALLBACK find(HWND w, LPARAM) { wchar_t t[300]; GetWindowTextW(w, t, 300); if (wcsstr(t, L"Electron target")) target = w; return TRUE; }
static BOOL CALLBACK list(HWND w, LPARAM) {
    wchar_t c[100]; RECT r; GetClassNameW(w, c, 100); GetWindowRect(w, &r);
    printf("  child %ls style %lx ex %lx  %ld,%ld %ldx%ld thread %lu\n", c, GetWindowLongW(w, GWL_STYLE), GetWindowLongW(w, GWL_EXSTYLE), r.left, r.top, r.right-r.left, r.bottom-r.top, GetWindowThreadProcessId(w, nullptr)); return TRUE; }
static void say(const char* what) { wchar_t t[400] = L""; InternalGetWindowText(target, t, 400); printf("%-34s %ls  front=%d\n", what, t, GetForegroundWindow() == cover); fflush(stdout); }
static void clicks(HWND w, int moves, int hold, bool activate) {
    POINT p = spot; MapWindowPoints(target, w, &p, 1); LPARAM l = MAKELPARAM(p.x, p.y);
    (void)activate;
    for (int i = 0; i < 5; i++) {
        for (int k = 0; k < moves; k++) { PostMessageW(w, WM_MOUSEMOVE, 0, l); if (moves > 1) rest(20); }
        PostMessageW(w, WM_LBUTTONDOWN, MK_LBUTTON, l); if (hold) rest(hold);
        PostMessageW(w, WM_LBUTTONUP, 0, l); rest(200);
    }
    rest(300);
}
int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    std::wstring cmd = L"\"" + std::wstring(argv[1]) + L"\" \"" + argv[2] + L"\"" + (argc > 3 ? L" cookie" : L"");
    STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return 2;
    for (int i = 0; i < 60 && !target; i++) { rest(500); EnumWindows(find, 0); }
    rest(3000);
    if (!target) { puts("no window"); return 1; }
    if (argc > 3) {
        wchar_t t[400] = L"";
        for (int i = 0; i < 60 && !wcsstr(t, L"ready"); i++) { rest(500); InternalGetWindowText(target, t, 400); }
        const wchar_t* at = wcschr(t, L'@');
        if (at) swscanf(at, L"@%ld,%ld", &spot.x, &spot.y);
        // The page's coordinates start at the inner window.
        printf("Electron target cookie at %ld,%ld\n", spot.x, spot.y);
    }
    EnumChildWindows(target, list, 0);
    WNDCLASSW c{}; c.lpfnWndProc = proc; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"Cover"; c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); RegisterClassW(&c);
    cover = CreateWindowW(L"Cover", L"Cover", WS_POPUP | WS_VISIBLE, 600, 0, 300, 300, nullptr, nullptr, c.hInstance, nullptr);
    HWND legacy = FindWindowExW(target, nullptr, L"Chrome_RenderWidgetHostHWND", nullptr);
    for (int covered = 0; covered < 2; covered++) {
        INPUT key[2]{}; key[0].type = key[1].type = INPUT_KEYBOARD; key[0].ki.wVk = key[1].ki.wVk = 0xE8; key[1].ki.dwFlags = KEYEVENTF_KEYUP; SendInput(2, key, sizeof(INPUT));
        if (covered) {
            HWND old = cover;
            cover = CreateWindowW(L"Cover", L"Cover", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, c.hInstance, nullptr);
            DestroyWindow(old);
        }
        SetForegroundWindow(cover); SetCursorPos(700, 100); rest(4000);
        printf("-- %s\n", covered ? "fully covered" : "visible, not in front"); say("start");
        clicks(target, 1, 50, false); say("top window (version 0.1)");
        if (argc > 3) {
            POINT keep = spot; RECT r; GetClientRect(target, &r); spot = {r.right / 2, r.bottom / 2};
            clicks(target, 1, 50, false); say("middle of the window"); spot = keep;
            clicks(legacy, 1, 50, false); say("inner window");
            continue;
        }
        clicks(target, 0, 50, false); say("top, no move");
        clicks(target, 1, 0, false); say("top, no hold");
        if (legacy) { clicks(legacy, 1, 50, false); say("inner window"); clicks(legacy, 0, 50, false); say("inner, no move"); clicks(legacy, 1, 0, false); say("inner, no hold"); }
        for (int k = 0; k < 2; k++) { HWND w = k ? legacy : target; if (!w) continue; LPARAM s = MapVirtualKeyW('E', MAPVK_VK_TO_VSC) << 16; PostMessageW(w, WM_KEYDOWN, 'E', s | 1); rest(50); PostMessageW(w, WM_KEYUP, 'E', s | 0xC0000001); rest(300); say(k ? "key to inner" : "key to top"); }
    }
    SetWindowPos(cover, HWND_TOP, 600, 0, 300, 300, 0); rest(2000); say("uncovered again");
    if (argc > 4) {
        STARTUPINFOW s2{}; s2.cb = sizeof s2; PROCESS_INFORMATION p2{}; std::wstring c2 = argv[4];
        CreateProcessW(nullptr, c2.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s2, &p2); rest(3000);
        HWND d = FindWindowW(nullptr, L"MiniFix arka plan denemesi");
        SetWindowPos(d, HWND_TOP, 400, 100, 0, 0, SWP_NOSIZE);
        auto press = [&](int id) { PostMessageW(d, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), (LPARAM)GetDlgItem(d, id)); };
        printf("Electron target pick %ld\n", (long)SendDlgItemMessageW(d, IDC_WINDOWS, CB_SELECTSTRING, (WPARAM)-1, (LPARAM)L"Electron target"));
        press(IDC_REFRESH); rest(300); press(IDC_SPOT); rest(500);
        SetWindowPos(target, HWND_TOP, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
        POINT p = spot; ClientToScreen(target, &p); SetCursorPos(p.x, p.y); rest(6000);
        wchar_t t[400] = L""; SendDlgItemMessageW(d, IDC_SPOT_TEXT, WM_GETTEXT, 400, (LPARAM)t); printf("Electron target spot %ls\n", t);
        say("before the program"); press(IDC_START); rest(300);
        HWND old = cover; cover = CreateWindowW(L"Cover", L"Cover", WS_POPUP | WS_VISIBLE, 0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), nullptr, nullptr, c.hInstance, nullptr);
        DestroyWindow(old); SetForegroundWindow(cover); SetCursorPos(700, 100); rest(12000);
        say("after 10 clicks by the program");
        TerminateProcess(p2.hProcess, 0);
    }
    PostMessageW(target, WM_CLOSE, 0, 0);
    return 0;
}
