// SPDX-License-Identifier: GPL-3.0-only
#include "app.h"

#include <commdlg.h>
#include <dbt.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "../platform/keys.h"
#include "../platform/sound.h"
#include "../platform/system.h"
#include "../resource.h"
#include "../version.h"

namespace mf {

constexpr UINT kMsgEngine = WM_APP + 1, kMsgPanic = WM_APP + 2, kMsgTray = WM_APP + 3, kMsgUpdate = WM_APP + 4, kMsgRefused = WM_APP + 5;
enum Timer : UINT_PTR { kTimerApply = 1, kTimerSave, kTimerToast, kTimerStatus, kTimerUpdate, kTimerFront, kTimerSpot };
enum TrayCommand { kTrayOpen = 1, kTrayPanic, kTrayExit };
static UINT g_msgShow, g_msgQuit, g_msgTaskbar, g_msgShell;

static double nowMs() {
    LARGE_INTEGER c, f;
    QueryPerformanceCounter(&c);
    QueryPerformanceFrequency(&f);
    return static_cast<double>(c.QuadPart) * 1000.0 / static_cast<double>(f.QuadPart);
}

// ---- Settings -------------------------------------------------------------------

// The settings are kept twice, so that a file damaged by a power cut or a bad
// disk costs the user nothing.
static std::wstring settingsPath() { return dataFolder() + L"\\settings.json"; }
static std::wstring backupPath() { return dataFolder() + L"\\settings.backup.json"; }

void App::loadSettings() {
    std::wstring path = settingsPath();
    std::string text, copy;
    s_ = defaultSettings();
    bool exists = GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
    bool haveCopy = readFile(backupPath(), copy);
    if (exists && readFile(path, text) && settingsFromText(text, s_)) {
        if (copy != text) writeFile(backupPath(), text);
    } else {
        // Keep the unreadable file as well.
        if (exists) MoveFileExW(path.c_str(), (path + L".damaged").c_str(), MOVEFILE_REPLACE_EXISTING);
        if (haveCopy && settingsFromText(copy, s_)) loadNotice_ = LoadNotice::Restored;
        else if (exists || haveCopy) loadNotice_ = LoadNotice::Reset;
    }
    // The window lock and holding the button are off after every start. The
    // chosen game stays remembered.
    for (Profile& p : s_.profiles) p.lock.on = p.mouse.holdButton = false;
}

void App::saveSettings() {
    KillTimer(window_, kTimerSave);
    std::string text = settingsToText(s_);
    // One after the other: at any moment at least one of them is complete.
    bool ok = writeFile(settingsPath(), text);
    if (ok) writeFile(backupPath(), text);
    if (!ok && !saveWarned_) say(t(Str::saveBad));
    saveWarned_ = !ok;
}

void App::applySettings() {
    KillTimer(window_, kTimerApply);
    engine_->configure(profile(), s_.panicKey, s_.deviceId);
}

void App::touched() {
    SetTimer(window_, kTimerApply, 60, nullptr);
    SetTimer(window_, kTimerSave, 700, nullptr);
}

// ---- Window ----------------------------------------------------------------------

int App::run(HINSTANCE instance, bool startInTray) {
    g_msgShow = RegisterWindowMessageW(L"MiniFix.Show");
    g_msgQuit = RegisterWindowMessageW(L"MiniFix.Quit");  // sent by the installer
    g_msgTaskbar = RegisterWindowMessageW(L"TaskbarCreated");
    HANDLE single = CreateMutexW(nullptr, FALSE, L"Local\\MiniFix.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HWND other = FindWindowW(L"MiniFixWindow", nullptr)) {
            DWORD pid = 0;
            GetWindowThreadProcessId(other, &pid);
            AllowSetForegroundWindow(pid);
            PostMessageW(other, g_msgShow, 0, 0);
        }
        CloseHandle(single);
        return 0;
    }

    instance_ = instance;
    loadSettings();
    startsWithWindows_ = startsWithWindows();
    dialog_ = s_.riskAccepted ? Dialog::None : Dialog::Risk;
    selectAction(0);
    if (!gfx_.init() || !createWindow(instance)) {
        MessageBoxW(nullptr, L"MiniFix could not open its window.", L"MiniFix", MB_ICONERROR);
        return 1;
    }
    HWND w = window_;
    engine_ = std::make_unique<Engine>([w] { PostMessageW(w, kMsgEngine, 0, 0); }, [w] { PostMessageW(w, kMsgPanic, 0, 0); },
                                       [w](Tool tool) { PostMessageW(w, kMsgRefused, static_cast<WPARAM>(tool), 0); });
    applySettings();
    updateTray(true);
    afterEvent();
    // The messages the taskbar gets. Accessibility events (SetWinEventHook) are
    // not sent for programs that run as administrator, but these are.
    g_msgShell = RegisterWindowMessageW(L"SHELLHOOK");
    RegisterShellHookWindow(window_);
    if (loadNotice_ != LoadNotice::None) saveSettings();
    if (!startInTray || !s_.riskAccepted) showWindow();

    auto check = [w] {
        checkForUpdate([w](std::string v) {
            auto* p = new std::string(std::move(v));
            if (!PostMessageW(w, kMsgUpdate, 0, reinterpret_cast<LPARAM>(p))) delete p;
        });
    };
    if (!GetEnvironmentVariableW(L"MINIFIX_OFFLINE", nullptr, 0)) {
        check();
        SetTimer(window_, kTimerUpdate, 24 * 60 * 60 * 1000, nullptr);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER && msg.wParam == kTimerUpdate) check();
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    engine_.reset();
    CloseHandle(single);
    return 0;
}

