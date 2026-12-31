// SPDX-License-Identifier: GPL-3.0-only
#include "field.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace mf {
namespace {

constexpr uint16_t kForward = 0x11, kBack = 0x1F, kLeft = 0x1E, kRight = 0x20, kSlot1 = 0x02;

// The game moves the player 20 times a second. Each tick adds to the speed and
// leaves 54.6 % of it, so a key held for n ticks moves the player n * step blocks.
constexpr double kTickMs = 50, kDrag = 0.546;
constexpr double kWalk = 0.098 / (1 - kDrag);  // blocks for every tick without any effect
constexpr double kSlant = 0.7215;              // share of each key when two are down
constexpr double kStop = 0.003;                // the game stops the player below this speed

constexpr double kMostTurn = 1.5;    // degrees away from a straight line
constexpr double kLeastPitch = 87;   // degrees; 90 is straight down
constexpr int kSprintTicks = 12;     // two taps on W within this time make the player sprint
constexpr int kLegBlocks = 10;       // look at the place after at least so many blocks
constexpr double kNear = 0.25;       // blocks; close enough to the middle to begin
constexpr double kShortBefore = -1.2;  // blocks; a leg can begin so far before its first block
constexpr double kLost = 0.3;        // blocks; further away some clicks may have missed
constexpr int kFirstLook = 4;        // blocks; on the way the first look comes after so many
constexpr int kNextLook = 14;        // and the next ones after so many
constexpr double kStray = 0.7;       // blocks beside the planned way: the player is not walking as expected
constexpr double kLeaveMs = 100;     // a game that loses the focus lets go of its keys within this time
constexpr double kWatchMs = 25;      // how often to look whether the user has left the game
constexpr int kStandTicks = 6;
constexpr double kOtherHeight = 3;   // blocks
constexpr double kReach = 1.4;       // blocks; things on the ground come to a player who is this near on each side
constexpr double kSpill = 0.8;       // blocks; so far beside the field broken crops still lie
constexpr double kRadians = 3.14159265358979323846 / 180;

struct Spot {
    double across = 0, along = 0;  // columns and rows from the middle of the first block
};

struct Speed {
    double forward = kWalk, other = kWalk;
};

struct Event {
    int tick;
    Key key;
    bool down;
    int done;  // blocks finished with this event, or 0
};

double turnFrom(double yaw, int face) { return std::remainder(yaw - face * 90, 360); }

class Worker {
public:
    Worker(FieldGame& game, int columns, int rows, FieldProgress& p, FieldWork work, int seedSlots)
        : game_(game), columns_(columns), rows_(rows), work_(work), seedSlots_(seedSlots), lanes_(fieldLanes(columns, rows, work)), total_(lanes_ * rows), p_(p) {}

    FieldEnd run() {
        const FieldEnd end = work();
        if (end == FieldEnd::Interrupted && p_.next > 0) goBack(doubtful());
        return end;
    }

private:
    FieldEnd work() {
        FieldPlace at;
        if (!look(at)) return end_;
        if (!p_.begun && !goesOn(at) && !follows(at)) begin(at);
        p_.begun = true;
        if (!check(at)) return end_;
        // Measured before: a field that goes on does not need it again.
        if (p_.other > 0) speed_ = {p_.forward, p_.other}, moment_ = p_.moment;
        else if (!measureSpeed()) return end_;
        if (!takeSeeds()) return end_;

        int failed = 0, failedAt = -1;
        while (p_.next < total_) {
            const int first = p_.next;
            if (!goTo(target(first))) return end_;
            Leg leg = workLeg(first);
            // Nothing is wrong, the user only went to another window: walk on from right there.
            while (leg == Leg::KeysLost) {
                if (p_.next >= total_) return FieldEnd::Done;
                // Clicks in a menu would press its buttons: first see whether the player still walks.
                if (lost_ == FieldGame::Lost::Menu && !measureSpeed(true)) return end_;
                if (!takeSeeds() || (!onTheWay(p_.next) && !goTo(target(p_.next)))) return end_;
                leg = workLeg(p_.next);
            }
            if (leg == Leg::Ended) return end_;
            if (leg == Leg::Whole) {
                const Spot want = target(p_.next - 1);
                if (std::fabs(here_.across - want.across) < kLost && std::fabs(here_.along - want.along) < kLost) continue;
                // Something moved the player, or a key counted for another tick. Harvesting twice does no harm.
                goBack(legFirst_);
            }
            failed = failedAt == p_.next ? failed + 1 : 1;
            failedAt = p_.next;
            if (failed >= 5) return stop(FieldEnd::Stuck), end_;
            // The second time at one place: the player may walk at another speed now, or not at all.
            if (!goTo(target(p_.next)) || (failed > 1 && !measureSpeed(true)) || !takeSeeds()) return end_;
        }
        return FieldEnd::Done;
    }

