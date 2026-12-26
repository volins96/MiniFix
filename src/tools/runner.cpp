// SPDX-License-Identifier: GPL-3.0-only
#include "runner.h"

#include <algorithm>

#include "../platform/windows_list.h"

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

namespace mf {

// How often a long wait looks whether the user has switched to another window.
constexpr double kGuardMs = 50;

Runner::Runner(WindowLock lock) : lock_(std::move(lock)) {
    stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    timer_ = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer_) timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    frequency_ = static_cast<double>(f.QuadPart) / 1000.0;
}

Runner::~Runner() {
    stop();
    CloseHandle(timer_);
    CloseHandle(stopEvent_);
}

void Runner::start(std::function<void()> changed) {
    changed_ = std::move(changed);
    state_ = RunState::Waiting;
    thread_ = std::thread([this] { threadMain(); });
}

void Runner::requestStop() {
    stop_ = true;
    SetEvent(stopEvent_);
}

void Runner::stop() {
    requestStop();
    if (thread_.joinable()) thread_.join();
}

double Runner::now() const {
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return static_cast<double>(c.QuadPart) / frequency_;
}

void Runner::setState(RunState s) {
    if (state_.exchange(s) != s && changed_) changed_();
}

// May input be sent to the window that is in front now?
bool Runner::allowed() {
    HWND front = GetForegroundWindow();
    if (!front || front == lastFront_) return lastAllowed_;  // null: a switch is in progress
    lastFront_ = front;
    DWORD pid = 0;
    GetWindowThreadProcessId(front, &pid);
    if (pid == GetCurrentProcessId()) lastAllowed_ = false;
    else lastAllowed_ = !lock_.on || sameExe(exeOfWindow(front), lock_.exe);
    return lastAllowed_;
}

bool Runner::mouseMayClick() {
    POINT p;
    if (!GetCursorPos(&p)) return true;
    HWND under = WindowFromPoint(p);
    under = under ? GetAncestor(under, GA_ROOT) : nullptr;
    if (!under || under == lastFront_) return true;
    if (under == lastUnder_) return lastUnderOk_;
    lastUnder_ = under;
    DWORD pid = 0;
    GetWindowThreadProcessId(under, &pid);
    lastUnderOk_ = pid != GetCurrentProcessId() && (!lock_.on || sameExe(exeOfWindow(under), lock_.exe));
    return lastUnderOk_;
}

void Runner::sleep(double ms) {
    LARGE_INTEGER due;
    due.QuadPart = -static_cast<LONGLONG>(std::max(ms, 0.05) * 10000.0);
    HANDLE handles[] = {stopEvent_, timer_};
    if (timer_ && SetWaitableTimer(timer_, &due, 0, nullptr, nullptr, FALSE))
        WaitForMultipleObjects(2, handles, FALSE, INFINITE);
    else
        WaitForSingleObject(stopEvent_, static_cast<DWORD>(ms) + 1);
}

void Runner::account() {
    double t = now();
    activeMs_ = activeMs_ + (t - lastTick_);
    lastTick_ = t;
}

bool Runner::waitUntil(double timeMs) {
    for (;;) {
        if (broken_ || stop_ || !allowed()) {
            broken_ = true;
            return false;
        }
        account();
        double left = timeMs - now();
        if (left <= 0) return true;
        sleep(std::min(left, kGuardMs));
    }
}

void Runner::press(Key key) {
    if (broken_ || stop_ || !allowed()) broken_ = true;
    else out_.press(key);
}

void Runner::release(Key key) {
    if (!broken_) out_.release(key);  // after an interruption everything is released anyway
}

void Runner::moveMouse(int dx, int dy) {
    if (broken_ || stop_ || !allowed()) broken_ = true;
    else out_.moveMouse(dx, dy);
}

void Runner::threadMain() {
    // Little work, but it has to be on time while a game uses the processor.
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    bool hasRun = false;
    while (!stop_) {
        if (!allowed()) {
            out_.releaseAll();
            if (hasRun && lock_.on && !lock_.resume) break;  // left the game: stay off
            setState(RunState::Waiting);
            sleep(kGuardMs * 2);
            continue;
        }
        if (!hasRun || broken_) lastTick_ = now();
        broken_ = false;
        hasRun = true;
        setState(RunState::Running);
        bool more = step();
        if (broken_) out_.releaseAll();
        else if (!more) break;
    }
    out_.releaseAll();
    setState(RunState::Off);
}

}  // namespace mf
