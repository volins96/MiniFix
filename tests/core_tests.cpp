// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <cmath>
#include <cstring>

#include "../src/core/field.h"
#include "../src/core/json.h"
#include "../src/core/model.h"
#include "check.h"

using namespace mf;

static void json() {
    Json j;
    CHECK(Json::parse("{\"a\": [1, -2.5, 1e2], \"b\": {\"c\": \"\\u0041\\ud83d\\ude00\\n\"}, \"d\": true}", j));
    CHECK(j["a"].items().size() == 3);
    CHECK(j["a"].items()[1].asNumber(0) == -2.5);
    CHECK(j["a"].items()[2].asNumber(0) == 100);
    CHECK(j["b"]["c"].asString() == "A\xF0\x9F\x98\x80\n");
    CHECK(j["missing"]["deeper"].asNumber(7) == 7);
    Json again;
    CHECK(Json::parse(j.dump(), again) && again.dump() == j.dump());
    for (const char* bad : {"", "{", "[1,]", "{\"a\"}", "[1] x", "\"\\u12\"", "nul", "-", "{\"a\":1,}", "\"abc"}) CHECK(!Json::parse(bad, j));
    CHECK(!Json::parse(std::string(100000, '['), j));  // must not exhaust the stack
}

static void settings() {
    Settings s = defaultSettings();
    CHECK(s.lang == Lang::English && !s.lightTheme && s.accent == Accent::Orange);
    CHECK(s.panicKey == keyboardKey(kScanF9) && !s.sounds && !s.profile().mouse.hotkey && !s.profile().lock.on && !s.profile().lock.resume);
    CHECK(!s.profile().mouse.manual && s.profile().keyboard.macros.size() == 1);

    s.lang = Lang::Russian;
    s.panicKey = keyboardKey(0xE053);
    s.active = 2;
    s.sounds = true;
    s.soundOn = "Düdük.mp3";
    Profile& p = s.profile();
    p.name = "Çiftlik \"1\"";
    p.mouse.hotkey = mouseKey(MouseX1);
    p.mouse.manual = true;
    p.mouse.manualCps = 33.5;
    p.keyboard.current().actions = {{keyboardKey(0x11), false, 240}, {mouseKey(MouseLeft), true, 5}};
    p.keyboard.current().hotkey = keyboardKey(kScanPause);
    p.afk.steps = {{StepType::Move, {}, Direction::Up, 0.5}, {StepType::Click, mouseKey(MouseMiddle), Direction::Left, 1}};
    p.lock = {true, "javaw.exe", "Minecraft", true};
    CHECK(p.background.loop == LoopMode::Unlimited && p.background.gap == 0 && !p.background.firstAction());
    p.background.exe = "clicker.exe";
    p.background.title = "Clicker";
    p.background.tried = BackgroundConfig::Worked;
    p.background.hold = true;
    p.background.holdKey = mouseKey(MouseRight);
    p.background.field = true;
    p.background.work = FieldWork::Collect;
    p.background.seedSlots = 7;
    p.background.columns = 5;
    p.background.rows = 12;
    p.background.waitInFront = true;
    p.background.steps = {{StepType::Wait, {}, Direction::Right, 1}, {StepType::Click, mouseKey(MouseRight), Direction::Right, 1.5, 0.25, 0.75, 1.5}};
    std::string text = settingsToText(s);
    Settings r;
    CHECK(settingsFromText(text, r));
    CHECK(settingsToText(r) == text && r.profile().background.firstAction()->after == 1.5 && r.profile().background.loopSeconds() == 4);
    CHECK(r.profile().background.hold && r.profile().background.holdKey == mouseKey(MouseRight) && !r.profile().background.onField());
    CHECK(r.profile().background.firstAction()->x == 0.25 && r.profile().background.firstAction()->y == 0.75 && r.profile().afk.steps[1].x == -1);
    CHECK(r.profile().name == p.name && r.profile().mouse.manualCps == 33.5);
    CHECK(r.profile().keyboard.current().hotkey == keyboardKey(kScanPause));

    CHECK(!settingsFromText("not json", r));
    CHECK(!settingsFromText("{\"minifix\":\"profile\"}", r));
    CHECK(settingsFromText("{\"minifix\":\"settings\",\"active\":99,\"language\":42}", r));
    CHECK(r.profiles.size() == 1 && r.active == 0 && r.lang == Lang::English);

    // Settings of the first test version get the F9 panic key once.
    CHECK(settingsFromText("{\"minifix\":\"settings\",\"version\":1,\"panicKey\":\"\"}", r) && r.panicKey == keyboardKey(kScanF9));
    CHECK(settingsFromText("{\"minifix\":\"settings\",\"version\":1,\"panicKey\":\"key:66\"}", r) && r.panicKey == keyboardKey(66));
    CHECK(settingsFromText("{\"minifix\":\"settings\",\"version\":1,\"profiles\":[{},{\"mouse\":{\"hotkey\":\"key:67\"}}]}", r) && !r.panicKey);
    CHECK(settingsFromText("{\"minifix\":\"settings\",\"version\":2,\"panicKey\":\"\"}", r) && !r.panicKey);  // removed by the user
}