    enum class Leg { Whole, KeysLost, Strayed, Ended };

    // The same numbers in another world, or far above or below, are another place.
    bool sameWorld(const FieldPlace& at) const { return at.world == p_.world && std::fabs(at.y - p_.y) < kOtherHeight; }

    bool goesOn(const FieldPlace& at) const {
        if (!sameWorld(at)) return false;
        if (p_.columns != columns_ || p_.rows != rows_ || p_.work != work_ || p_.next <= 0 || p_.next >= total_) return false;
        if (std::fabs(turnFrom(at.yaw, p_.face)) > 45) return false;
        Spot s = spot(at);
        if (std::fabs(s.across) < 0.5 && std::fabs(s.along) < 0.5) return false;  // on the first block: from the start
        return inside(s);
    }

    // What was broken disappears after five minutes, so there is no time to go back first.
    bool follows(const FieldPlace& at) {
        if (!sameWorld(at) || work_ != FieldWork::Collect || p_.columns != columns_ || p_.rows != rows_) return false;
        if (p_.work == FieldWork::Collect ? !p_.sameField || p_.next > 0 : p_.next == 0) return false;
        if (std::fabs(turnFrom(at.yaw, p_.face)) > 45 || !inside(spot(at))) return false;
        p_.work = work_;
        p_.next = 0;
        p_.total = total_;
        p_.sameField = true;
        return true;
    }

    void begin(const FieldPlace& at) {
        p_ = {};
        p_.columns = columns_;
        p_.rows = rows_;
        p_.work = work_;
        p_.total = total_;
        p_.x = std::floor(at.x) + 0.5;
        p_.z = std::floor(at.z) + 0.5;
        p_.y = at.y;
        p_.world = at.world;
        p_.face = static_cast<int>(std::lround(at.yaw / 90));
    }

    bool inside(const Spot& s, double room = 1) const { return s.across > -room - 0.5 && s.along > -room - 0.5 && s.across < columns_ + room - 0.5 && s.along < rows_ + room - 0.5; }

    // South is yaw 0 and +z, west is yaw 90 and -x.
    Spot spot(const FieldPlace& at) const {
        double a = p_.face * 90 * kRadians, dx = at.x - p_.x, dz = at.z - p_.z;
        return {-dx * std::cos(a) - dz * std::sin(a), -dx * std::sin(a) + dz * std::cos(a)};
    }

    // Up the first column, down the second and so on. A field of one row is one long way.
    Spot target(int block) const {
        int c = block / rows_, r = block % rows_;
        return {fieldLane(c, columns_, rows_, work_), static_cast<double>(c % 2 ? rows_ - 1 - r : r)};
    }

    bool stop(FieldEnd why) {
        end_ = why;
        if (why == FieldEnd::Stuck) p_.other = 0;  // measure again before any click
        return false;
    }

    bool look(FieldPlace& at) {
        bool known = false;
        if (!game_.place(at, known)) return stop(FieldEnd::Interrupted);
        return known || stop(FieldEnd::NoPlace);
    }

    bool check(const FieldPlace& at, double room = 1) {
        if (!sameWorld(at)) return stop(FieldEnd::Outside);
        turn_ = turnFrom(at.yaw, p_.face);
        if (std::fabs(turn_) > kMostTurn || at.pitch < kLeastPitch) return stop(FieldEnd::Look);
        here_ = spot(at);
        // Not quite straight down: the block in the middle of the screen lies a little ahead.
        here_.along += 1.2 * std::tan((90 - std::min(at.pitch, 90.0)) * kRadians);
        return inside(here_, room) || stop(FieldEnd::Outside);
    }

    bool update() {
        FieldPlace at;
        return look(at) && check(at, 6);  // it walked here itself and can go back
    }

