// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>

#include "runner.h"

namespace mf {
namespace {

constexpr double kMoveEveryMs = 10;
constexpr int kMovePixels = 3;

class AntiAfk final : public Runner {
public:
    AntiAfk(const AfkConfig& c, const WindowLock& lock) : Runner(lock), c_(c) {}
    ~AntiAfk() override { stop(); }

private:
    double limitSeconds() const { return c_.minutes * 60.0; }
    bool timeIsUp() const { return c_.loop == LoopMode::Duration && activeSeconds() >= limitSeconds(); }

    // Like wait(), but ends early when the chosen duration is over.
    void pause(double seconds) {
        if (c_.loop == LoopMode::Duration) seconds = std::min(seconds, std::max(0.0, limitSeconds() - activeSeconds()));
        wait(seconds * 1000);
    }

    void run(const Step& s) {
        switch (s.type) {
            case StepType::Click:
                while (!mouseMayClick() && wait(50)) {}
                [[fallthrough]];
            case StepType::HoldKey:
                press(s.key);
                pause(s.seconds);
                release(s.key);
                break;
            case StepType::Move: {
                int dx = s.dir == Direction::Left ? -kMovePixels : s.dir == Direction::Right ? kMovePixels : 0;
                int dy = s.dir == Direction::Up ? -kMovePixels : s.dir == Direction::Down ? kMovePixels : 0;
                double t = now();
                int n = static_cast<int>(s.seconds * 1000 / kMoveEveryMs + 0.5);
                for (int i = 0; i < n && !interrupted() && !timeIsUp(); ++i) {
                    moveMouse(dx, dy);
                    waitUntil(t += kMoveEveryMs);
                }
                break;
            }
            case StepType::Wait: pause(s.seconds); break;
        }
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

    AfkConfig c_;
    long long loop_ = 0;
};

}  // namespace

std::unique_ptr<Runner> makeAntiAfk(const AfkConfig& c, const WindowLock& lock) {
    return std::make_unique<AntiAfk>(c, lock);
}

}  // namespace mf