static void sharedFiles() {
    Profile p = defaultSettings().profiles[1];
    p.mouse.holdButton = true;
    p.lock = {true, "game.exe", "Private chat with a friend", false};
    p.background.exe = "back.exe";
    p.background.title = "Private chat too";
    p.background.tried = BackgroundConfig::Worked;
    std::string text = profileToText(p);
    CHECK(text.find("Private chat") == std::string::npos);
    Profile r;
    CHECK(profileFromText(text, r) && r.lock.exe == "game.exe" && r.mouse.holdButton);
    CHECK(r.background.exe == "back.exe" && r.background.tried == BackgroundConfig::Untried);

    // A file from somebody else can contain anything.
    CHECK(profileFromText("{\"minifix\":\"profile\",\"profile\":{\"mouse\":{\"autoCps\":99999,\"manualCps\":-5,\"button\":77,\"duty\":1e300,"
                          "\"hotkey\":\"mouse:1\"},\"afk\":{\"steps\":[{\"type\":0,\"key\":\"key:999999\"},{\"type\":3,\"seconds\":-1}],\"count\":0},"
                          "\"background\":{\"tried\":9,\"columns\":500,\"rows\":0,\"steps\":[{\"type\":1,\"key\":\"mouse:1\"},{\"type\":1,\"key\":\"mouse:1\",\"x\":7,\"y\":0,\"after\":-4},{\"type\":2}]},"
                          "\"keyboard\":{\"macros\":[{\"id\":5,\"actions\":[{\"key\":\"key:0\"},{\"key\":\"key:17\",\"delay\":-9}]},{\"id\":5}]}}}", r));
    CHECK(r.mouse.autoCps == 100 && r.mouse.manualCps == kMinCps && r.mouse.button <= MouseMiddle && r.mouse.duty == 99);
    CHECK(!r.mouse.hotkey);  // the left button as a shortcut would lock the user out
    CHECK(r.afk.steps.size() == 1 && r.afk.steps[0].seconds == 0.1 && r.afk.count == 1);
    CHECK(r.background.steps.size() == 2 && r.background.steps[1].type == StepType::Move && r.background.steps[0].x == 1 && r.background.steps[0].after == 0 && r.background.tried == BackgroundConfig::Untried);  // no click without a place
    CHECK(!r.background.field && r.background.columns == 32 && r.background.rows == 1 && !r.background.waitInFront && r.background.work == FieldWork::Both);
    Profile fresh;
    CHECK(profileFromText("{\"minifix\":\"profile\",\"profile\":{}}", fresh) && fresh.background.onField() && fresh.background.holdKey == mouseKey(MouseLeft) && fresh.background.work == FieldWork::Both);
    CHECK(r.keyboard.macros.size() == 2 && r.keyboard.macros[0].id != r.keyboard.macros[1].id);
    CHECK(r.keyboard.macros[0].actions.size() == 1 && r.keyboard.macros[0].actions[0].delay == 0);

    Macro m;
    CHECK(!macroFromText(text, m));
    CHECK(macroFromText(macroToText(p.keyboard.current()), m));
}