    bool send(Key key, bool down) { return game_.key(key, down) || stop(FieldEnd::Interrupted); }
    bool wait(double ms) { return game_.waitUntil(game_.now() + ms) || stop(FieldEnd::Interrupted); }
    bool tap(Key key) { return send(key, true) && send(key, false) && wait(kTickMs * 2); }

    bool walk(uint16_t code, int ticks) {
        if (code == kForward) {
            if (!game_.waitUntil(lastForward_ + kSprintTicks * kTickMs)) return stop(FieldEnd::Interrupted);
            lastForward_ = game_.now();
        }
        Key key = keyboardKey(code);
        return send(key, true) && wait(ticks * kTickMs) && send(key, false);
    }

    // The first block is right under the player, so it stays done. With nothing done
    // the next start would take another place for the beginning of the field.
    void goBack(int block) { p_.next = std::max(block, std::min(p_.next, 1)); }

    // The slot for the next block.
    bool takeSeeds() {
        if (work_ != FieldWork::Both) return true;
        const int slot = p_.next / kSeedsPerSlot % fieldSlots(columns_, rows_, seedSlots_);
        if (slot == slot_) return true;
        slot_ = slot;
        return tap(keyboardKey(static_cast<uint16_t>(kSlot1 + slot)));
    }

    // Is the player at this block or shortly before it, so that a leg can begin without a step?
    bool onTheWay(int block) const {
        const Spot to = target(block);
        double beside = here_.across - to.across, past = here_.along - to.along;
        if (rows_ == 1) std::swap(beside, past);
        else if (block / rows_ % 2) past = -past;
        return std::fabs(beside) < kNear && past > kShortBefore && past < kNear;
    }

    // Like waitUntil(), but ends early when the game lets go of its keys.
    bool waitOnTheWay(double ms) {
        for (lost_ = FieldGame::Lost::No; lost_ == FieldGame::Lost::No;) {
            if (!game_.waitUntil(std::min(ms, game_.now() + kWatchMs))) return stop(FieldEnd::Interrupted);
            lost_ = game_.lostKeys();
            if (game_.now() >= ms) break;
        }
        return true;
    }

    // The player walked up to here before the keys were lost, so the blocks behind are done.
    // `tick` is how far the leg was, or -1.
    Leg keysLost(int sure, const std::vector<Spot>& way, int tick) {
        const int done = doubtful();
        int old = done;  // the blocks before this one got their clicks a while ago
        for (const Click& c : clicks_)
            if (c.time >= game_.now() - kTickMs * 2) old = std::min(old, c.block);
        if (breakOff(done, Leg::KeysLost) == Leg::Ended) return Leg::Ended;
        // Right where the plan had the player: so they were there for these clicks, too.
        if (tick >= 0 && work_ != FieldWork::Collect)
            for (int k = std::max(0, tick - 1); k <= tick + 2 && k < static_cast<int>(way.size()); ++k)
                if (std::max(std::fabs(here_.across - way[static_cast<size_t>(k)].across), std::fabs(here_.along - way[static_cast<size_t>(k)].along)) < kLost) sure = std::max(sure, old);
        int at = done;
        while (at > sure) {
            const Spot to = target(at - 1);
            const double past = rows_ == 1 ? here_.across - to.across : (here_.along - to.along) * ((at - 1) / rows_ % 2 ? -1 : 1);
            const double beside = rows_ == 1 ? 0 : std::fabs(here_.across - to.across);
            if (beside < 0.5 && past > 0.5) break;
            --at;
        }
        goBack(at);
        // Nothing came of this leg: the user changes windows again and again. Stand on the
        // block for a moment next time, so that the way back to it is not needed once more.
        stand_ = at <= legFirst_ ? kStandTicks : 0;
        game_.progress(p_.shown());
        return Leg::KeysLost;
    }

    // The first block that needs its clicks once more, or the next one.
    int doubtful() {
        const double since = game_.doubtSince();
        int block = p_.next;
        for (const Click& c : clicks_)
            if (c.time >= since) block = std::min(block, c.block);
        return block;
    }

