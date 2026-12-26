// SPDX-License-Identifier: GPL-3.0-only
//
// A small trial, separate from MiniFix: can a game that is not in front be
// clicked with ordinary window messages? It uses PostMessage only. It never
// moves the mouse, never changes the active window during a trial and never
// touches the game's process.
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

#include <algorithm>
#include <string>
#include <vector>

#include "resource.h"

namespace {

constexpr int kRepeats = 10;
constexpr UINT_PTR kTrialTimer = 1, kSpotTimer = 2;
constexpr UINT kTickMs = 50;
constexpr int kTicksPerRepeat = 10;     // two per second
constexpr int kSettleTicks = 60;        // the main game has been in front for 3 seconds
constexpr int kGiveUpTicks = 60 * 20;   // nobody switched to a game for a minute
constexpr int kSpotSeconds = 5;

struct Target {
    HWND window;
    std::wstring exe;
};

struct Action {
    const wchar_t* name;
    UINT key;  // 0 is the left mouse button
};
constexpr Action kActions[] = {
    {L"Sol tıklama", 0}, {L"Boşluk tuşu", VK_SPACE}, {L"E tuşu", 'E'}, {L"F tuşu", 'F'}, {L"R tuşu", 'R'},
};

enum class Phase { Idle, Waiting, Sending };

HWND dlg;
std::vector<Target> targets;
bool spotSet = false;       // the middle of a window is rarely the right place, so there is no default
double spotX = 0, spotY = 0;  // share of the game's client area
int spotLeft = 0;

Phase phase = Phase::Idle;
Target target;
Action action = kActions[0];
int ticks = 0, sent = 0;
bool down = false;
HWND inputWindow = nullptr;  // the window that got the last press
LPARAM pressPoint = 0;
HWND front = nullptr;
std::wstring frontExe, note, report;

std::wstring exeOf(HWND window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    HANDLE process = pid ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid) : nullptr;
    if (!process) return L"?";
    wchar_t path[1024];
    DWORD n = ARRAYSIZE(path);
    std::wstring exe = QueryFullProcessImageNameW(process, 0, path, &n) ? std::wstring(path, n) : L"?";
    CloseHandle(process);
    return exe.substr(exe.find_last_of(L"\\/") + 1);
}

void status(const std::wstring& text) { SetDlgItemTextW(dlg, IDC_STATUS, text.c_str()); }

void show(int id, bool visible) { ShowWindow(GetDlgItem(dlg, id), visible ? SW_SHOW : SW_HIDE); }

void showButtons(bool answers, bool copy) {
    for (int id : {IDC_YES, IDC_DISTURBED, IDC_FAILED}) show(id, answers);
    show(IDC_COPY, copy);
}

void resetSpot() {
    spotSet = false;
    SetDlgItemTextW(dlg, IDC_SPOT_TEXT, L"Henüz gösterilmedi");
}

void fillWindows() {
    HWND box = GetDlgItem(dlg, IDC_WINDOWS);
    int old = ComboBox_GetCurSel(box);
    HWND oldWindow = old >= 0 ? targets[static_cast<size_t>(old)].window : nullptr;
    targets.clear();
    ComboBox_ResetContent(box);
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        if (!IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
        if (GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
        int cloaked = 0;
        DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof cloaked);
        if (cloaked) return TRUE;
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        wchar_t title[200], cls[64] = L"";
        // InternalGetWindowText does not wait for programs that have stopped responding.
        if (pid == GetCurrentProcessId() || InternalGetWindowText(w, title, ARRAYSIZE(title)) <= 0) return TRUE;
        GetClassNameW(w, cls, ARRAYSIZE(cls));
        if (lstrcmpW(cls, L"Progman") == 0) return TRUE;
        Target t{w, exeOf(w)};
        ComboBox_AddString(reinterpret_cast<HWND>(p), (std::wstring(title) + L"  (" + t.exe + L")").c_str());
        targets.push_back(std::move(t));
        return TRUE;
    }, reinterpret_cast<LPARAM>(box));

    auto pick = std::find_if(targets.begin(), targets.end(), [&](const Target& t) { return t.window == oldWindow; });
    if (pick == targets.end()) {
        resetSpot();
        pick = std::find_if(targets.begin(), targets.end(), [](const Target& t) {
            return CompareStringOrdinal(t.exe.substr(0, 12).c_str(), -1, L"RobloxPlayer", -1, TRUE) == CSTR_EQUAL;
        });
    }
    if (pick != targets.end()) ComboBox_SetCurSel(box, static_cast<int>(pick - targets.begin()));
}