static void speeds() {
    MouseConfig m;
    m.autoCps = 30;
    CHECK(speedWarning(m) == SpeedWarning::None);
    m.autoCps = 31;
    CHECK(speedWarning(m) == SpeedWarning::Fast);
    m.autoCps = 50;
    CHECK(speedWarning(m) == SpeedWarning::Fast);
    m.autoCps = 51;
    CHECK(speedWarning(m) == SpeedWarning::Danger);
    m.holdButton = true;
    CHECK(speedWarning(m) == SpeedWarning::None);
    m.manual = true;
    m.manualCps = 100;
    m.duty = 20;
    CHECK(std::fabs(m.periodMs() - 10) < 1e-9 && std::fabs(m.heldMs() - 2) < 1e-9);

    Macro k;
    k.actions = {{keyboardKey(1), false, 240}, {keyboardKey(1), true, 60}};
    CHECK(k.totalMs() == 300);
    k.delayMode = DelayMode::Fixed;
    CHECK(k.totalMs() == 200);
    k.delayMode = DelayMode::None;
    CHECK(k.totalMs() == 0);
}

// A little Minecraft: a player on a field, 20 ticks a second, keys that only
// arrive with a frame, and a clipboard that says where the player is.
class TestField : public FieldGame {
public:
    double frame = 5, phase = 0;    // ms
    double x = 0.5, y = 64.94, z = 0.5, yaw = 180, pitch = 90, speed = 1;
    double jumpAt = 1e18, shoveAt = 1e18, breakAt = 1e18, leaveAt = 1e18, freezeAt = 1e18, hitchAt = 1e18, hitch = 0;
    double deaf = 0, deafFrom = 1e18;  // clicks do not arrive for so long before the user leaves
    double leaveEvery = 0;                 // the user changes windows again and again
    int seedSlots = 4, used = 0;
    std::vector<std::pair<double, double>> things;  // on the ground
    int clicks = 0, others = 0;  // left clicks, and every other button and slot
    bool tells = true, menu = false, copies = true, walls = false, sprinted = false;
    int columns, rows, slot = 5, shown = 0, looks = 0, lateClicks = 0, leftAt = -1;
    std::vector<int> cut, sown;
    std::vector<char> crop;

    TestField(int c, int r) : columns(c), rows(r), cut(static_cast<size_t>(c * r)), sown(cut), crop(cut.size(), 1) {}

    double now() override { return time_; }
    bool waitUntil(double ms) override {
        while (time_ < ms) {
            double next = std::min(ms, nextFrame_);
            time_ = next;
            if (time_ >= breakAt) { breakAt = 1e18; if (deaf) doubt_ = time_ - deaf; w_ = s_ = a_ = d_ = false; queue_.clear(); return false; }
            if (time_ >= leaveAt) { leaveAt = 1e18; leftAt = under(); if (deaf) { doubt_ = time_ - deaf; std::erase_if(queue_, [](const auto& e) { return e.first.type == Key::Mouse; }); } lost_ = tells ? menu ? Lost::Menu : Lost::Left : Lost::No; if (menu) freezeAt = time_; w_ = s_ = a_ = d_ = false; }  // the user goes to another window
            if (leaveEvery > 0 && time_ >= nextLeave_) { nextLeave_ += leaveEvery; lost_ = Lost::Left; doubt_ = std::min(doubt_, time_ - 150); w_ = s_ = a_ = d_ = false; }
            if (time_ >= nextFrame_) doFrame();
            if (time_ > 600000) return false;
        }
        return true;
    }
    bool key(Key k, bool down) override { if (deaf && k.type == Key::Mouse && time_ >= deafFrom && time_ < deafFrom + deaf) return true; queue_.push_back({k, down}); return true; }
    bool place(FieldPlace& p, bool& known) override {
        ++looks;
        if (!waitUntil(nextFrame_ + 5)) return false;
        known = copies;
        char text[160];
        std::snprintf(text, sizeof text, "/execute in minecraft:overworld run tp @s %.2f %.2f %.2f %.2f %.2f", x, y, z, yaw, pitch);
        CHECK(parsePlace(text, p));
        return true;
    }
    Lost lostKeys() override { return std::exchange(lost_, Lost::No); }
    double doubtSince() override { return std::exchange(doubt_, 1e18); }
    void progress(int n) override { shown = n; }