    // The end of a leg that did not go as planned: stand still and see where that is.
    Leg breakOff(int next, Leg why) {
        goBack(next);
        game_.progress(p_.shown());
        for (uint16_t code : {kForward, kBack, kLeft, kRight})
            if (!send(keyboardKey(code), false)) return Leg::Ended;
        return wait(kLeaveMs) && settle(4) && update() ? why : Leg::Ended;
    }

    bool settle(int ticks = 5) { return wait(kTickMs * ticks); }

    // Waits for the moment within a tick at which keys arrived in time so far.
    bool atMoment() { return wait(std::fmod(std::fmod(moment_ - game_.now(), kTickMs) + kTickMs, kTickMs)); }

    // Boots, potions and servers change the speed, so it is measured before the work.
    // A key that reaches the game close to a tick can count for one tick more or less.
    // This depends on the moment within the 50 ms, so three moments are tried.
    bool measureSpeed(bool again = false) {
        if (columns_ * rows_ == 1) return true;
        const bool along = rows_ > 1;
        const int ticks = 4;
        bool ahead = along ? here_.along <= (rows_ - 1) / 2.0 : here_.across <= (columns_ - 1) / 2.0;
        std::vector<double> found[2];
        double speed[2] = {};
        usual_[0] = usual_[1] = false;
        moment_ = game_.now();
        for (int i = 0; i < 8 && (!speed[0] || !speed[1]); ++i, ahead = !ahead) {
            if (i && i % 2 == 0) moment_ += kTickMs / 3;
            if (!atMoment()) return false;
            const Spot before = here_;
            if (!walk(along ? (ahead ? kForward : kBack) : (ahead ? kRight : kLeft), ticks) || !settle(8) || !update()) return false;
            const int k = ahead;
            if (speed[k]) continue;
            const double way = (std::fabs(along ? here_.along - before.along : here_.across - before.across) + kStop) / ticks;
            for (double usual : {1.0, 1.2, 1.3, 1.4})
                if (!again && std::fabs(way / kWalk / usual - 1) < 0.015) speed[k] = usual * kWalk, usual_[k] = true;
            found[k].push_back(way);
            // Neither forward nor back: a menu is open, or the game stands still.
            if (i == 1 && found[0].size() + found[1].size() == 2 && std::max(found[0][0], found[1][0]) < 0.01) break;
            if (speed[k] || found[k].size() < 3) continue;
            std::sort(found[k].begin(), found[k].end());
            const double middle = found[k][found[k].size() / 2];
            if (middle > 0.04 && middle < 0.5) speed[k] = middle;
        }
        if (!speed[0] || !speed[1]) return stop(FieldEnd::Stuck);
        speed_ = {along ? speed[1] : speed[0], speed[0]};
        if (!along) usual_[0] = usual_[0] && usual_[1];
        keepSpeed();
        return true;
    }

    void keepSpeed() {
        p_.forward = speed_.forward;
        p_.other = speed_.other;
        p_.moment = moment_;
    }

    // Steps to the middle of a block.
    bool goTo(Spot to) {
        for (int tries = 0; tries < 12; ++tries) {
            const double across = to.across - here_.across, along = to.along - here_.along;
            if (std::fabs(across) < kNear && std::fabs(along) < kNear) return true;
            const int side = static_cast<int>(std::lround(std::fabs(across) / speed_.other));
            const int ahead = static_cast<int>(std::lround(std::fabs(along) / (along > 0 ? speed_.forward : speed_.other)));
            if (side && !walk(across > 0 ? kRight : kLeft, side)) return false;
            if (ahead && !walk(along > 0 ? kForward : kBack, ahead)) return false;
            if (!settle() || !update()) return false;
        }
        return stop(FieldEnd::Stuck);
    }