// The chosen game, or nothing after telling the user what is wrong.
bool chosen(Target& out) {
    int i = ComboBox_GetCurSel(GetDlgItem(dlg, IDC_WINDOWS));
    if (i < 0) {
        status(L"Önce listeden arka plandaki oyunu seç. Listede yoksa oyunu aç ve Yenile'ye bas.");
        return false;
    }
    out = targets[static_cast<size_t>(i)];
    if (!IsWindow(out.window)) {
        status(L"Bu oyun kapanmış. Yenile'ye bas ve yeniden seç.");
        return false;
    }
    if (IsIconic(out.window)) {
        status(L"Bu oyun küçültülmüş. Oyunu ekranda aç, sonra yeniden dene.");
        return false;
    }
    return true;
}

void enableInputs(bool on) {
    for (int id : {IDC_WINDOWS, IDC_REFRESH, IDC_SPOT, IDC_ACTION}) EnableWindow(GetDlgItem(dlg, id), on);
}

// ---- Choosing the spot ----------------------------------------------------

void spotTick() {
    if (--spotLeft > 0) {
        SetDlgItemTextW(dlg, IDC_SPOT, (std::to_wstring(spotLeft) + L"...").c_str());
        return;
    }
    KillTimer(dlg, kSpotTimer);
    SetDlgItemTextW(dlg, IDC_SPOT, L"Yeri göster");
    SetWindowPos(dlg, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    enableInputs(true);
    EnableWindow(GetDlgItem(dlg, IDC_START), TRUE);

    POINT p;
    RECT r{};
    GetCursorPos(&p);
    HWND under = GetAncestor(WindowFromPoint(p), GA_ROOT);
    bool ok = under == target.window && ScreenToClient(target.window, &p) && GetClientRect(target.window, &r) && PtInRect(&r, p);
    if (!ok) {
        status(L"Fare seçtiğin oyunun üstünde değildi, yer değişmedi. Yeniden dene.");
        return;
    }
    spotX = (p.x + 0.5) / r.right;
    spotY = (p.y + 0.5) / r.bottom;
    spotSet = true;
    wchar_t text[80];
    wsprintfW(text, L"Şu an: soldan %%%d, yukarıdan %%%d", static_cast<int>(spotX * 100), static_cast<int>(spotY * 100));
    SetDlgItemTextW(dlg, IDC_SPOT_TEXT, text);
    status(L"Yer kaydedildi. Şimdi Dene'ye basabilirsin.");
}

void startSpot() {
    if (!chosen(target)) return;
    showButtons(false, false);
    enableInputs(false);
    EnableWindow(GetDlgItem(dlg, IDC_START), FALSE);
    status(L"Fareyi oyunda tıklanacak yerin üstüne götür ve orada beklet. Tıklama.");
    // Bring the game up so it can be seen, with this window still above it.
    SetForegroundWindow(target.window);
    SetWindowPos(dlg, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    spotLeft = kSpotSeconds;
    SetDlgItemTextW(dlg, IDC_SPOT, (std::to_wstring(spotLeft) + L"...").c_str());
    SetTimer(dlg, kSpotTimer, 1000, nullptr);
}

// ---- Trial ----------------------------------------------------------------

// The innermost window at the chosen spot, and the spot inside it.
HWND windowAtSpot(LPARAM& point) {
    RECT r{};
    GetClientRect(target.window, &r);
    POINT p{static_cast<LONG>(r.right * spotX), static_cast<LONG>(r.bottom * spotY)};
    HWND w = target.window;
    for (;;) {
        HWND child = ChildWindowFromPointEx(w, p, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!child || child == w) break;
        MapWindowPoints(w, child, &p, 1);
        w = child;
    }
    point = MAKELPARAM(p.x, p.y);
    return w;
}

bool press() {
    if (action.key) {
        inputWindow = target.window;
        LPARAM scan = static_cast<LPARAM>(MapVirtualKeyW(action.key, MAPVK_VK_TO_VSC)) << 16;
        return PostMessageW(inputWindow, WM_KEYDOWN, action.key, scan | 1);
    }
    inputWindow = windowAtSpot(pressPoint);
    return PostMessageW(inputWindow, WM_MOUSEMOVE, 0, pressPoint) &&
           PostMessageW(inputWindow, WM_LBUTTONDOWN, MK_LBUTTON, pressPoint);
}

bool release() {
    down = false;
    if (action.key) {
        LPARAM scan = static_cast<LPARAM>(MapVirtualKeyW(action.key, MAPVK_VK_TO_VSC)) << 16;
        return PostMessageW(inputWindow, WM_KEYUP, action.key, scan | 0xC0000001);
    }
    return PostMessageW(inputWindow, WM_LBUTTONUP, 0, pressPoint);
}

void stop(const std::wstring& text) {
    KillTimer(dlg, kTrialTimer);
    if (down) release();
    phase = Phase::Idle;
    enableInputs(true);
    SetDlgItemTextW(dlg, IDC_START, L"Dene");
    status(text);
    showButtons(sent > 0, false);
}

void sendFailed(DWORD error) {
    stop(error == ERROR_ACCESS_DENIED
             ? L"Windows izin vermedi, çünkü oyun yönetici olarak çalışıyor. Bu programı kapat, sağ tıklayıp Yönetici olarak çalıştır ile aç."
             : L"Oyuna gönderilemedi (Windows hatası " + std::to_wstring(error) + L").");
}

void trialTick() {
    if (!IsWindow(target.window)) return stop(L"Arka plandaki oyun kapandı, deneme durdu.");
    if (IsIconic(target.window)) return stop(L"Arka plandaki oyun küçültüldü, deneme durdu. Oyun ekranda açık kalmalı.");
    HWND now = GetForegroundWindow();

    if (phase == Phase::Waiting) {
        static int settled = 0;
        if (ticks == 0) settled = 0;
        if (++ticks > kGiveUpTicks) return stop(L"Bir dakika içinde asıl oyuna geçilmedi. Hazır olunca Dene'ye yeniden bas.");
        settled = now && now != dlg && now != target.window && now == front ? settled + 1 : 0;
        front = now;
        if (settled < kSettleTicks) return;
        frontExe = exeOf(front);
        phase = Phase::Sending;
        ticks = 0;
    }

    if (now == target.window) {
        note = L"İkinci oyun deneme sırasında öne geldi.";
        return stop(L"İkinci oyun öne geldi ve deneme durdu (" + std::to_wstring(sent) + L" gönderildi). " +
                    L"Ona sen geçmediysen oyun kendiliğinden öne atlıyor demektir. Gönderilenler sayıldı mı?");
    }

    int step = ticks++ % kTicksPerRepeat;
    if (step == 0 && sent < kRepeats) {
        if (!press()) return sendFailed(GetLastError());
        down = true;
        ++sent;
        status(L"Gönderiliyor: " + std::to_wstring(sent) + L" / " + std::to_wstring(kRepeats));
    } else if (step == 1 && down) {
        if (!release()) return sendFailed(GetLastError());
    } else if (step == 2 && sent == kRepeats) {
        MessageBeep(MB_OK);
        stop(std::to_wstring(kRepeats) + L" kez gönderildi. Şimdi ikinci oyuna bak: gönderilenler sayıldı mı?");
    }
}

void startTrial() {
    if (phase != Phase::Idle) return stop(L"Deneme durduruldu.");
    if (!chosen(target)) return;
    action = kActions[ComboBox_GetCurSel(GetDlgItem(dlg, IDC_ACTION))];
    if (!action.key && !spotSet) return status(L"Önce Yeri göster'e bas ve fareyi oyunda tıklanacak şeyin üstünde beklet. Örneğin Cookie Clicker'da büyük kurabiyenin.");
    ticks = sent = 0;
    front = nullptr;
    note.clear();
    frontExe.clear();
    showButtons(false, false);
    enableInputs(false);
    SetDlgItemTextW(dlg, IDC_START, L"Durdur");
    status(L"Şimdi asıl oyununa geç ve oynamaya başla. 3 saniye sonra gönderim başlar, bitince bir ses duyarsın.");
    phase = Phase::Waiting;
    SetTimer(dlg, kTrialTimer, kTickMs, nullptr);
}

void answer(const wchar_t* result) {
    report = L"MiniFix arka plan denemesi 0.2\r\nSonuç: " + std::wstring(result) + L"\r\nArkadaki oyun: " + target.exe +
             L"\r\nÖndeki program: " + frontExe + L"\r\nGönderilen: " + std::to_wstring(sent) + L" x " + action.name;
    if (!action.key) {
        wchar_t place[80];
        wsprintfW(place, L"\r\nYer: soldan %%%d, yukarıdan %%%d", static_cast<int>(spotX * 100), static_cast<int>(spotY * 100));
        report += place;
    }
    if (!note.empty()) report += L"\r\nNot: " + note;
    status(L"Teşekkürler! Sonucu kopyala ve bu programı sana gönderen kişiye yapıştır.");
    showButtons(false, true);
}

void copyReport() {
    if (!OpenClipboard(dlg)) return status(L"Kopyalanamadı, yeniden dene.");
    EmptyClipboard();
    size_t bytes = (report.size() + 1) * sizeof(wchar_t);
    bool ok = false;
    if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* to = GlobalLock(memory)) {
            CopyMemory(to, report.c_str(), bytes);
            GlobalUnlock(memory);
            ok = SetClipboardData(CF_UNICODETEXT, memory) != nullptr;
        }
        if (!ok) GlobalFree(memory);
    }
    CloseClipboard();
    status(ok ? L"Kopyalandı. Mesaja yapıştırabilirsin." : L"Kopyalanamadı, yeniden dene.");
}

