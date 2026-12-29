// SPDX-License-Identifier: GPL-3.0-only
#include <cmath>
#include <cstring>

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
    p.background.steps = {{StepType::Wait, {}, Direction::Right, 1}, {StepType::Click, mouseKey(MouseRight), Direction::Right, 1.5, 0.25, 0.75, 1.5}};
    std::string text = settingsToText(s);
    Settings r;
    CHECK(settingsFromText(text, r));
    CHECK(settingsToText(r) == text && r.profile().background.firstAction()->after == 1.5 && r.profile().background.loopSeconds() == 4);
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
                          "\"background\":{\"tried\":9,\"steps\":[{\"type\":1,\"key\":\"mouse:1\"},{\"type\":1,\"key\":\"mouse:1\",\"x\":7,\"y\":0,\"after\":-4},{\"type\":2}]},"
                          "\"keyboard\":{\"macros\":[{\"id\":5,\"actions\":[{\"key\":\"key:0\"},{\"key\":\"key:17\",\"delay\":-9}]},{\"id\":5}]}}}", r));
    CHECK(r.mouse.autoCps == 100 && r.mouse.manualCps == kMinCps && r.mouse.button <= MouseMiddle && r.mouse.duty == 99);
    CHECK(!r.mouse.hotkey);  // the left button as a shortcut would lock the user out
    CHECK(r.afk.steps.size() == 1 && r.afk.steps[0].seconds == 0.1 && r.afk.count == 1);
    CHECK(r.background.steps.size() == 1 && r.background.steps[0].x == 1 && r.background.steps[0].after == 0 && r.background.tried == BackgroundConfig::Untried);  // no click without a place, no moves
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
    texts();
    versions();
    return testResult();
}
