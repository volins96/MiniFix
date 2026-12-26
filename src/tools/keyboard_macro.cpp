// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>

#include "runner.h"

namespace mf {
namespace {

// Shortest time a repeating macro takes, so "No delay" cannot flood Windows.
constexpr double kMinLoopMs = 10;

class KeyboardMacro final : public Runner {
public:
    KeyboardMacro(const Macro& m, const WindowLock& lock) : Runner(lock), m_(m) {}
    ~KeyboardMacro() override { stop(); }

private:
    bool step() override {
        setCount(loop_ + 1);
        double start = now(), t = start;
        for (const Action& a : m_.actions) {
            bool click = a.key.type == Key::Mouse && !a.up;
            while (click && !mouseMayClick() && wait(50)) {}
            if (a.up) release(a.key);
            else press(a.key);
            // Keep the recorded rhythm, but never less than 1 ms between actions.
            t = std::max(t + m_.delayOf(a), now() + 1);
            if (!waitUntil(t)) return true;
        }
        ++loop_;
        if (m_.mode == RunMode::Once || (m_.mode == RunMode::Times && loop_ >= m_.times)) return false;
        waitUntil(start + kMinLoopMs);
        return true;
    }

    Macro m_;
    long long loop_ = 0;
};

}  // namespace

std::unique_ptr<Runner> makeKeyboardMacro(const Macro& m, const WindowLock& lock) {
    return std::make_unique<KeyboardMacro>(m, lock);
}

}  // namespace mf