INT_PTR CALLBACK dialogProc(HWND window, UINT message, WPARAM w, LPARAM) {
    switch (message) {
    case WM_INITDIALOG: {
        dlg = window;
        HINSTANCE instance = GetModuleHandleW(nullptr);
        SendMessageW(dlg, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP))));
        for (const Action& a : kActions) ComboBox_AddString(GetDlgItem(dlg, IDC_ACTION), a.name);
        ComboBox_SetCurSel(GetDlgItem(dlg, IDC_ACTION), 0);
        fillWindows();
        return TRUE;
    }
    case WM_TIMER:
        if (w == kTrialTimer) trialTick();
        if (w == kSpotTimer) spotTick();
        return TRUE;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case IDC_WINDOWS:
            if (HIWORD(w) == CBN_SELCHANGE) resetSpot();
            break;
        case IDC_REFRESH: fillWindows(); break;
        case IDC_SPOT: startSpot(); break;
        case IDC_START: startTrial(); break;
        case IDC_YES: answer(L"Çalıştı"); break;
        case IDC_DISTURBED: answer(L"Çalıştı ama öndeki oyunu bozdu"); break;
        case IDC_FAILED: answer(L"Çalışmadı"); break;
        case IDC_COPY: copyReport(); break;
        case IDCANCEL:
            if (down) release();
            EndDialog(dlg, 0);
            break;
        }
        return TRUE;
    }
    return FALSE;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    // Only load system libraries from the Windows folder, never from the
    // folder the program was downloaded to.
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
    return DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_TRIAL), nullptr, dialogProc, 0) == -1;
}
