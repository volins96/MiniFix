// SPDX-License-Identifier: GPL-3.0-only
#include "windows_list.h"

#include <dwmapi.h>
#include <tlhelp32.h>

namespace mf {

static std::wstring pathOfProcess(HANDLE process) {
    wchar_t buf[1024];
    DWORD n = ARRAYSIZE(buf);
    return QueryFullProcessImageNameW(process, 0, buf, &n) ? std::wstring(buf, n) : L"";
}

static std::string exeOfProcess(DWORD pid) {
    std::wstring path;
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        path = pathOfProcess(process);
        CloseHandle(process);
    }
    if (path.empty()) {
        // Protected games can refuse to be opened. The process list still names them.
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap != INVALID_HANDLE_VALUE) {
            PROCESSENTRY32W e{};
            e.dwSize = sizeof e;
            for (BOOL ok = Process32FirstW(snap, &e); ok; ok = Process32NextW(snap, &e)) {
                if (e.th32ProcessID == pid) {
                    path = e.szExeFile;
                    break;
                }
            }
            CloseHandle(snap);
        }
    }
    size_t slash = path.find_last_of(L"\\/");
    return utf8(slash == std::wstring::npos ? path : path.substr(slash + 1));
}

bool sameExe(const std::string& a, const std::string& b) {
    return !a.empty() && CompareStringOrdinal(wide(a).c_str(), -1, wide(b).c_str(), -1, TRUE) == CSTR_EQUAL;
}

std::string exeOfWindow(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (!pid) return {};
    std::string exe = exeOfProcess(pid);
    if (sameExe(exe, "ApplicationFrameHost.exe")) {
        // Store apps are shown inside a frame owned by Windows; look for the real owner.
        struct Find { DWORD host, app; } find{pid, 0};
        EnumChildWindows(window, [](HWND child, LPARAM p) -> BOOL {
            auto& f = *reinterpret_cast<Find*>(p);
            DWORD childPid = 0;
            GetWindowThreadProcessId(child, &childPid);
            if (childPid && childPid != f.host) f.app = childPid;
            return f.app == 0;
        }, reinterpret_cast<LPARAM>(&find));
        if (find.app) exe = exeOfProcess(find.app);
    }
    return exe;
}

// Integrity level of a process. Windows does not show the one of an
// administrator's program to normal programs, which is an answer as well.
static DWORD rightsOf(HANDLE process) {
    HANDLE token;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token)) return GetLastError() == ERROR_ACCESS_DENIED ? SECURITY_MANDATORY_HIGH_RID : 0;
    alignas(TOKEN_MANDATORY_LABEL) BYTE buf[128];
    DWORD size = 0, level = 0;
    if (GetTokenInformation(token, TokenIntegrityLevel, buf, sizeof buf, &size)) {
        PSID sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buf)->Label.Sid;
        level = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1u);
    }
    CloseHandle(token);
    return level;
}

bool blocksInput(HWND window) {
    static const DWORD own = rightsOf(GetCurrentProcess());
    if (own >= SECURITY_MANDATORY_HIGH_RID) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    if (!process) return false;  // unknown: better no message than a wrong one
    bool blocked = rightsOf(process) > own;
    if (blocked) {
        wchar_t windows[MAX_PATH];
        int n = static_cast<int>(GetWindowsDirectoryW(windows, ARRAYSIZE(windows)));
        std::wstring path = pathOfProcess(process);
        if (static_cast<int>(path.size()) > n && CompareStringOrdinal(path.c_str(), n, windows, n, TRUE) == CSTR_EQUAL && path[static_cast<size_t>(n)] == L'\\') blocked = false;
    }
    CloseHandle(process);
    return blocked;
}

bool coversScreen(HWND window) {
    RECT r;
    MONITORINFO m{};
    m.cbSize = sizeof m;
    if (!GetWindowRect(window, &r) || !GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &m)) return false;
    const RECT& s = m.rcMonitor;
    return r.left <= s.left && r.top <= s.top && r.right >= s.right && r.bottom >= s.bottom;
}

std::vector<OpenWindow> listOpenWindows() {
    std::vector<OpenWindow> out;
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        auto& list = *reinterpret_cast<std::vector<OpenWindow>*>(p);
        if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
        if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
        int cloaked = 0;
        DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        if (cloaked) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (pid == GetCurrentProcessId()) return TRUE;
        wchar_t title[256];
        // InternalGetWindowText does not wait for programs that have stopped responding.
        if (InternalGetWindowText(w, title, ARRAYSIZE(title)) <= 0) return TRUE;
        OpenWindow item{utf8(title), exeOfWindow(w), w};
        wchar_t cls[64] = L"";
        GetClassNameW(w, cls, ARRAYSIZE(cls));
        if (item.exe.empty() || lstrcmpW(cls, L"Progman") == 0) return TRUE;
        list.push_back(std::move(item));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

GameWindow findGame(const std::string& exe, const std::string& title, HWND chosen) { return findGame(listOpenWindows(), exe, title, chosen); }

GameWindow findGame(const std::vector<OpenWindow>& open, const std::string& exe, const std::string& title, HWND chosen) {
    if (exe.empty()) return {};
    if (IsWindow(chosen) && sameExe(exeOfWindow(chosen), exe)) return {chosen, false};
    HWND any = nullptr, titled = nullptr;
    int fits = 0, titles = 0;
    for (const OpenWindow& w : open) {
        if (!sameExe(w.exe, exe)) continue;
        any = w.window;
        ++fits;
        if (w.title != title) continue;
        titled = w.window;
        ++titles;
    }
    if (fits == 1) return {any, false};
    if (titles == 1) return {titled, false};
    return {nullptr, fits > 1};
}

}  // namespace mf