    int wrong() {
        waitUntil(now() + 200);  // the last click has to arrive
        int n = 0;
        for (size_t i = 0; i < cut.size(); ++i) n += cut[i] < 1 || sown[i] < 1 || !crop[i];
        return n;
    }

private:
    void doFrame() {
        for (; tickAt() <= time_; ++ticks_) tick();
        for (auto& e : queue_) {
            if (e.first.type == Key::Mouse) { if (e.second) { ++(e.first.code == MouseLeft ? clicks : others); ++(e.first.code == MouseLeft ? lefts_ : rights_); clicks_ += e.first.code == MouseLeft; } continue; }
            switch (e.first.code) {
                case 0x11: w_ = e.second; break;
                case 0x1F: s_ = e.second; break;
                case 0x1E: a_ = e.second; break;
                case 0x20: d_ = e.second; break;
                default: others += e.second; if (e.second) slot = e.first.code - 0x02;
            }
        }
        queue_.clear();
        dice_ = dice_ * 1103515245 + 12345;
        nextFrame_ = time_ + frame * (0.8 + dice_ / 65536 % 100 * 0.004);
        if (time_ >= hitchAt) { nextFrame_ += hitch; hitchAt = 1e18; }
    }
    double tickAt() const { return phase + ticks_ * 50.0; }

    // The block in the middle of the screen; the player looks north and the field lies north-east.
    int under() const {
        int c = static_cast<int>(std::floor(x)), r = static_cast<int>(std::floor(1 - z + 1.2 * std::tan((90 - pitch) * 3.14159265358979 / 180)));
        return c < 0 || r < 0 || c >= columns || r >= rows ? -1 : r * columns + c;
    }

    void tick() {
        int at = under();
        bool digging = false;
        for (; lefts_ > 0; --lefts_) {
            if (at >= 0 && crop[static_cast<size_t>(at)]) { crop[static_cast<size_t>(at)] = 0; ++cut[static_cast<size_t>(at)]; }
            else digging = true;  // bare soil: the game ignores the other button now
        }
        for (; rights_ > 0; --rights_) {
            if (digging || at < 0 || crop[static_cast<size_t>(at)]) continue;
            crop[static_cast<size_t>(at)] = 1;
            ++sown[static_cast<size_t>(at)];
            CHECK(slot >= 0 && slot < fieldSlots(columns, rows, seedSlots));
            used |= 1 << slot;
        }
        if (w_ && !wasW_) { if (ticks_ - forwardAt_ < 7) sprinted = true; forwardAt_ = ticks_; }
        wasW_ = w_;
        double f = w_ - s_, r = d_ - a_, a = f && r ? 0.0707 : 0.098, t = yaw * 3.14159265358979 / 180;
        a *= time_ >= freezeAt ? 0 : speed;
        if (time_ >= freezeAt) lateClicks += clicks_;
        clicks_ = 0;
        vx_ += a * (-f * std::sin(t) - r * std::cos(t));
        vz_ += a * (f * std::cos(t) - r * std::sin(t));
        x += vx_;
        z += vz_;
        std::erase_if(things, [&](const auto& t) { return std::fabs(t.first - x) < 1.425 && std::fabs(t.second - z) < 1.425; });
        if (walls) {
            x = std::clamp(x, 0.3, columns - 0.3);
            z = std::clamp(z, 1.3 - rows, 0.7);
        }
        if (time_ >= jumpAt) { jumpAt = 1e18; x += 200; }
        if (time_ >= shoveAt) { shoveAt = 1e18; x += 0.8; z -= 0.7; }
        vx_ = std::fabs(vx_ * 0.546) < 0.003 ? 0 : vx_ * 0.546;
        vz_ = std::fabs(vz_ * 0.546) < 0.003 ? 0 : vz_ * 0.546;
    }