bool App::createWindow(HINSTANCE instance) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = windowProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
    wc.lpszClassName = L"MiniFixWindow";
    RegisterClassExW(&wc);
    int size = GetSystemMetrics(SM_CXSMICON);
    trayIdle_ = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, size, size, 0));
    trayActive_ = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_ACTIVE), IMAGE_ICON, size, size, 0));
    trayWaiting_ = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_WAITING), IMAGE_ICON, size, size, 0));

    window_ = CreateWindowExW(0, wc.lpszClassName, L"MiniFix", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 860, nullptr, nullptr, instance, this);
    if (!window_) return false;
    ui_.window = window_;
    float dpi = static_cast<float>(GetDpiForWindow(window_));
    gfx_.setDpi(dpi);

    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(window_, MONITOR_DEFAULTTOPRIMARY), &mi);
    RECT a = mi.rcWork;
    int w = std::min<int>(static_cast<int>(1280 * dpi / 96), a.right - a.left - 16);
    int h = std::min<int>(static_cast<int>(860 * dpi / 96), a.bottom - a.top - 16);
    SetWindowPos(window_, nullptr, a.left + (a.right - a.left - w) / 2, a.top + (a.bottom - a.top - h) / 2, w, h, SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
    return true;
}

LRESULT CALLBACK App::windowProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_NCCREATE) {
        auto* self = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
        self->window_ = w;
        SetWindowLongPtrW(w, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(w, GWLP_USERDATA));
    return self ? self->onMessage(m, wp, lp) : DefWindowProcW(w, m, wp, lp);
}

LRESULT App::hitTestFrame(LPARAM lp) {
    POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
    ScreenToClient(window_, &p);
    RECT rc;
    GetClientRect(window_, &rc);
    float k = 96 / gfx_.dpi(), x = static_cast<float>(p.x) * k, y = static_cast<float>(p.y) * k;
    if (!IsZoomed(window_) && p.y < 6 && p.y >= 0) {
        if (x < 8) return HTTOPLEFT;
        if (p.x > rc.right - 8) return HTTOPRIGHT;
        return HTTOP;
    }
    if (maxRect_.contains(x, y)) return HTMAXBUTTON;  // shows the snap layouts of Windows 11
    if (y >= 0 && y < 60 && !ui_.popupOpen() && ui_.hitTest(x, y) == 0) return HTCAPTION;
    return HTCLIENT;
}

void App::paint() {
    PAINTSTRUCT ps;
    BeginPaint(window_, &ps);
    ui_.theme = theme();
    if (gfx_.begin(window_, ui_.theme.bg)) {
        ui_.paint([this] { frame(); });
        gfx_.end();
    }
    EndPaint(window_, &ps);
}

void App::event(InputEvent e) {
    ui_.theme = theme();
    ui_.dispatch(e, [this] { frame(); });
    afterEvent();
    if (later_.empty()) return;
    auto jobs = std::move(later_);
    later_.clear();
    for (auto& f : jobs) f();
    event({});
}

// Tells the engine when shortcuts must be ignored, and redraws.
void App::afterEvent() {
    if (!engine_) return;
    using B = Engine::Block;
    engine_->block(listen_ != Listen::None || ui_.editing() ? B::Everything : dialog_ != Dialog::None || recording_ ? B::Tools : B::Nothing);
    refresh();
}

// The window lost the keyboard: finish everything that waits for keys.
void App::leaveInput() {
    stopRecording();
    listen_ = Listen::None;
    InputEvent e;
    e.type = InputEvent::Press;  // a press outside of everything commits text fields
    e.x = e.y = -1;
    event(e);
    e.type = InputEvent::Click;
    event(e);
    ui_.closePopup();
}

void App::updateTimer() {
    // Only the visible running time needs a timer.
    bool on = visible_ && !IsIconic(window_) && engine_ && engine_->activeCount() > 0;
    if (on) SetTimer(window_, kTimerStatus, GetForegroundWindow() == window_ ? 250 : 1000, nullptr);
    else KillTimer(window_, kTimerStatus);
}

void App::say(const std::string& s) {
    toast_ = s;
    SetTimer(window_, kTimerToast, 3600, nullptr);
    refresh();
}