    // Works on whole columns from `first` on without stopping, then looks where the player is.
    Leg workLeg(int first) {
        int last = rows_ == 1 ? total_ - 1 : (first / rows_ + 1) * rows_ - 1;
        while (last + 1 < total_ && last - first + 1 < kLegBlocks) last += rows_;

        legFirst_ = first;
        const Spot before = here_;
        Spot expected;
        std::vector<Spot> way;
        std::vector<Event> events = plan(first, last, expected, way, stand_);
        const auto w = std::find_if(events.begin(), events.end(), [](const Event& e) { return e.key == keyboardKey(kForward) && e.down; });
        if (w != events.end()) {
            // Too early for W, but the clicks on the block under the player do not have to wait.
            const int early = static_cast<int>(std::ceil((lastForward_ - game_.now()) / kTickMs)) + kSprintTicks - w->tick;
            if (early > 0) events = plan(first, last, expected, way, stand_ + early);
        }
        if (!atMoment()) return Leg::Ended;
        // Nothing was held between the legs, so only a menu matters.
        lost_ = game_.lostKeys();
        if (lost_ == FieldGame::Lost::Menu) return keysLost(first, way, -1);
        if (const int block = doubtful(); block < first) return goBack(block), Leg::KeysLost;
        clicks_.clear();
        const double start = game_.now();
        int sure = first, nextLook = first + kFirstLook;
        for (size_t i = 0; i < events.size(); ++i) {
            const Event& e = events[i];
            if (!waitOnTheWay(start + e.tick * kTickMs)) return Leg::Ended;
            if (lost_ != FieldGame::Lost::No) return keysLost(sure, way, static_cast<int>((game_.now() - start) / kTickMs));
            if (e.key.type == Key::Mouse && e.down) clicks_.push_back({game_.now(), p_.next});
            if (e.key && !send(e.key, e.down)) return Leg::Ended;
            if (e.key.type == Key::Keyboard && e.down && e.key.code >= kSlot1 && e.key.code < kSlot1 + BackgroundConfig::kMaxSeedSlots) slot_ = e.key.code - kSlot1;
            if (e.key == keyboardKey(kForward) && e.down) lastForward_ = game_.now();
            if (!e.done) continue;
            p_.next = e.done;
            game_.progress(p_.shown());
            // Look on the way, too, when there is time before the next key.
            if (e.done < nextLook || last + 1 - e.done < kFirstLook || i + 1 >= events.size() || events[i + 1].tick < e.tick + 2) continue;
            nextLook = e.done + kNextLook;
            FieldPlace at;
            if (!look(at)) {
                if (end_ == FieldEnd::NoPlace) goBack(sure);
                return Leg::Ended;
            }
            const int tick = static_cast<int>((game_.now() - start) / kTickMs);
            if (!onWay(way, tick, at)) return breakOff(sure, Leg::Strayed);
            sure = e.done - 1;  // the last one may already have been a little too far away
        }
        if (!update()) return Leg::Ended;
        // Some key did not count as planned: begin at another moment from now on.
        if (std::fabs(here_.across - expected.across) > 0.12 || std::fabs(here_.along - expected.along) > 0.12) moment_ += kTickMs / 3;
        // A long way in one direction shows an unusual speed better than the short one before.
        if (last < first + std::max(rows_, rows_ == 1 ? columns_ : 0)) {
            const bool along = rows_ > 1, ahead = along && expected.along > before.along;
            const double planned = along ? expected.along - before.along : expected.across - before.across;
            const double real = along ? here_.along - before.along : here_.across - before.across;
            const double ratio = std::fabs(planned) > 3 ? real / planned : 1;
            if (!usual_[ahead] && std::fabs(ratio - 1) < 0.03) (ahead ? speed_.forward : speed_.other) *= ratio;
        }
        keepSpeed();
        stand_ = 0;
        return Leg::Whole;
    }

    // Is the player about where the plan has them at this tick? The answer of the game can be a little old.
    bool onWay(const std::vector<Spot>& way, int tick, const FieldPlace& at) const {
        Spot s = spot(at);
        s.along += 1.2 * std::tan((90 - std::min(at.pitch, 90.0)) * kRadians);
        for (int k = std::max(0, tick - 3); k <= tick + 1 && k < static_cast<int>(way.size()); ++k) {
            const Spot& w = way[static_cast<size_t>(k)];
            if (std::fabs(s.across - w.across) < kStray && std::fabs(s.along - w.along) < kStray) return true;
        }
        return false;
    }