    double time_ = 0, nextLeave_ = 500, nextFrame_ = 1, vx_ = 0, vz_ = 0;
    long long ticks_ = 0, forwardAt_ = -100;
    int lefts_ = 0, rights_ = 0, clicks_ = 0;
    Lost lost_ = Lost::No;
    double doubt_ = 1e18;
    unsigned dice_ = 7;
    bool w_ = false, s_ = false, a_ = false, d_ = false, wasW_ = false;
    std::vector<std::pair<Key, bool>> queue_;
};

static void fields() {
    int runs = 0, bad = 0;
    for (int c : {1, 2, 3, 5, 9, 13, 16, 24, 32})
        for (int r : {1, 2, 3, 5, 9, 16, 31, 32})
            for (double frame : {1.6, 7.0, 13.0, 16.7})
                for (double phase = 0; phase < 50; phase += 11.3)
                    for (int kind = 0; kind < 6; ++kind) {
                        TestField g(c, r);
                        g.frame = frame;
                        g.phase = phase;
                        if (kind == 1) { g.x = 0.3; g.z = 0.7; g.walls = true; }  // in the corner
                        if (kind == 2) g.yaw = 181;
                        if (kind == 3) g.yaw = -181.2, g.pitch = 88;
                        if (kind == 4) g.speed = 1.2;
                        if (kind == 5) g.speed = 0.93, g.x = 0.8;
                        FieldProgress p;
                        FieldEnd end = workField(g, c, r, p);
                        ++runs;
                        CHECK(end == FieldEnd::Done && g.wrong() <= 2 && !g.sprinted && g.shown == c * r);
                        if (g.wrong() == 0) continue;
                        if (++bad < 10) std::printf("  field %d x %d, frame %.1f, phase %.1f, kind %d: end %d, %d wrong, sprinted %d\n", c, r, frame, phase, kind, static_cast<int>(end), g.wrong(), g.sprinted);
                    }
    std::printf("  %d of %d fields went wrong\n", bad, runs);
    CHECK(bad * 100 < runs);  // keys that miss a tick twice in a row can cost a block

    for (int n : {9, 16, 32}) {
        TestField g(n, n);
        FieldProgress p;
        CHECK(workField(g, n, n, p) == FieldEnd::Done);
        std::printf("  field %d x %d: %.0f s, about %.0f s, %d looks\n", n, n, g.now() / 1000, fieldSeconds(n, n), g.looks);
        CHECK(std::fabs(g.now() / 1000 / fieldSeconds(n, n) - 1) < 0.1);
    }

    // Only a part of the work.
    for (int n : {5, 9, 32})
        for (double phase = 0; phase < 50; phase += 11.3) {
            TestField g(n, n);
            g.phase = phase;
            FieldProgress p;
            CHECK(workField(g, n, n, p, FieldWork::Harvest) == FieldEnd::Done && g.shown == n * n);
            g.waitUntil(g.now() + 200);
            int left = 0, sown = 0;
            for (size_t i = 0; i < g.crop.size(); ++i) left += g.crop[i], sown += g.sown[i];
            CHECK(left <= 1 && !sown && !g.others && g.clicks >= n * n);

            // Right after that, from where the player stands: nothing on the ground is left.
            for (int col = 0; col < n; ++col)
                for (int row = 0; row < n; ++row)
                    for (double a : {-0.4, 0.0, 0.4})
                        for (double b : {-0.4, 0.0, 0.4}) g.things.push_back({col + 0.5 + a, 0.5 - row + b});
            g.things.push_back({-0.7, 0.5});
            g.things.push_back({n + 0.7, 0.5 - n / 2});
            const int before = g.clicks;
            const double since = g.now();
            CHECK(workField(g, n, n, p, FieldWork::Collect) == FieldEnd::Done && g.shown == n * n && g.clicks == before && !g.others);
            CHECK(g.things.empty() && p.x == 0.5 && p.z == 0.5);
            if (phase == 0) std::printf("  picking up %d x %d: %.0f s with the way back, about %.0f s\n", n, n, (g.now() - since) / 1000, fieldSeconds(n, n, FieldWork::Collect));
            CHECK(g.now() - since < fieldSeconds(n, n, FieldWork::Collect) * 1150 + 9000);

            // On its own, stopped once.
            TestField h(n, n);
            h.phase = phase;
            h.breakAt = 4000;
            for (int k = 0; k < n * 4; ++k) h.things.push_back({k * 0.25 + 0.1, 0.5 - k * 0.25});
            FieldProgress q;
            CHECK(workField(h, n, n, q, FieldWork::Collect) == FieldEnd::Interrupted);
            h.waitUntil(h.now() + 1000);
            CHECK(workField(h, n, n, q, FieldWork::Collect) == FieldEnd::Done && h.shown == n * n && !h.clicks && !h.others && h.things.empty());
        }
    for (int c : {1, 2, 3, 4, 6})
        for (int rows : {1, 2, 7}) {
            TestField g(c, rows);
            for (int k = 0; k < c * rows; ++k) g.things.push_back({k % c + 0.9, 0.1 - k / c});
            FieldProgress p;
            CHECK(workField(g, c, rows, p, FieldWork::Collect) == FieldEnd::Done && g.things.empty() && g.shown == c * rows);
        }
    for (int slots : {1, 3, 9}) {
        TestField g(32, 32);
        g.seedSlots = slots;
        FieldProgress p;
        CHECK(workField(g, 32, 32, p, FieldWork::Both, slots) == FieldEnd::Done && !g.wrong() && g.used == (1 << slots) - 1);
    }
    {
        // Stopped, then another kind of work: that is a new field.
        TestField g(9, 9);
        g.breakAt = 9000;
        FieldProgress p;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Interrupted && p.next > 9);
        g.waitUntil(g.now() + 1000);
        g.breakAt = g.now() + 10;
        CHECK(workField(g, 9, 9, p, FieldWork::Harvest) == FieldEnd::Interrupted && p.next == 0 && p.work == FieldWork::Harvest);
    }

    // Somebody pushes the player, or the game stands still for a moment.
    for (double at = 3000; at < 40000; at += 1170) {
        TestField g(9, 9);
        g.shoveAt = at;
        FieldProgress p;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Done && !g.wrong());
        TestField h(9, 9);
        h.hitchAt = at;
        h.hitch = 90;
        FieldProgress q;
        CHECK(workField(h, 9, 9, q) == FieldEnd::Done);
        CHECK(h.wrong() <= 1);
    }

    // The user goes to another window: the game lets go of the walking key.
    // Without a word about it the next look at the place finds out.
    double plain = 0, longest = 0, sum = 0;
    int times = 0;
    {
        TestField g(16, 16);
        FieldProgress p;
        workField(g, 16, 16, p);
        plain = g.now() / 1000;
    }
    for (bool tells : {true, false})
        for (double at = 2600; at < 60000; at += 1330) {
            TestField g(16, 16);
            g.tells = tells;
            g.leaveAt = at;
            FieldProgress p;
            CHECK(workField(g, 16, 16, p) == FieldEnd::Done && !g.wrong());
            const int most = *std::max_element(g.cut.begin(), g.cut.end());
            CHECK(most <= (tells ? 2 : 18));
            CHECK(g.now() / 1000 < plain + (tells ? 1.2 : 14));
            if (!tells) continue;
            longest = std::max(longest, g.now() / 1000 - plain);
            sum += g.now() / 1000 - plain;
            ++times;
        }

    std::printf("  going to another window costs %.2f s, %.2f s at most\n", sum / times, longest);

    // The last clicks before that got lost, or those before the user stops the field.
    for (bool stopped : {false, true})
        for (FieldWork work : {FieldWork::Both, FieldWork::Harvest})
            for (double at = 2600; at < 60000; at += 770) {
                TestField g(16, 16);
                g.deaf = 150;
                g.deafFrom = at - g.deaf;
                (stopped ? g.breakAt : g.leaveAt) = at;
                FieldProgress p;
                FieldEnd end = workField(g, 16, 16, p, work);
                if (end == FieldEnd::Interrupted) {
                    g.waitUntil(g.now() + 500);
                    end = workField(g, 16, 16, p, work);
                }
                CHECK(end == FieldEnd::Done);
                g.wrong();
                for (size_t i = 0; i < g.cut.size(); ++i) CHECK(g.cut[i] && (work == FieldWork::Harvest || (g.sown[i] && g.crop[i])));
            }

    // Another window about every second: slow, but the field has to go on.
    double slowest = 0;
    for (double every : {800., 850., 900., 950., 1000., 1050., 1100., 1300., 1500., 2000.})
        for (auto [c, r] : {std::pair{4, 3}, {9, 9}, {1, 12}})
            for (double frame : {7.0, 16.7})
                for (double phase = 0; phase < 50; phase += 11.3) {
                    TestField g(c, r);
                    g.frame = frame;
                    g.phase = phase;
                    g.leaveEvery = every;
                    FieldProgress p;
                    CHECK(workField(g, c, r, p) == FieldEnd::Done);
                    slowest = std::max(slowest, g.now() / 1000 / (c * r));
                    g.leaveEvery = 0;
                    CHECK(!g.wrong());
                }
    std::printf("  with a new window every second a block takes %.2f s at most\n", slowest);
    CHECK(slowest < 2);

    // The user opens a menu with Esc: no clicks in it, and later the field goes on.
    for (double at = 5000; at < 60000; at += 1330) {
        TestField g(16, 16);
        g.menu = true;
        g.leaveAt = at;
        FieldProgress p;
        CHECK(workField(g, 16, 16, p) == FieldEnd::Stuck && g.lateClicks <= 1 && p.next > 0);
        g.freezeAt = 1e18;
        CHECK(workField(g, 16, 16, p) == FieldEnd::Done && !g.wrong());
    }

    // The game takes the clicks but the player does not walk any more: no endless clicking.
    for (double at = 2600; at < 60000; at += 1330) {
        TestField g(16, 32);
        g.freezeAt = at;
        FieldProgress p;
        CHECK(workField(g, 16, 32, p) == FieldEnd::Stuck && g.lateClicks <= 26);
        const int clicks = g.lateClicks;
        CHECK(workField(g, 16, 32, p) == FieldEnd::Stuck && g.lateClicks == clicks);
        g.freezeAt = 1e18;
        CHECK(workField(g, 16, 32, p) == FieldEnd::Done && !g.wrong());
    }

    // Stopped in between: it goes on there, and from the start on the first block.
    for (double at = 2600; at < 20000; at += 730) {
        TestField g(9, 9);
        g.breakAt = at;
        FieldProgress p;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Interrupted);
        g.waitUntil(g.now() + 1000);
        int before = p.next;
        bool first = std::fabs(g.x - 0.5) < 0.5 && std::fabs(g.z - 0.5) < 0.5;
        g.shown = 0;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Done && !g.wrong() && p.next == 81);
        int twice = 0;
        for (int n : g.cut) twice += n > 1;
        CHECK(first ? twice >= before - 1 : twice <= 10);
    }
    {
        TestField g(9, 9);
        g.breakAt = 9000;
        FieldProgress p;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Interrupted && p.next > 9);
        g.waitUntil(g.now() + 1000);
        g.yaw = 170;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Look && p.next > 9);
        g.yaw = 180;
        g.pitch = 40;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Look && p.next > 9);
        g.pitch = 90;
        g.copies = false;
        CHECK(workField(g, 9, 9, p) == FieldEnd::NoPlace && p.next > 9);
        g.copies = true;
        g.x = 7.2;
        g.z = -6.9;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Done && !g.wrong());
        g.speed = 0;
        g.x = g.z = 0.5;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Stuck);
    }
    // Teleported while it works: no clicks there, and it goes on when the player is back.
    for (double x : {60.5, 0.5})
        for (double at = 2600; at < 20000; at += 1330) {
            TestField g(9, 9);
            g.breakAt = at;
            FieldProgress p;
            CHECK(workField(g, 9, 9, p) == FieldEnd::Interrupted);
            g.waitUntil(g.now() + 500);
            const double wasX = g.x;
            (x > 1 ? g.x : g.y) += 60;
            const int next = p.next, clicks = g.clicks;
            for (int i = 0; i < 3; ++i) CHECK(workField(g, 9, 9, p, FieldWork::Both, 4, true) == FieldEnd::Outside && p.next == next);
            CHECK(g.clicks == clicks);
            g.x = wasX;
            g.y = 64.94;
            CHECK(workField(g, 9, 9, p, FieldWork::Both, 4, true) == FieldEnd::Done && !g.wrong());
        }
    {
        TestField g(9, 9);
        g.jumpAt = 9000;
        FieldProgress p;
        CHECK(workField(g, 9, 9, p) == FieldEnd::Outside && p.next > 9);
    }

    FieldPlace place;
    CHECK(!parsePlace("", place) && !parsePlace("/execute in x run tp @s 1 2", place) && !parsePlace("tp @s 1 2 3 4 5", place));
    CHECK(fieldSlots(8, 8, 4) == 1 && fieldSlots(9, 9, 4) == 2 && fieldSlots(9, 9, 1) == 1 && fieldSlots(32, 32, 4) == 4 && fieldSlots(32, 32, 9) == 9);
}

