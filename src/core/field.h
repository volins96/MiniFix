// SPDX-License-Identifier: GPL-3.0-only
// Harvests and replants a field in Minecraft at walking speed, or does only a part
// of that. The game tells
// where the player is (F3 + C), so the way is corrected again and again.
#pragma once
#include <vector>

#include "model.h"

namespace mf {

constexpr int kSeedsPerSlot = 64;
// The slots that are used, one after another and then from the first one again: what
// is harvested fills them. `most` is how many the user has set aside for seeds.
int fieldSlots(int columns, int rows, int most);
double fieldSeconds(int columns, int rows, FieldWork work = FieldWork::Both);  // about

// The lines the player walks along, from the left, counted in columns.
int fieldLanes(int columns, int rows, FieldWork work);
double fieldLane(int lane, int columns, int rows, FieldWork work);

struct FieldPlace {
    double x = 0, z = 0;
    double yaw = 0, pitch = 0;
    double y = 0;
    std::string world;
};

// Reads "/execute in minecraft:overworld run tp @s 1.50 64.00 -3.50 180.00 90.00".
bool parsePlace(const std::string& text, FieldPlace& place);

// Where the work stands. The caller keeps it, so that a stopped field can go on.
struct FieldProgress {
    int columns = 0, rows = 0;  // 0: nothing has been started
    FieldWork work = FieldWork::Both;
    double x = 0, z = 0;        // the middle of the first block
    double y = 0;
    std::string world;
    int face = 0;               // quarter turns
    int next = 0;               // the first block of the way that is not done
    int total = 0;              // blocks of the way; picking up needs fewer than the field has
    bool sameField = false;     // picking up begins where the field before began, wherever the player stands
    // How the player walks, measured once: blocks per tick, and the moment within a tick
    // at which keys arrive in time.
    double forward = 0, other = 0, moment = 0;
    bool begun = false;         // since the user started the work

    int shown() const { return total ? static_cast<int>(static_cast<long long>(next) * columns * rows / total) : 0; }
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
    // Clicks from this time on may not have reached the game, because the user was just
    // going to its window or leaving it. Asking takes the answer back.
    virtual double doubtSince() { return 1e18; }
    virtual void progress(int block) = 0;
};

enum class FieldEnd { Done, Interrupted, NoPlace, Look, Outside, Stuck };

// Starts a new field where the player stands, or goes on with the old one when the
// player is inside it and not on its first block. Picking up may follow at once on
// another kind of work, from the place where that ended. `again`: the
// user has not started it anew since the last call, so no other field begins. A player
// who has been teleported is outside the old one.
FieldEnd workField(FieldGame& game, int columns, int rows, FieldProgress& progress, FieldWork work = FieldWork::Both, int seedSlots = 4, bool again = false);

}  // namespace mf
