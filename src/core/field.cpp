// SPDX-License-Identifier: GPL-3.0-only
#include "field.h"

#include <algorithm>
#include <cmath>

namespace mf {
namespace {

constexpr uint16_t kForward = 0x11, kBack = 0x1F, kRight = 0x20, kSlot1 = 0x02;

// The player sneaks: slow enough to do both clicks on every block without
// stopping, and it stops within a few centimetres. Each tick (50 ms) adds
// 0.1 * 0.98 * 0.3 blocks to the speed and leaves 54.6 % of it.
constexpr double kTickMs = 50;
constexpr double kTickBlocks = 0.1 * 0.98 * 0.3 / (1 - 0.546);  // the way in one tick
constexpr double kCutoff = 0.0036;  // the game stops the player when the speed falls below 0.003
constexpr double kBlockMs = kTickMs / kTickBlocks;
constexpr double kLagMs = 60;      // so much later than at full speed from the start
constexpr double kTapMs = 50;
constexpr double kPlantMs = 150;   // from the harvest to the planting click
constexpr double kSlotMs = 350;    // from the harvest to the change of the slot
constexpr double kWorkMs = 400;    // all of it
constexpr double kSettleMs = 250;  // until the player stands still

}  // namespace

std::vector<FieldEvent> fieldPlan(int columns, int rows, Key sneak) {
    std::vector<FieldEvent> plan;
    int block = 1;
    const int blocks = columns * rows;
    auto tap = [&](double t, Key key) {
        plan.push_back({t, key, true, block});
        plan.push_back({t + kTapMs, key, false, block});
    };
    auto work = [&](double t) {
        tap(t, mouseKey(MouseLeft));
        tap(t + kPlantMs, mouseKey(MouseRight));
        if (block % kSeedsPerSlot == 0 && block < blocks) tap(t + kSlotMs, keyboardKey(static_cast<uint16_t>(kSlot1 + block / kSeedsPerSlot)));
        ++block;
    };
    // Works on the block under the player, walks `n` blocks and works on those in between.
    // Returns the length of the walk.
    double t = 300;
    auto walk = [&](uint16_t key, int n, double length, int column) {
        // A key that arrives close to a tick can miss it and make a walk one tick
        // longer or shorter. Every column begins at another moment within a tick, so
        // this happens to a few walks at most and does not add up.
        double moment = std::fmod(column * 0.618034, 1) * kTickMs;
        t += std::fmod(moment - std::fmod(t, kTickMs) + kTickMs, kTickMs);
        work(t);
        if (n == 0) return 0.0;
        // The game counts a walk in whole ticks. Holding the key for whole ticks makes
        // every walk equally long, whenever it begins.
        double ticks = std::round((length + kCutoff) / kTickBlocks);
        t += kWorkMs;
        plan.push_back({t, keyboardKey(key), true, block});
        for (int i = 1; i < n; ++i) work(t + i * kBlockMs + kLagMs - kPlantMs / 2);
        t += ticks * kTickMs;
        plan.push_back({t, keyboardKey(key), false, block});
        t += kSettleMs;
        return ticks * kTickBlocks - kCutoff;
    };

    plan.push_back({0, sneak, true, block});
    tap(0, keyboardKey(kSlot1));
    double x = 0;  // from the first column; the next step to the right corrects the error so far
    for (int c = 0; c < columns; ++c) {
        if (rows > 1) walk(c % 2 ? kBack : kForward, rows - 1, rows - 1, c);
        x += walk(kRight, c + 1 < columns ? 1 : 0, c + 1 - x, c);
    }
    t += kWorkMs;
    plan.push_back({t, sneak, false, blocks});
    std::stable_sort(plan.begin(), plan.end(), [](const FieldEvent& a, const FieldEvent& b) { return a.ms < b.ms; });
    return plan;
}

}  // namespace mf