    // Moves the player tick by tick as the game will do, and clicks where that is
    // closest to the middle of a block. It begins after `stand` ticks.
    std::vector<Event> plan(int first, int last, Spot& expected, std::vector<Spot>& way, int stand) const {
        std::vector<Event> out;
        way = {here_};  // the place at the start of every tick
        double vx = 0, vy = 0;
        const double c = std::cos(turn_ * kRadians), s = std::sin(turn_ * kRadians);
        const double keep = kDrag / (1 - kDrag);
        int lastFix = -kSprintTicks, lastForward = -kSprintTicks;
        uint16_t held = 0, heldFix = 0;
        auto change = [&](uint16_t& was, uint16_t is) {
            if (was == is) return;
            const int tick = static_cast<int>(way.size()) - 1;
            if (was) out.push_back({tick, keyboardKey(was), false, 0});
            if (is) out.push_back({tick, keyboardKey(is), true, 0});
            if (is == kForward) lastForward = tick;
            was = is;
        };
        auto tick = [&](uint16_t code, uint16_t fix) {
            change(held, code);
            change(heldFix, fix);
            double across = 0, along = 0;
            for (uint16_t k : {code, fix}) {
                const double a = (k == kForward ? speed_.forward : speed_.other) * (1 - kDrag) * (code && fix ? kSlant : 1);
                if (k == kForward) along += a;
                if (k == kBack) along -= a;
                if (k == kRight) across += a;
                if (k == kLeft) across -= a;
            }
            vx += across * c + along * s;
            vy += along * c - across * s;
            way.push_back({way.back().across + vx, way.back().along + vy});
            vx = std::fabs(vx * kDrag) < kStop ? 0 : vx * kDrag;
            vy = std::fabs(vy * kDrag) < kStop ? 0 : vy * kDrag;
        };
        // Where the player ends up without another key.
        auto rest = [&] { return Spot{way.back().across + vx / kDrag * keep, way.back().along + vy / kDrag * keep}; };
        auto move = [&](Spot to, bool along) {
            const double left = along ? to.along - rest().along : to.across - rest().across;
            const uint16_t code = along ? (left > 0 ? kForward : kBack) : (left > 0 ? kRight : kLeft);
            const double step = code == kForward ? speed_.forward : speed_.other;
            for (int n = 0; n < 4096; ++n) {
                const double todo = std::fabs(along ? to.along - rest().along : to.across - rest().across);
                const bool passed = ((along ? to.along - rest().along : to.across - rest().across) > 0) != (left > 0);
                if (passed || todo < step / 2) break;
                // The view is not exactly straight, or the player began beside the middle.
                uint16_t fix = 0;
                const double off = along ? to.across - rest().across : to.along - rest().along;
                const int now = static_cast<int>(way.size()) - 1;
                if (n > 0 && std::fabs(off) > speed_.other * 0.6 && now - lastFix >= kSprintTicks) {
                    fix = along ? (off > 0 ? kRight : kLeft) : (off > 0 ? kForward : kBack);
                    if (fix == kForward && now - lastForward < kSprintTicks) fix = 0;
                    if (fix) lastFix = now;
                }
                tick(code, fix);
            }
        };

        for (int i = 0; i < stand; ++i) tick(0, 0);
        if (rows_ == 1) {
            move(target(last), false);
        } else {
            for (int end = (first / rows_ + 1) * rows_ - 1; end <= last; end += rows_) {
                const Spot to = target(end);
                move({to.across, rest().along}, false);
                move(to, true);
            }
        }
        const int slots = fieldSlots(columns_, rows_, seedSlots_);
        for (int i = 0; i < 5; ++i) tick(0, 0);
        expected = way.back();

        // The left click harvests and the right click plants in the same tick. Bare soil
        // does not take the right click before the next tick, so there is a second one.
        std::vector<Event> clicks;
        int from = 0;
        for (int block = first; block <= last; ++block) {
            const Spot to = target(block);
            auto miss = [&](int k) {
                auto off = [&](int i) { return std::max(std::fabs(way[static_cast<size_t>(i)].across - to.across), std::fabs(way[static_cast<size_t>(i)].along - to.along)); };
                return std::max(off(k), off(k + 1) - 0.15);
            };
            while (static_cast<int>(way.size()) < from + 4) tick(0, 0);
            const int end = static_cast<int>(way.size()) - 2;
            int best = from;
            double least = miss(from);
            // Standing on it is good enough: do not wait for the way.
            const bool atOnce = block == first && stand > 1 && least < kNear;
            for (int k = from + 1; k < end && !atOnce; ++k) {
                const double m = miss(k);
                if (m < least - 0.02) { least = m; best = k; }
                else if (least < 0.5 && m > 1) break;  // already on the way to the next block
            }
            const int done = block + 1;
            from = best + 2;
            if (work_ == FieldWork::Collect) {  // walking over the block is enough
                clicks.push_back({best, {}, false, done});
                continue;
            }
            clicks.push_back({best, mouseKey(MouseLeft), true, 0});
            clicks.push_back({best, mouseKey(MouseLeft), false, work_ == FieldWork::Harvest ? done : 0});
            if (work_ == FieldWork::Harvest) continue;
            for (int k : {best, best + 1}) {
                clicks.push_back({k, mouseKey(MouseRight), true, 0});
                clicks.push_back({k, mouseKey(MouseRight), false, k > best ? done : 0});
            }
            if (done % kSeedsPerSlot == 0 && slots > 1) {
                const Key slot = keyboardKey(static_cast<uint16_t>(kSlot1 + done / kSeedsPerSlot % slots));
                clicks.push_back({best + 2, slot, true, 0});
                clicks.push_back({best + 2, slot, false, 0});
            }
        }
        out.insert(out.end(), clicks.begin(), clicks.end());
        out.push_back({static_cast<int>(way.size()) - 1, {}, false, 0});  // the player stands still
        std::stable_sort(out.begin(), out.end(), [](const Event& a, const Event& b) { return a.tick < b.tick; });
        return out;
    }

