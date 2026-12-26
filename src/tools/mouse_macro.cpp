// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <random>

#include "runner.h"

namespace mf {
namespace {

class MouseMacro final : public Runner {
public:
    MouseMacro(const MouseConfig& c, const WindowLock& lock) : Runner(lock), c_(c), random_(std::random_device{}()) {}
    ~MouseMacro() override { stop(); }

private:
    bool step() override {
        Key button = mouseKey(c_.button);
        if (!mouseMayClick()) {
            wait(50);
            return true;
        }
        if (c_.holdButton) {
            press(button);
            while (wait(1000)) {}
            return true;
        }

        double period = c_.periodMs(), held = c_.heldMs();
        if (c_.manual && c_.random) {
            // Between 75 % and 125 % of the chosen speed, never faster than the limit.
            double f = std::uniform_real_distribution<double>(0.75, 1.25)(random_);
            f = std::max(f, 1000.0 / kMaxCps / period);
            period *= f;
            held *= f;
        }
        // Follow a fixed schedule so that small delays do not add up. After a
        // long delay start again instead of sending the missed clicks at once.
        double t = now();
        if (next_ < t - period || next_ > t + period) next_ = t;
        double start = next_;
        next_ += period;

        press(button);
        waitUntil(start + held);
        release(button);
        if (interrupted()) return true;
        setCount(++clicks_);
        if (c_.manual && c_.limited && clicks_ >= c_.limit) return false;
        waitUntil(next_);
        return true;
    }

    MouseConfig c_;
    std::mt19937 random_;
    double next_ = 0;
    long long clicks_ = 0;
};

}  // namespace

std::unique_ptr<Runner> makeMouseMacro(const MouseConfig& c, const WindowLock& lock) {
    return std::make_unique<MouseMacro>(c, lock);
}

}  // namespace mf
