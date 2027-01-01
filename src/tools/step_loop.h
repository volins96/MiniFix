// SPDX-License-Identifier: GPL-3.0-only
// Repeats a list of steps by count, by time or without a limit.
#pragma once
#include <algorithm>

#include "runner.h"

namespace mf {

constexpr double kMoveEveryMs = 10;
constexpr int kMovePixels = 3;
inline int moveX(Direction d) { return d == Direction::Left ? -kMovePixels : d == Direction::Right ? kMovePixels : 0; }
inline int moveY(Direction d) { return d == Direction::Up ? -kMovePixels : d == Direction::Down ? kMovePixels : 0; }

class StepLoop : public Runner {
public:
    StepLoop(const AfkConfig& c, const WindowLock& lock) : Runner(lock), c_(c) {}

protected:
    virtual void run(const Step& s) = 0;

    bool timeIsUp() const { return c_.loop == LoopMode::Duration && activeSeconds() >= limitSeconds(); }

    // Like wait(), but ends early when the chosen duration is over.
    void pause(double seconds) {
        if (c_.loop == LoopMode::Duration) seconds = std::min(seconds, std::max(0.0, limitSeconds() - activeSeconds()));
        wait(seconds * 1000);
    }

    bool step() override {
        setCount(loop_ + 1);
        for (const Step& s : c_.steps) {
            if (timeIsUp()) return false;
            run(s);
            if (interrupted()) return true;
        }
        ++loop_;
        if (timeIsUp() || (c_.loop == LoopMode::Count && loop_ >= c_.count)) return false;
        pause(c_.gap);
        // The loop is complete even when the pause after it was interrupted.
        return !timeIsUp();
    }

    const AfkConfig c_;

private:
    double limitSeconds() const { return c_.minutes * 60.0; }
    long long loop_ = 0;
};

}  // namespace mf
