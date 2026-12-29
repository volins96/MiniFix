// SPDX-License-Identifier: GPL-3.0-only
// Harvests and replants a field in Minecraft: which key goes down or up when.
#pragma once
#include <vector>

#include "model.h"

namespace mf {

struct FieldEvent {
    double ms;     // since the start
    Key key;
    bool down;
    int block;     // the block being worked on, from 1
};

// The player starts on the bottom left block, looks straight down and holds the
// seeds in slot 1. The way goes up the first column, one block to the right,
// down the second column and so on.
std::vector<FieldEvent> fieldPlan(int columns, int rows, Key sneak);

constexpr int kSeedsPerSlot = 64;
inline int fieldSlots(int columns, int rows) { return (columns * rows + kSeedsPerSlot - 1) / kSeedsPerSlot; }

}  // namespace mf