void App::showWindow() {
    visible_ = true;
    ShowWindow(window_, IsIconic(window_) ? SW_RESTORE : SW_SHOW);
    SetForegroundWindow(window_);
    BOOL dark = !s_.lightTheme;
    DwmSetWindowAttribute(window_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    ui_.theme = theme();
    ui_.dispatch({}, [this] { frame(); });
    updateTimer();
    refresh();
}

void App::hideToTray() {
    leaveInput();
    bell_ = false;
    visible_ = false;
    ShowWindow(window_, SW_HIDE);
    gfx_.releaseTarget();
    updateTimer();
    if (!s_.trayHintShown) {
        s_.trayHintShown = true;
        touched();
        balloon(t(Str::hidTray));
    }
}

void App::balloon(const std::string& s) {
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.hWnd = window_;
    n.uID = 1;
    n.uFlags = NIF_INFO;
    n.dwInfoFlags = NIIF_NONE;
    lstrcpynW(n.szInfoTitle, L"MiniFix", ARRAYSIZE(n.szInfoTitle));
    lstrcpynW(n.szInfo, wide(s).c_str(), ARRAYSIZE(n.szInfo));
    Shell_NotifyIconW(NIM_MODIFY, &n);
}

RunState App::activity() const {
    RunState all = RunState::Off;
    for (int i = 0; engine_ && i < kToolCount; ++i) all = std::max(all, engine_->status(static_cast<Tool>(i)).state);
    return all;
}

// A short name of the game the window lock belongs to.
std::string App::lockedGame() const {
    const WindowLock& l = s_.profile().lock;
    return l.title.empty() || l.title.size() > 28 ? l.exe : l.title;
}

void App::unlock() {
    profile().lock.on = false;
    refused_ = -1;
    refusedAt_ = 0;
    touched();
}

std::string App::backgroundProblem() const {
    const BackgroundConfig& b = background();
    if (b.exe.empty()) return t(Str::backNone);
    if (b.hold && !b.holdKey) return t(Str::keepNoKey);
    if (b.onSteps() && !b.firstAction()) return t(Str::backNoSteps);
    GameWindow g = findGame(b.exe, b.title, chosenGame());
    if (g.several) return fill(t(Str::backSeveral), b.exe);
    if (!g.window) return fill(t(Str::backMissing), b.exe);
    if (blocksInput(g.window)) return fill(t(Str::backAdmin), b.exe);
    return {};
}

void App::refused(Tool tool) {
    refused_ = static_cast<int>(tool);
    refresh();
    // The shortcut may be an ordinary key, so do not tell every time.
    ULONGLONG now = GetTickCount64();
    if (refusedAt_ && now - refusedAt_ < 60000) return;
    refusedAt_ = now;
    std::string s = tool == Tool::Background ? backgroundProblem() : profile().lock.exe.empty() ? t(Str::refusedNone) : fill(t(Str::refused), lockedGame());
    if (s.empty()) return;
    if (GetForegroundWindow() == window_) say(s);
    else balloon(s);
}

void App::toolsChanged() {
    bool on = false, off = false, working = false;
    for (int i = 0; i < kToolCount; ++i) {
        ToolStatus st = engine_->status(static_cast<Tool>(i));
        int is = st.state == RunState::Off ? 0 : 1 + st.macroId;
        if (is != toolWas_[i]) (is ? on : off) = true;
        if (i == static_cast<int>(Tool::Background) && toolWas_[i] == 1 + kTryRun && !is && st.hint == Hint::TryDone) {
            tryAsk_ = true;
            if (!s_.sounds) testSound(false);  // the user is in another game and waits for it
        }
        if (i == static_cast<int>(Tool::Background) && toolWas_[i] && !is && st.hint >= Hint::FieldDone && !s_.sounds) testSound(false);
        if (i == static_cast<int>(Tool::Background)) {
            // The field cannot go on by itself, and the user is in another game.
            const bool trouble = is && st.hint > Hint::FieldDone;
            if (trouble && !fieldTrouble_) {
                testSound(false);
                if (GetForegroundWindow() != window_) balloon(statusText(Tool::Background, st));
            }
            fieldTrouble_ = trouble;
        }
        toolWas_[i] = is;
        working |= st.state == RunState::Running;
    }
    if (working) frontChanged();
    keepAwake(working);  // not while it only waits for the game
    if (on) {
        adminGame_.clear();
        refused_ = -1;
    }
    if (s_.sounds && (on || off)) testSound(on);
}

void App::frontChanged() {
    bool was = adminFront_;
    adminFront_ = blocksInput(GetForegroundWindow());
    if (visible_ && adminFront_ != was) refresh();
    // Wait a moment: windows can come to the front only briefly.
    if (adminFront_) SetTimer(window_, kTimerFront, 1500, nullptr);
    else KillTimer(window_, kTimerFront);
}

void App::checkFront() {
    KillTimer(window_, kTimerFront);
    HWND front = GetForegroundWindow();
    if (!blocksInput(front)) return;
    std::string exe = exeOfWindow(front);
    // Shortcuts do not reach MiniFix there either, so also look for a game when no tool is on.
    if (engine_->activeInFront() == 0 && !coversScreen(front) && !sameExe(exe, profile().lock.exe)) return;
    adminGame_ = exe;
    adminSeen_ = false;
    if (adminTold_ != exe) {
        adminTold_ = exe;
        balloon(fill(t(Str::adminGame), exe));
    }
    refresh();
}

std::wstring App::soundFile(bool on) const {
    if ((on ? s_.soundOn : s_.soundOff).empty()) return {};
    return dataFolder() + (on ? L"\\sound-on.wav" : L"\\sound-off.wav");
}

void App::testSound(bool on) { playSound(soundFile(on), on ? IDW_ON : IDW_OFF); }

void App::chooseSound(bool on) {
    std::wstring path;
    if (!pickFile(false, "", path, true)) return;
    if (!importSound(path, dataFolder() + (on ? L"\\sound-on.wav" : L"\\sound-off.wav"))) {
        say(t(Str::sndBad));
        return;
    }
    (on ? s_.soundOn : s_.soundOff) = utf8(path.substr(path.find_last_of(L"\\/") + 1));
    touched();
    testSound(on);
}

void App::updateTray(bool add) {
    // A green dot while a tool is working, a yellow one while it only waits for its window.
    RunState now = activity();
    int state = static_cast<int>(now) + 3 * static_cast<int>(s_.lang);
    if (!add && state == trayState_) return;
    trayState_ = state;
    // The taskbar button shows the icon of the window.
    HICON big = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(now == RunState::Running ? IDI_ACTIVE : now == RunState::Waiting ? IDI_WAITING : IDI_APP));
    HICON tray = now == RunState::Running ? trayActive_ : now == RunState::Waiting ? trayWaiting_ : trayIdle_;
    SendMessageW(window_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
    SendMessageW(window_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(tray));
    NOTIFYICONDATAW n{};
    n.cbSize = sizeof n;
    n.hWnd = window_;
    n.uID = 1;
    n.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
    n.uCallbackMessage = kMsgTray;
    n.hIcon = tray;
    std::string tip = "MiniFix: " + t(now == RunState::Running ? Str::running : now == RunState::Waiting ? Str::waiting : Str::ready);
    lstrcpynW(n.szTip, wide(tip).c_str(), ARRAYSIZE(n.szTip));
    if (Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &n) && add) {
        n.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &n);
    }
}

