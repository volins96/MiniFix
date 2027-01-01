// SPDX-License-Identifier: GPL-3.0-only
// A running tool. Each one works on its own thread that sleeps between
// actions and only exists while the tool is on, so idle tools cost nothing.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <thread>

#include "../core/field.h"
#include "../core/model.h"
#include "../platform/output.h"
#include "../platform/win.h"

namespace mf {

enum class RunState { Off, Waiting, Running };

// Why the background macro waits or has stopped.
enum class Hint { None, GameFront, GameMinimized, GameMenu, GameClosed, GameBlocked, TryDone, FieldDone, FieldNoPlace, FieldLook, FieldOutside, FieldStuck };
constexpr int kTryCount = 10;  // clicks or keys of one trial

class Runner {
public:
    explicit Runner(WindowLock lock);
    virtual ~Runner();  // derived classes must call stop() in their destructor
    Runner(const Runner&) = delete;
    Runner& operator=(const Runner&) = delete;

    // `changed` is called from the runner thread when the state changes.
    void start(std::function<void()> changed);
    void requestStop();
    void stop();  // waits until every key is released

    RunState state() const { return state_; }
    long long count() const { return count_; }       // clicks or loops
    Hint hint() const { return hint_; }
    double activeSeconds() const { return activeMs_ / 1000.0; }

protected:
    // One click, one loop... Return false when the work is finished. When
    // interrupted() is true, return at once; the step is repeated later.
    virtual bool step() = 0;

    bool interrupted() const { return broken_; }
    void press(Key key);
    void release(Key key);
    void moveMouse(int dx, int dy);
    // Waits until a moment on the clock of now(). False when interrupted.
    bool waitUntil(double timeMs);
    bool wait(double ms) { return waitUntil(now() + ms); }
    double now() const;
    // False when the mouse is over a window that must not be clicked.
    bool mouseMayClick();
    void setCount(long long n) { count_ = n; }
    void setHint(Hint h) { hint_ = h; }
    void notify() { if (changed_) changed_(); }  // the hint is worth telling the user

    // May the tool work now? Asked before everything it sends.
    virtual bool allowed();
    virtual void releaseAll() { out_.releaseAll(); }

private:
    void threadMain();
    void setState(RunState s);
    void sleep(double ms);
    void account();

    WindowLock lock_;
    std::function<void()> changed_;
    Output out_;
    std::thread thread_;
    HANDLE stopEvent_, timer_;
    double frequency_;
    bool broken_ = false;
    HWND lastFront_ = nullptr;
    bool lastAllowed_ = false;
    HWND lastUnder_ = nullptr;
    bool lastUnderOk_ = false;
    double lastTick_ = 0;
    std::atomic<bool> stop_{false};
    std::atomic<RunState> state_{RunState::Off};
    std::atomic<Hint> hint_{Hint::None};
    std::atomic<long long> count_{0};
    std::atomic<double> activeMs_{0};
};

std::unique_ptr<Runner> makeMouseMacro(const MouseConfig& c, const WindowLock& lock);
std::unique_ptr<Runner> makeKeyboardMacro(const Macro& m, const WindowLock& lock);
std::unique_ptr<Runner> makeAntiAfk(const AfkConfig& c, const WindowLock& lock);
// `trial`: only send the first click or key kTryCount times.
// `progress`: where a field stands; it has to live longer than the runner.
std::unique_ptr<Runner> makeBackgroundMacro(const BackgroundConfig& c, HWND game, bool trial, FieldProgress& progress);

}  // namespace mf
