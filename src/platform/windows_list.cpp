// SPDX-License-Identifier: GPL-3.0-only
#include "windows_list.h"

#include <dwmapi.h>
#include <tlhelp32.h>

namespace mf {

static std::string exeOfProcess(DWORD pid) {
    std::wstring path;
    if (HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t buf[1024];
        DWORD n = ARRAYSIZE(buf);
        if (QueryFullProcessImageNameW(process, 0, buf, &n)) path.assign(buf, n);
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
        OpenWindow item{utf8(title), exeOfWindow(w)};
        wchar_t cls[64] = L"";
        GetClassNameW(w, cls, ARRAYSIZE(cls));
        if (item.exe.empty() || lstrcmpW(cls, L"Progman") == 0) return TRUE;
        list.push_back(std::move(item));
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

}  // namespace mf