void App::trayMenu() {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kTrayOpen, wide(t(Str::open)).c_str());
    AppendMenuW(menu, MF_STRING, kTrayPanic, wide(t(Str::panic)).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kTrayExit, wide(t(Str::exit)).c_str());
    SetMenuDefaultItem(menu, kTrayOpen, FALSE);
    POINT p;
    GetCursorPos(&p);
    SetForegroundWindow(window_);  // otherwise the menu does not close by itself
    UINT cmd = static_cast<UINT>(TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window_, nullptr));
    DestroyMenu(menu);
    if (cmd == kTrayOpen) showWindow();
    if (cmd == kTrayPanic) panic();
    if (cmd == kTrayExit) DestroyWindow(window_);
}

bool App::pickFile(bool save, const std::string& name, std::wstring& path, bool sound) {
    std::wstring types = sound ? L"*.wav;*.mp3;*.m4a;*.wma" : L"*.minifix";
    std::wstring filter = wide(t(sound ? Str::sndFiles : Str::files)) + L" (" + types + L")";
    filter += L'\0';
    filter += types;
    filter += L'\0';
    filter += L'\0';
    std::wstring file = wide(name);
    for (wchar_t& c : file)
        if (c < 32 || wcschr(L"<>:\"/\\|?*", c)) c = L'_';
    file.resize(32768);
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o;
    o.hwndOwner = window_;
    o.lpstrFilter = filter.c_str();
    o.lpstrFile = file.data();
    o.nMaxFile = static_cast<DWORD>(file.size());
    o.lpstrDefExt = sound ? nullptr : L"minifix";
    o.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | (save ? OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST : OFN_FILEMUSTEXIST);
    if (!(save ? GetSaveFileNameW(&o) : GetOpenFileNameW(&o))) return false;
    path = file.c_str();
    return true;
}

void App::openUrl(const wchar_t* url) { ShellExecuteW(window_, L"open", url, nullptr, nullptr, SW_SHOWNORMAL); }

// ---- Messages ---------------------------------------------------------------------

