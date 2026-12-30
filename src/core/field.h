// SPDX-License-Identifier: GPL-3.0-only
// Harvests and replants a field in Minecraft at walking speed, or does only a part
// of that. The game tells
// where the player is (F3 + C), so the way is corrected again and again.
#pragma once
#include <vector>

#include "model.h"

namespace mf {

constexpr int kSeedsPerSlot = 64;
// Harvesting gives back more seeds than planting needs, so these are refilled
// before their turn comes again.
constexpr int kMostSeedSlots = 4;
int fieldSlots(int columns, int rows);
double fieldSeconds(int columns, int rows);  // about

struct FieldPlace {
    double x = 0, z = 0;
    double yaw = 0, pitch = 0;
};

// Reads "/execute in minecraft:overworld run tp @s 1.50 64.00 -3.50 180.00 90.00".
bool parsePlace(const std::string& text, FieldPlace& place);

// Where the work stands. The caller keeps it, so that a stopped field can go on.
struct FieldProgress {
    int columns = 0, rows = 0;  // 0: nothing has been started
    FieldWork work = FieldWork::Both;
    double x = 0, z = 0;        // the middle of the first block
    int face = 0;               // quarter turns
    int next = 0;               // the first block that is not done
    // How the player walks, measured once: blocks per tick, and the moment within a tick
    // at which keys arrive in time.
    double forward = 0, other = 0, moment = 0;
};

// What the field needs from the game. Everything returns false when interrupted.
class FieldGame {
public:
    virtual ~FieldGame() = default;
    virtual double now() = 0;  // ms
    virtual bool waitUntil(double ms) = 0;
    virtual bool key(Key key, bool down) = 0;
    virtual bool place(FieldPlace& place, bool& known) = 0;
    // Once after the game has let go of its keys: the user left its window, or
    // pressed Esc in it, so that a menu may be open now.
    enum class Lost { No, Left, Menu };
    virtual Lost lostKeys() = 0;
    virtual void progress(int block) = 0;
};

enum class FieldEnd { Done, Interrupted, NoPlace, Look, Outside, Stuck };

// Starts a new field where the player stands, or goes on with the old one when the
// player is inside it and not on its first block.
FieldEnd workField(FieldGame& game, int columns, int rows, FieldProgress& progress, FieldWork work = FieldWork::Both);

}  // namespace mf