static void texts() {
    for (int s = 0; s < static_cast<int>(Str::Count); ++s) {
        for (int l = 0; l < static_cast<int>(Lang::Count); ++l) {
            const char* x = text(static_cast<Str>(s), static_cast<Lang>(l));
            CHECK(x && *x);
            // A placeholder has to exist in every language or in none.
            CHECK((std::strstr(x, "%s") != nullptr) == (std::strstr(text(static_cast<Str>(s), Lang::English), "%s") != nullptr));
        }
    }
    CHECK(!std::strcmp(text(Str::danger, Lang::Turkish), "Bu hız bilgisayarınızı zorlayabilir veya programın çökmesine sebep olabilir."));
    CHECK(formatNumber(9.0909, 1, Lang::English) == "9.1" && formatNumber(9.0909, 1, Lang::Turkish) == "9,1");
    CHECK(formatNumber(100, 1, Lang::English) == "100" && formatNumber(100, 0, Lang::English) == "100");
    double v = 0;
    CHECK(parseNumber("12,5", v) && std::fabs(v - 12.5) < 1e-9);
    CHECK(parseNumber("0.25", v) && std::fabs(v - 0.25) < 1e-9);
    CHECK(!parseNumber("", v) && !parseNumber("abc", v) && !parseNumber("1.2.3", v) && !parseNumber(".", v));
    CHECK(formatClock(65) == "01:05" && formatClock(3700) == "1:01:40" && formatClock(-1) == "00:00");
}

static void versions() {
    CHECK(isNewerVersion("1.0.1", "1.0.0") && isNewerVersion("v1.10.0", "1.9.9") && isNewerVersion("2", "1.9"));
    CHECK(!isNewerVersion("1.0.0", "1.0.0") && !isNewerVersion("1.0", "1.0.0") && !isNewerVersion("0.9.9", "1.0.0") && !isNewerVersion("", "1.0.0"));
}

int main() {
    json();
    settings();
    sharedFiles();
    speeds();
    fields();
    texts();
    versions();
    return testResult();
}
