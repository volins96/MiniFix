// SPDX-License-Identifier: GPL-3.0-only
// Clicks and presses keys in a game that is not in front, while the user plays
// another one. It pauses while the user is in that game.
#include "../core/field.h"
#include "../platform/window_input.h"
#include "step_loop.h"

namespace mf {
namespace {

constexpr double kLeaveMs = 300;   // a game that has just lost the focus may still let go of its keys
constexpr double kSettleMs = 3000;  // the main game has to be in front this long before a trial
constexpr double kTryLongest = 3;  // seconds; a trial holds and waits like the step, but not longer

class BackgroundMacro : public StepLoop {
public:
    BackgroundMacro(const BackgroundConfig& c, HWND game) : StepLoop(c, {}), game_(game), input_(game) {}
    ~BackgroundMacro() override { stop(); }

protected:
    bool press(Key key, double x, double y) {
        if (input_.press(key, x, y)) return true;
        setHint(IsWindow(game_) ? Hint::GameBlocked : Hint::GameClosed);
        requestStop();
        return false;
    }
    void release(Key key) { input_.release(key); }

    void hold(const Step& s, double seconds) {
        if (!wait(0) || !press(s.key, s.x, s.y)) return;
        pause(seconds);
        release(s.key);
    }

    void run(const Step& s) override {
        if (s.type == StepType::Wait) return pause(s.seconds);
        if (s.type == StepType::Move) return;
        hold(s, s.seconds);
        if (!interrupted() && s.after > 0) pause(s.after);
    }

    bool step() override {
        if (!settled()) return true;
        return StepLoop::step();
    }

    bool settled() {
        if (left_ && !wait(kLeaveMs)) return false;
        left_ = false;
        return true;
    }

    const HWND game_;

private:
    bool allowed() override {
        if (!IsWindow(game_)) {
            setHint(Hint::GameClosed);
            requestStop();
            return false;
        }
        Hint h = Hint::None;
        if (IsIconic(game_) || !IsWindowVisible(game_)) {
            h = Hint::GameMinimized;
        } else if (HWND front = GetForegroundWindow()) {
            if (front == game_ || GetAncestor(front, GA_ROOTOWNER) == game_) h = Hint::GameFront;
        } else if (hint() == Hint::GameFront) {
            h = Hint::GameFront;  // a switch is in progress
        }
        setHint(h);
        return h == Hint::None;
    }

    void releaseAll() override {
        input_.releaseAll();
        left_ = true;
    }

    WindowInput input_;
    bool left_ = true;  // the user may have been in that game just now
};

// The "Try" button: sends the first click or key a few times, so that the user
// can see whether the game accepts it.
class BackgroundTrial final : public BackgroundMacro {
public:
    BackgroundTrial(const BackgroundConfig& c, HWND game) : BackgroundMacro(c, game) {
        if (const Step* s = c.firstAction()) first_ = *s;
    }
    ~BackgroundTrial() override { stop(); }

private:
    bool step() override {
        if (first_.type == StepType::Wait) return false;
        for (double since = now(); now() - since < kSettleMs;) {
            if (!wait(50)) return true;
            DWORD pid = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            if (!pid || pid == GetCurrentProcessId()) since = now();
        }
        while (count() < kTryCount) {
            hold(first_, std::min(first_.seconds, kTryLongest));
            if (interrupted()) return true;
            setCount(count() + 1);
            if (!wait(std::clamp(first_.after, 0.4, kTryLongest) * 1000)) return true;
        }
        setHint(Hint::TryDone);
        return false;
    }

    Step first_;  // Wait if there is none
};

// Harvests and replants a field once. It only knows the time, so it cannot go on
// after an interruption: the player may stand anywhere by then.
class FieldRun final : public BackgroundMacro {
public:
    FieldRun(const BackgroundConfig& c, HWND game) : BackgroundMacro(c, game), plan_(fieldPlan(c.columns, c.rows, c.sneak)) {}
    ~FieldRun() override { stop(); }

private:
    bool step() override {
        if (!settled()) return true;
        double start = now();
        for (const FieldEvent& e : plan_) {
            if (!waitUntil(start + e.ms)) {
                if (hint() == Hint::GameFront || hint() == Hint::GameMinimized) setHint(Hint::FieldLeft);
                requestStop();
                return true;
            }
            setCount(e.block);
            if (!e.down) release(e.key);
            else if (!press(e.key, 0.5, 0.5)) return true;
        }
        setHint(Hint::FieldDone);
        return false;
    }

    const std::vector<FieldEvent> plan_;
};

}  // namespace

std::unique_ptr<Runner> makeBackgroundMacro(const BackgroundConfig& c, HWND game, bool trial) {
    if (c.field) return std::make_unique<FieldRun>(c, game);
    if (trial) return std::make_unique<BackgroundTrial>(c, game);
    return std::make_unique<BackgroundMacro>(c, game);
}

}  // namespace mf