LRESULT App::onMessage(UINT m, WPARAM wp, LPARAM lp) {
    float k = 96 / gfx_.dpi();
    float x = static_cast<float>(GET_X_LPARAM(lp)) * k, y = static_cast<float>(GET_Y_LPARAM(lp)) * k;
    if (m == g_msgShow && m) { showWindow(); return 0; }
    if (m == g_msgQuit && m) { DestroyWindow(window_); return 0; }
    if (m == g_msgTaskbar && m) { updateTray(true); return 0; }
    if (m == g_msgShell && m) {
        if ((wp & 0x7FFF) == HSHELL_WINDOWACTIVATED) frontChanged();
        return 0;
    }

    switch (m) {
        case WM_NCCALCSIZE: {
            if (!wp) break;
            // Keep the invisible resize borders, but use the title bar area ourselves.
            auto* p = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
            LONG top = p->rgrc[0].top;
            DefWindowProcW(window_, m, wp, lp);
            p->rgrc[0].top = top;
            if (IsZoomed(window_)) {
                UINT dpi = GetDpiForWindow(window_);
                p->rgrc[0].top += GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
            }
            return 0;
        }
        case WM_NCHITTEST: {
            LRESULT r = DefWindowProcW(window_, m, wp, lp);
            return r == HTCLIENT ? hitTestFrame(lp) : r;
        }
        case WM_NCMOUSEMOVE:
            if ((wp == HTMAXBUTTON) != pointerOnMax_) {
                pointerOnMax_ = wp == HTMAXBUTTON;
                refresh();
            }
            if (pointerOnMax_) {
                TRACKMOUSEEVENT t{sizeof t, TME_LEAVE | TME_NONCLIENT, window_, 0};
                TrackMouseEvent(&t);
                return 0;
            }
            break;
        case WM_NCMOUSELEAVE:
            pointerOnMax_ = pressedOnMax_ = false;
            refresh();
            break;
        case WM_NCLBUTTONDOWN:
            if (wp == HTMAXBUTTON) { pressedOnMax_ = true; return 0; }
            break;
        case WM_NCLBUTTONUP:
            if (wp == HTMAXBUTTON) {
                if (pressedOnMax_) ShowWindow(window_, IsZoomed(window_) ? SW_RESTORE : SW_MAXIMIZE);
                pressedOnMax_ = false;
                return 0;
            }
            break;
        case WM_GETMINMAXINFO: {
            auto* i = reinterpret_cast<MINMAXINFO*>(lp);
            i->ptMinTrackSize = {static_cast<LONG>(960 / k), static_cast<LONG>(600 / k)};
            return 0;
        }
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) gfx_.resize(LOWORD(lp), HIWORD(lp));
            if (visible_) {
                ui_.theme = theme();
                ui_.dispatch({}, [this] { frame(); });
            }
            updateTimer();
            refresh();
            return 0;
        case WM_DPICHANGED: {
            gfx_.setDpi(static_cast<float>(LOWORD(wp)));
            gfx_.releaseTarget();
            auto* r = reinterpret_cast<RECT*>(lp);
            SetWindowPos(window_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_PAINT: paint(); return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && engine_) leaveInput();
            updateTimer();
            break;

        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, window_, 0};
            TrackMouseEvent(&t);
            bool changed = ui_.mouseMove(x, y);
            if (ui_.isPressed() && wp & MK_LBUTTON) {
                InputEvent e;
                e.type = InputEvent::Drag;
                e.x = x;
                e.y = y;
                event(e);
            } else if (changed) {
                refresh();
            }
            return 0;
        }
        case WM_MOUSELEAVE: ui_.mouseLeave(); refresh(); return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, ui_.wantsText() ? IDC_IBEAM : ui_.wantsHand() ? IDC_HAND : IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK:
            SetCapture(window_);
            ui_.mouseMove(x, y);
            onMouseButton(MouseLeft, true, x, y);
            return 0;
        case WM_LBUTTONUP:
            ReleaseCapture();
            onMouseButton(MouseLeft, false, x, y);
            return 0;
        case WM_RBUTTONDOWN: onMouseButton(MouseRight, true, x, y); return 0;
        case WM_RBUTTONUP: onMouseButton(MouseRight, false, x, y); return 0;
        case WM_MBUTTONDOWN: onMouseButton(MouseMiddle, true, x, y); return 0;
        case WM_MBUTTONUP: onMouseButton(MouseMiddle, false, x, y); return 0;
        case WM_XBUTTONDOWN:
        case WM_XBUTTONUP: onMouseButton(HIWORD(wp) == XBUTTON1 ? MouseX1 : MouseX2, m == WM_XBUTTONDOWN, x, y); return TRUE;
        case WM_MOUSEWHEEL: {
            POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ScreenToClient(window_, &p);
            InputEvent e;
            e.type = InputEvent::Wheel;
            e.x = static_cast<float>(p.x) * k;
            e.y = static_cast<float>(p.y) * k;
            e.wheel = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wp)) / WHEEL_DELTA;
            event(e);
            return 0;
        }

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (onKeyDown(wp, lp)) return 0;
            break;
        case WM_KEYUP:
        case WM_SYSKEYUP:
            if (recording_) {
                Key key = keyFromMessage(wp, lp);
                const auto& list = macro().actions;
                // Ignore releases of keys that were pressed before the recording.
                bool known = recorded_ && std::any_of(list.begin(), list.end(), [&](const Action& a) { return a.key == key && !a.up; });
                if (known) record(key, true);
                return 0;
            }
            break;
        case WM_CHAR:
            if (ui_.editing() && wp >= 0x20) {
                InputEvent e;
                e.type = InputEvent::Char;
                e.ch = static_cast<wchar_t>(wp);
                event(e);
            }
            return 0;
        case WM_SYSCHAR: if (wp != VK_SPACE) return 0; break;
        case WM_SYSCOMMAND: if ((wp & 0xFFF0) == SC_KEYMENU && lp == 0) return 0; break;

        case WM_TIMER:
            switch (wp) {
                case kTimerApply: applySettings(); updateTray(false); refresh(); break;
                case kTimerSave: saveSettings(); break;
                case kTimerToast: KillTimer(window_, kTimerToast); toast_.clear(); refresh(); break;
                case kTimerStatus: updateTimer(); refresh(); break;
                case kTimerFront: checkFront(); break;
                case kTimerSpot: spotTick(); break;
            }
            return 0;
        case WM_DEVICECHANGE:
            if (engine_) engine_->devicesChanged();
            if (page_ == Page::Devices && visible_) {
                devices_ = listDevices();
                event({});
            }
            return TRUE;

        case kMsgEngine:
            toolsChanged();
            updateTray(false);
            updateTimer();
            if (visible_) event({});
            return 0;
        case kMsgRefused: refused(static_cast<Tool>(wp)); return 0;
        case kMsgPanic: say(t(Str::panicT)); return 0;
        case kMsgUpdate: {
            std::unique_ptr<std::string> v(reinterpret_cast<std::string*>(lp));
            if (isNewerVersion(*v, MINIFIX_VERSION)) newVersion_ = *v;
            if (visible_) event({});
            return 0;
        }
        case kMsgTray:
            if (LOWORD(lp) == WM_CONTEXTMENU) trayMenu();
            if (LOWORD(lp) == NIN_SELECT || LOWORD(lp) == NIN_KEYSELECT) showWindow();
            if (LOWORD(lp) == NIN_BALLOONUSERCLICK) {
                if (refused_ >= 0) go(static_cast<Page>(refused_));  // the tools come first, in the same order
                showWindow();
            }
            return 0;

        case WM_CLOSE: hideToTray(); return 0;
        case WM_QUERYENDSESSION: return TRUE;
        case WM_ENDSESSION:
            if (wp) {
                engine_->stopAll();
                saveSettings();
            }
            return 0;
        case WM_DESTROY: {
            endSpot();
            engine_->stopAll();
            saveSettings();
            NOTIFYICONDATAW n{};
            n.cbSize = sizeof n;
            n.hWnd = window_;
            n.uID = 1;
            Shell_NotifyIconW(NIM_DELETE, &n);
            DeregisterShellHookWindow(window_);
            PostQuitMessage(0);
            return 0;
        }
    }
    return DefWindowProcW(window_, m, wp, lp);
}

