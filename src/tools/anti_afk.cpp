// SPDX-License-Identifier: GPL-3.0-only
#include "step_loop.h"

namespace mf {
namespace {

class AntiAfk final : public StepLoop {
public:
    using StepLoop::StepLoop;
    ~AntiAfk() override { stop(); }

private:
    void run(const Step& s) override {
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
                double t = now();
                int n = static_cast<int>(s.seconds * 1000 / kMoveEveryMs + 0.5);
                for (int i = 0; i < n && !interrupted() && !timeIsUp(); ++i) {
                    moveMouse(moveX(s.dir), moveY(s.dir));
                    waitUntil(t += kMoveEveryMs);
                }
                break;
            }
            case StepType::Wait: pause(s.seconds); break;
        }
    }
};

}  // namespace

std::unique_ptr<Runner> makeAntiAfk(const AfkConfig& c, const WindowLock& lock) {
    return std::make_unique<AntiAfk>(c, lock);
}

}  // namespace mf
