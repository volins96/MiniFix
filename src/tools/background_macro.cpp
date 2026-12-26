// SPDX-License-Identifier: GPL-3.0-only
// Clicks and presses keys in a game that is not in front, while the user plays
// another one. It pauses while the user is in that game.
#include "../platform/window_input.h"
#include "step_loop.h"

namespace mf {
namespace {

constexpr double kSettleMs = 3000;  // the main game has to be in front this long before a trial

class BackgroundMacro : public StepLoop {
public:
    BackgroundMacro(const BackgroundConfig& c, HWND game) : StepLoop(c, {}), game_(game), input_(game) {}
    ~BackgroundMacro() override { stop(); }

protected:
    void hold(const Step& s, double seconds) {
        if (!wait(0)) return;
        if (!input_.press(s.key, s.x, s.y)) {
            setHint(IsWindow(game_) ? Hint::GameBlocked : Hint::GameClosed);
            requestStop();
            return;
        }
        pause(seconds);
        input_.release(s.key);
    }

    void run(const Step& s) override {
        if (s.type == StepType::Wait) pause(s.seconds);
        else if (s.type != StepType::Move) hold(s, s.seconds);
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

    void releaseAll() override { input_.releaseAll(); }

    WindowInput input_;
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
        const Step* s = first_.type == StepType::Wait ? nullptr : &first_;
        if (!s) return false;
        for (double since = now(); now() - since < kSettleMs;) {
            if (!wait(50)) return true;
            DWORD pid = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            if (!pid || pid == GetCurrentProcessId()) since = now();
        }
        while (count() < kTryCount) {
            hold(*s, std::min(s->seconds, 0.5));
            if (interrupted()) return true;
            setCount(count() + 1);
            if (!wait(400)) return true;
        }
        setHint(Hint::TryDone);
        return false;
    }

    Step first_;
};

}  // namespace

std::unique_ptr<Runner> makeBackgroundMacro(const BackgroundConfig& c, HWND game, bool trial) {
    if (trial) return std::make_unique<BackgroundTrial>(c, game);
    return std::make_unique<BackgroundMacro>(c, game);
}

}  // namespace mf