bool App::onMouseButton(uint16_t button, bool down, float x, float y) {
    if (recording_ && recordArea_.contains(x, y) && !ui_.isPressed()) {
        const auto& list = macro().actions;
        bool known = recorded_ && std::any_of(list.begin(), list.end(), [&](const Action& a) { return a.key == mouseKey(button) && !a.up; });
        if (down || known) record(mouseKey(button), !down);
        return true;
    }
    if (listen_ != Listen::None && button >= MouseMiddle && down) {
        if (listen_ == Listen::Hotkey || listen_ == Listen::Panic) capture(mouseKey(button));
        return true;
    }
    if (button != MouseLeft) return false;
    InputEvent e;
    e.type = down ? InputEvent::Press : InputEvent::Click;
    e.x = x;
    e.y = y;
    event(e);
    return true;
}

// Returns true when Windows should not handle the key as well.
bool App::onKeyDown(WPARAM vk, LPARAM lp) {
    bool repeat = (lp >> 30 & 1) != 0;
    if (listen_ != Listen::None || recording_) {
        if (vk == VK_ESCAPE) {
            stopRecording();
            listen_ = Listen::None;
            event({});
            return true;
        }
        // Alt Gr arrives as left Ctrl followed by right Alt; keep only the latter.
        MSG next;
        if (vk == VK_CONTROL && !(lp >> 24 & 1) && PeekMessageW(&next, window_, WM_KEYFIRST, WM_KEYLAST, PM_NOREMOVE) &&
            next.wParam == VK_MENU && (next.lParam >> 24 & 1) && next.time == static_cast<DWORD>(GetMessageTime()))
            return true;
        Key key = repeat ? Key{} : keyFromMessage(vk, lp);
        if (!key) return true;
        if (recording_) record(key, false);
        else capture(key);
        return true;
    }
    if (vk == VK_ESCAPE && !ui_.popupOpen()) {
        if (dialog_ != Dialog::None && dialog_ != Dialog::Risk) dialog_ = Dialog::None;
        bell_ = false;
        ui_.clearFocus();
        event({});
        return true;
    }
    if (GetKeyState(VK_MENU) < 0) return false;  // leave Alt+F4 and the like to Windows
    InputEvent e;
    e.type = InputEvent::KeyDown;
    e.vk = static_cast<int>(vk);
    e.shift = GetKeyState(VK_SHIFT) < 0;
    e.ctrl = GetKeyState(VK_CONTROL) < 0;
    event(e);
    return false;
}

// ---- Actions -----------------------------------------------------------------------

void App::go(Page p) {
    stopRecording();
    listen_ = Listen::None;
    bell_ = false;
    page_ = p;
    if (p == Page::Mouse || p == Page::Keyboard || p == Page::AntiAfk || p == Page::Background) lastTool_ = p;
    if (p == Page::Devices) devices_ = listDevices();
    if (p == Page::Settings) startsWithWindows_ = startsWithWindows();
    ui_.scrollTo(makeId("main"), 0);
}

void App::startOrStop(Tool tool) {
    stopRecording();
    applySettings();
    int id = tool == Tool::Keyboard ? macro().id : 0;
    if (engine_->status(tool).state != RunState::Off) {
        engine_->stop(tool);
    } else if (tool == Tool::Background) {
        std::string problem = backgroundProblem();
        if (!problem.empty() || !engine_->start(tool)) say(problem);
        else tryAsk_ = false;
    } else if (!engine_->start(tool, id)) {
        bool noWindow = profile().lock.on && profile().lock.exe.empty();
        say(t(noWindow ? Str::lockNone : tool == Tool::Keyboard ? Str::noActs : Str::noSteps));
    }
}

// ---- Background macro ---------------------------------------------------------------

void App::chooseWindow(const OpenWindow& o) {
    if (!pickGame_) {
        profile().lock.exe = o.exe;
        profile().lock.title = o.title;
    } else {
        BackgroundConfig& b = profile().background;
        if (!sameExe(b.exe, o.exe)) b.tried = BackgroundConfig::Untried;
        b.exe = o.exe;
        b.title = o.title;
        b.window = reinterpret_cast<UINT_PTR>(o.window);
        tryAsk_ = false;
        refused_ = -1;
    }
    dialog_ = Dialog::None;
    touched();
}

void App::startTrial() {
    applySettings();
    tryAsk_ = false;
    std::string problem = backgroundProblem();
    if (!problem.empty() || !engine_->start(Tool::Background, kTryRun)) say(problem);
}