    FieldGame& game_;
    const int columns_, rows_;
    const FieldWork work_;
    const int seedSlots_;
    const int lanes_, total_;
    FieldProgress& p_;
    Spot here_;
    Speed speed_;
    bool usual_[2] = {};  // backward and sideways, forward: one of the speeds of the game
    double turn_ = 0;
    int slot_ = -1;      // in the hand; -1: not known
    int legFirst_ = 0;
    int stand_ = 0;      // ticks before the next leg begins to walk
    struct Click { double time; int block; };
    std::vector<Click> clicks_;  // of this leg
    FieldGame::Lost lost_ = FieldGame::Lost::No;
    double lastForward_ = -1e9;
    double moment_ = 0;
    FieldEnd end_ = FieldEnd::Interrupted;
};

}  // namespace

// A player who only picks up needs a few lines, so far apart that nothing between them is left.
int fieldLanes(int columns, int rows, FieldWork work) {
    if (work != FieldWork::Collect || rows == 1) return columns;
    return std::min(columns, static_cast<int>(std::ceil((columns + 2 * kSpill) / (2 * kReach) - 1e-9)));
}

double fieldLane(int lane, int columns, int rows, FieldWork work) {
    const int n = fieldLanes(columns, rows, work);
    if (n == columns) return lane;
    if (n == 1) return (columns - 1) / 2.0;
    const double first = kReach - kSpill - 0.5;
    return first + lane * (columns - 1 - 2 * first) / (n - 1);
}

int fieldSlots(int columns, int rows, int most) { return std::min((columns * rows + kSeedsPerSlot - 1) / kSeedsPerSlot, most); }

double fieldSeconds(int columns, int rows, FieldWork work) {
    const int n = fieldLanes(columns, rows, work);
    const double legs = rows == 1 ? 1 : std::ceil(n / std::ceil(std::min<double>(rows, kLegBlocks) >= kLegBlocks ? 1.0 : static_cast<double>(kLegBlocks) / rows));
    return 2.5 + (n * (rows - 1) + columns - 1) / kWalk * kTickMs / 1000 + legs * 0.35;
}

bool parsePlace(const std::string& text, FieldPlace& p) {
    const size_t at = text.find(" run tp @s ");
    if (text.rfind("/execute in ", 0) != 0 || at == std::string::npos) return false;
    double y, v[4];
    if (std::sscanf(text.c_str() + at + 11, "%lf %lf %lf %lf %lf", &v[0], &y, &v[1], &v[2], &v[3]) != 5) return false;
    for (double d : v)
        if (!std::isfinite(d) || std::fabs(d) > 1e8) return false;
    if (!std::isfinite(y)) return false;
    p = {v[0], v[1], v[2], v[3], y, text.substr(12, at - 12)};
    return true;
}

FieldEnd workField(FieldGame& game, int columns, int rows, FieldProgress& progress, FieldWork work, int seedSlots, bool again) {
    if (!again) progress.begun = false;
    return Worker(game, columns, rows, progress, work, seedSlots).run();
}

}  // namespace mf