// A line of text above the game, because MiniFix is behind it meanwhile. The
// mouse goes through it.
static LRESULT CALLBACK spotHintProc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_SETTEXT) InvalidateRect(w, nullptr, TRUE);
    if (m != WM_PAINT) return DefWindowProcW(w, m, wp, lp);
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(w, &ps);
    RECT r;
    GetClientRect(w, &r);
    wchar_t s[200];
    int n = GetWindowTextW(w, s, ARRAYSIZE(s));
    HFONT font = CreateFontW(-MulDiv(20, static_cast<int>(GetDpiForWindow(w)), 96), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(255, 255, 255));
    DrawTextW(dc, s, n, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(font);
    EndPaint(w, &ps);
    return 0;
}

void App::pickSpot() {
    if (spotLeft_) return endSpot();
    HWND g = game();
    if (!g) {
        const BackgroundConfig& b = background();
        bool several = findGame(b.exe, b.title, chosenGame()).several;
        say(b.exe.empty() ? t(Str::backNone) : fill(t(several ? Str::backSeveral : Str::backMissing), b.exe));
        return;
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc = spotHintProc;
    wc.hInstance = instance_;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = L"MiniFixSpotHint";
    RegisterClassW(&wc);  // fails harmlessly the second time
    MONITORINFO mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(MonitorFromWindow(g, MONITOR_DEFAULTTONEAREST), &mi);
    int dpi = static_cast<int>(GetDpiForWindow(g)), mw = mi.rcMonitor.right - mi.rcMonitor.left;
    int hw = std::min(MulDiv(760, dpi, 96), mw), hh = MulDiv(56, dpi, 96);
    spotHint_ = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT, wc.lpszClassName, L"", WS_POPUP,
                                mi.rcMonitor.left + (mw - hw) / 2, mi.rcMonitor.top + hh / 2, hw, hh, nullptr, nullptr, instance_, nullptr);
    SetLayeredWindowAttributes(spotHint_, 0, 225, LWA_ALPHA);
    if (IsIconic(g)) ShowWindowAsync(g, SW_RESTORE);
    SetForegroundWindow(g);
    spotLeft_ = 6;
    spotTick();
    ShowWindow(spotHint_, SW_SHOWNOACTIVATE);
    SetTimer(window_, kTimerSpot, 1000, nullptr);
}

void App::endSpot() {
    if (!spotLeft_) return;
    KillTimer(window_, kTimerSpot);
    spotLeft_ = 0;
    DestroyWindow(spotHint_);
    spotHint_ = nullptr;
    refresh();
}

void App::spotTick() {
    if (--spotLeft_ > 0) {
        SetWindowTextW(spotHint_, wide(fill(t(Str::spotHint), std::to_string(spotLeft_))).c_str());
        refresh();
        return;
    }
    spotLeft_ = 1;
    endSpot();
    HWND g = game();
    POINT p;
    RECT r{};
    bool ok = g && GetCursorPos(&p) && GetAncestor(WindowFromPoint(p), GA_ROOT) == g && ScreenToClient(g, &p) && GetClientRect(g, &r) && PtInRect(&r, p);
    if (ok) {
        newBackStep_.x = (p.x + 0.5) / r.right;
        newBackStep_.y = (p.y + 0.5) / r.bottom;
        testSound(true);
    }
    // Windows may refuse to give the front back, so at least show the window.
    SetWindowPos(window_, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetWindowPos(window_, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetForegroundWindow(window_);
    say(t(ok ? Str::spotOk : Str::spotBad));
}

void App::panic() {
    engine_->stopAll();
    stopRecording();
    listen_ = Listen::None;
    say(t(Str::panicT));
}

void App::listen(Listen target) {
    stopRecording();
    listen_ = listen_ == target ? Listen::None : target;
}

std::string App::ownerOf(Key key) const {
    const Profile& p = s_.profile();
    bool own = listen_ == Listen::Hotkey;
    if (s_.panicKey == key && listen_ != Listen::Panic) return t(Str::panic);
    if (p.mouse.hotkey == key && !(own && page_ == Page::Mouse)) return t(Str::mouse);
    if (p.afk.hotkey == key && !(own && page_ == Page::AntiAfk)) return t(Str::afk);
    if (p.background.hotkey == key && !(own && page_ == Page::Background)) return t(Str::back);
    for (const Macro& m : p.keyboard.macros)
        if (m.hotkey == key && !(own && page_ == Page::Keyboard && m.id == p.keyboard.current().id)) return m.name;
    return {};
}

void App::capture(Key key) {
    Listen target = listen_;
    if (target == Listen::Hotkey || target == Listen::Panic) {
        std::string owner = ownerOf(key);
        listen_ = Listen::None;
        if (!owner.empty()) {
            say(keyName(key) + " " + t(Str::taken) + " " + owner);
            event({});
            return;
        }
        if (target == Listen::Panic) s_.panicKey = key;
        else if (page_ == Page::Mouse) profile().mouse.hotkey = key;
        else if (page_ == Page::AntiAfk) profile().afk.hotkey = key;
        else if (page_ == Page::Background) profile().background.hotkey = key;
        else macro().hotkey = key;
        applySettings();
        touched();
    }
    listen_ = Listen::None;
    if (target == Listen::Hold) profile().background.holdKey = key, touched();
    if (target == Listen::Insert) insert_.key = key;
    if (target == Listen::Edit) edit_.key = key;
    if (target == Listen::Step) (page_ == Page::Background ? newBackStep_ : newStep_).key = key;
    event({});
}

void App::startRecording() {
    engine_->stopAll();
    listen_ = Listen::None;
    ui_.clearFocus();
    recording_ = true;
    recorded_ = false;  // the old actions stay until the first new one arrives
}

void App::stopRecording() {
    if (!recording_) return;
    recording_ = false;
    if (!recorded_) return;
    // Release what was still held, so the macro never leaves a key down.
    auto& list = macro().actions;
    std::vector<Key> down;
    for (const Action& a : list) {
        down.erase(std::remove(down.begin(), down.end(), a.key), down.end());
        if (!a.up) down.push_back(a.key);
    }
    for (Key k : down) list.push_back({k, true, 0});
    selectAction(0);
    touched();
}

void App::record(Key key, bool up) {
    auto& list = macro().actions;
    double t = nowMs();
    if (!recorded_) list.clear();
    else if (!list.empty()) list.back().delay = clampTo(static_cast<int>(t - lastRecord_ + 0.5), 0, 600000);
    recorded_ = true;
    lastRecord_ = t;
    if (list.size() < 5000) list.push_back({key, up, 0});
    action_ = static_cast<int>(list.size()) - 1;
    ui_.scrollTo(makeId("actions"), 1e6f);
    touched();
    event({});
}

void App::selectAction(int i) {
    const auto& list = macro().actions;
    action_ = clampTo(i, 0, std::max(0, static_cast<int>(list.size()) - 1));
    if (list.empty()) return;
    const Action& a = list[static_cast<size_t>(action_)];
    edit_.delay = a.delay;
    edit_.mouse = a.key.type == Key::Mouse;
    if (edit_.mouse) edit_.button = a.key.code;
    else edit_.key = a.key;
}

void App::ask(Job job, int index, const std::string& name) {
    stopRecording();
    job_ = job;
    jobIndex_ = index;
    name_ = name;
    bool remove = job == Job::DeleteProfile || job == Job::DeleteMacro;
    dialog_ = remove ? Dialog::Delete : Dialog::Name;
    ui_.clearFocus();
    if (!remove) ui_.focusField(makeId("name"));
}

void App::finishName() {
    size_t a = name_.find_first_not_of(' ');
    if (a == std::string::npos) return;
    std::string name = name_.substr(a, name_.find_last_not_of(' ') - a + 1);
    dialog_ = Dialog::None;
    switch (job_) {
        case Job::NewProfile: s_.profiles.push_back(emptyProfile(name)); break;
        case Job::RenameProfile: s_.profiles[static_cast<size_t>(jobIndex_)].name = name; break;
        case Job::NewMacro: {
            Macro m;
            m.name = name;
            profile().keyboard.add(m);
            selectAction(0);
            break;
        }
        case Job::RenameMacro: macro().name = name; break;
        default: break;
    }
    touched();
}

void App::finishDelete() {
    dialog_ = Dialog::None;
    if (job_ == Job::DeleteMacro) {
        auto& list = profile().keyboard.macros;
        int id = macro().id;
        if (engine_->status(Tool::Keyboard).macroId == id) engine_->stop(Tool::Keyboard);
        list.erase(std::remove_if(list.begin(), list.end(), [id](const Macro& m) { return m.id == id; }), list.end());
        profile().keyboard.selected = 0;
        selectAction(0);
    } else if (s_.profiles.size() > 1) {
        int i = jobIndex_, active = s_.active;
        if (i == active) engine_->stopAll();
        s_.profiles.erase(s_.profiles.begin() + i);
        s_.active = i < active ? active - 1 : i == active ? 0 : active;
        selectAction(0);
    }
    applySettings();
    touched();
}

void App::useProfile(int i) {
    engine_->stopAll();
    s_.active = i;
    tryAsk_ = false;
    selectAction(0);
    applySettings();
    touched();
    say(t(Str::usedT) + " " + profile().name);
}

void App::exportProfile(const Profile& p) {
    std::wstring path;
    if (pickFile(true, p.name, path)) say(t(writeFile(path, profileToText(p)) ? Str::expT : Str::expBad));
}

void App::exportMacro() {
    std::wstring path;
    if (pickFile(true, macro().name, path)) say(t(writeFile(path, macroToText(macro())) ? Str::expT : Str::expBad));
}

void App::importProfile() {
    std::wstring path;
    std::string text;
    Profile p;
    if (!pickFile(false, "", path)) return;
    bool ok = readFile(path, text) && profileFromText(text, p);
    if (ok) {
        s_.profiles.push_back(std::move(p));
        touched();
    }
    say(t(ok ? Str::impT : Str::impBad));
}

void App::importMacro() {
    std::wstring path;
    std::string text;
    Macro m;
    if (!pickFile(false, "", path)) return;
    bool ok = readFile(path, text) && macroFromText(text, m);
    if (ok) {
        listen_ = Listen::None;
        if (m.hotkey && !ownerOf(m.hotkey).empty()) m.hotkey = {};  // the key is taken here
        profile().keyboard.add(std::move(m));
        selectAction(0);
        touched();
    }
    say(t(ok ? Str::impT : Str::impBad));
}

}  // namespace mf
