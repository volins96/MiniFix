// SPDX-License-Identifier: GPL-3.0-only
#include "model.h"

#include <algorithm>
#include <cstdlib>

#include "json.h"

namespace mf {

constexpr size_t kMaxActions = 5000, kMaxMacros = 200, kMaxSteps = 200, kMaxProfiles = 200, kMaxName = 80;

SpeedWarning speedWarning(const MouseConfig& c) {
    if (c.holdButton || c.cps() <= 30) return SpeedWarning::None;
    return c.cps() <= 50 ? SpeedWarning::Fast : SpeedWarning::Danger;
}

int Macro::delayOf(const Action& a) const {
    if (delayMode == DelayMode::None) return 0;
    return delayMode == DelayMode::Fixed ? fixedDelay : a.delay;
}

long long Macro::totalMs() const {
    long long sum = 0;
    for (const Action& a : actions) sum += delayOf(a);
    return sum;
}

Macro* KeyboardConfig::find(int id) {
    for (Macro& m : macros)
        if (m.id == id) return &m;
    return nullptr;
}

Macro& KeyboardConfig::current() {
    if (macros.empty()) add({});
    if (Macro* m = find(selected)) return *m;
    selected = macros.front().id;
    return macros.front();
}

Macro& KeyboardConfig::add(Macro m) {
    m.id = 1;
    for (const Macro& x : macros) m.id = std::max(m.id, x.id + 1);
    if (m.name.empty()) m.name = "Macro " + std::to_string(m.id);
    selected = m.id;
    macros.push_back(std::move(m));
    return macros.back();
}

double AfkConfig::loopSeconds() const {
    double sum = gap;
    for (const Step& s : steps) sum += s.seconds + s.after;
    return sum;
}

const Step* BackgroundConfig::firstAction() const {
    const Step* move = nullptr;
    for (const Step& s : steps) {
        if (s.type == StepType::Move && !move) move = &s;
        if (s.type == StepType::Click || s.type == StepType::HoldKey) return &s;
    }
    return move;
}

Profile emptyProfile(std::string name) {
    Profile p;
    p.name = std::move(name);
    p.keyboard.current();
    return p;
}

Settings defaultSettings() {
    Settings s;
    s.panicKey = keyboardKey(kScanF9);
    s.profiles.push_back(emptyProfile("Default"));

    Profile farm = emptyProfile("Farm");
    farm.afk.steps = {{StepType::HoldKey, keyboardKey(0x11), Direction::Right, 1},
                      {StepType::Wait, {}, Direction::Right, 5},
                      {StepType::HoldKey, keyboardKey(0x1F), Direction::Right, 1}};
    farm.afk.loop = LoopMode::Duration;
    s.profiles.push_back(farm);

    Profile build = emptyProfile("Build");
    build.mouse.button = MouseRight;
    build.mouse.autoCps = 8;
    build.mouse.whileHeld = true;
    s.profiles.push_back(build);

    Profile clicker = emptyProfile("Clicker");
    clicker.mouse.autoCps = 20;
    s.profiles.push_back(clicker);
    return s;
}

// ---- Writing ---------------------------------------------------------------

static Json keyJson(const Key& k) {
    if (k.type == Key::Keyboard) return "key:" + std::to_string(k.code);
    if (k.type == Key::Mouse) return "mouse:" + std::to_string(k.code);
    return "";
}

static Json macroJson(const Macro& m) {
    Json j = Json::object();
    j.set("id", m.id);
    j.set("name", m.name);
    j.set("hotkey", keyJson(m.hotkey));
    j.set("mode", static_cast<int>(m.mode));
    j.set("times", m.times);
    j.set("delayMode", static_cast<int>(m.delayMode));
    j.set("fixedDelay", m.fixedDelay);
    Json list = Json::array();
    for (const Action& a : m.actions) {
        Json x = Json::object();
        x.set("key", keyJson(a.key));
        x.set("up", a.up);
        x.set("delay", a.delay);
        list.push(x);
    }
    j.set("actions", list);
    return j;
}

static Json loopJson(const AfkConfig& c) {
    Json a = Json::object();
    a.set("hotkey", keyJson(c.hotkey));
    a.set("gap", c.gap);
    a.set("loop", static_cast<int>(c.loop));
    a.set("count", c.count);
    a.set("minutes", c.minutes);
    Json steps = Json::array();
    for (const Step& s : c.steps) {
        Json x = Json::object();
        x.set("type", static_cast<int>(s.type));
        x.set("key", keyJson(s.key));
        x.set("direction", static_cast<int>(s.dir));
        x.set("seconds", s.seconds);
        if (s.x >= 0) {
            x.set("x", s.x);
            x.set("y", s.y);
        }
        if (s.after > 0) x.set("after", s.after);
        steps.push(x);
    }
    a.set("steps", steps);
    return a;
}

static Json profileJson(const Profile& p) {
    Json j = Json::object();
    j.set("name", p.name);

    Json m = Json::object();
    m.set("hotkey", keyJson(p.mouse.hotkey));
    m.set("button", p.mouse.button);
    m.set("whileHeld", p.mouse.whileHeld);
    m.set("holdButton", p.mouse.holdButton);
    m.set("manual", p.mouse.manual);
    m.set("autoCps", p.mouse.autoCps);
    m.set("manualCps", p.mouse.manualCps);
    m.set("duty", p.mouse.duty);
    m.set("random", p.mouse.random);
    m.set("limited", p.mouse.limited);
    m.set("limit", p.mouse.limit);
    j.set("mouse", m);

    Json k = Json::object();
    k.set("selected", p.keyboard.selected);
    Json list = Json::array();
    for (const Macro& x : p.keyboard.macros) list.push(macroJson(x));
    k.set("macros", list);
    j.set("keyboard", k);

    j.set("afk", loopJson(p.afk));
    Json b = loopJson(p.background);
    b.set("hold", p.background.hold);
    b.set("holdKey", keyJson(p.background.holdKey));
    b.set("field", p.background.field);
    b.set("work", static_cast<int>(p.background.work));
    b.set("seedSlots", p.background.seedSlots);
    b.set("columns", p.background.columns);
    b.set("rows", p.background.rows);
    b.set("waitInFront", p.background.waitInFront);
    b.set("exe", p.background.exe);
    b.set("title", p.background.title);
    b.set("tried", static_cast<int>(p.background.tried));
    j.set("background", b);

    Json l = Json::object();
    l.set("on", p.lock.on);
    l.set("exe", p.lock.exe);
    l.set("title", p.lock.title);
    l.set("resume", p.lock.resume);
    j.set("lock", l);
    return j;
}

std::string settingsToText(const Settings& s) {
    Json j = Json::object();
    j.set("minifix", "settings");
    j.set("version", 2);
    j.set("language", static_cast<int>(s.lang));
    j.set("lightTheme", s.lightTheme);
    j.set("accent", static_cast<int>(s.accent));
    j.set("riskAccepted", s.riskAccepted);
    j.set("trayHintShown", s.trayHintShown);
    j.set("panicKey", keyJson(s.panicKey));
    j.set("sounds", s.sounds);
    j.set("soundOn", s.soundOn);
    j.set("soundOff", s.soundOff);
    j.set("deviceId", s.deviceId);
    j.set("deviceName", s.deviceName);
    j.set("seenVersion", s.seenVersion);
    j.set("active", s.active);
    Json list = Json::array();
    for (const Profile& p : s.profiles) list.push(profileJson(p));
    j.set("profiles", list);
    return j.dump();
}

std::string profileToText(const Profile& p) {
    // The window title can hold private text such as a chat or file name.
    Profile shared = p;
    shared.lock.title.clear();
    shared.background.title.clear();
    shared.background.tried = BackgroundConfig::Untried;
    Json j = Json::object();
    j.set("minifix", "profile");
    j.set("version", 1);
    j.set("profile", profileJson(shared));
    return j.dump();
}

std::string macroToText(const Macro& m) {
    Json j = Json::object();
    j.set("minifix", "macro");
    j.set("version", 1);
    j.set("macro", macroJson(m));
    return j.dump();
}

// ---- Reading ---------------------------------------------------------------

static double num(const Json& j, double fallback, double lo, double hi) {
    return clampTo(j.asNumber(fallback), lo, hi);
}
static int integer(const Json& j, int fallback, int lo, int hi) {
    return static_cast<int>(num(j, fallback, lo, hi));
}
template <class E>
static E choice(const Json& j, E fallback, E last) {
    double v = j.asNumber(static_cast<double>(fallback));
    return v >= 0 && v <= static_cast<double>(last) ? static_cast<E>(static_cast<int>(v)) : fallback;
}

static std::string name(const Json& j, const char* fallback) {
    std::string s;
    for (char c : j.asString())
        if (static_cast<unsigned char>(c) >= 0x20) s += c;
    if (s.size() > kMaxName) {
        s.resize(kMaxName);
        // Do not cut a UTF-8 character in half.
        while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0) == 0x80) s.pop_back();
        if (!s.empty() && static_cast<unsigned char>(s.back()) >= 0xC0) s.pop_back();
    }
    return s.empty() ? fallback : s;
}

static Key key(const Json& j) {
    std::string s = j.asString();
    size_t colon = s.find(':');
    if (colon == std::string::npos) return {};
    int code = std::atoi(s.c_str() + colon + 1);
    if (s.compare(0, colon, "mouse") == 0) return code >= MouseLeft && code <= MouseX2 ? mouseKey(static_cast<uint16_t>(code)) : Key{};
    if (s.compare(0, colon, "key") != 0) return {};
    int prefix = code >> 8, low = code & 0xFF;
    bool ok = low > 0 && ((prefix == 0 && low < 0x80) || (prefix == 0xE0 && low < 0x80) || code == kScanPause);
    return ok ? keyboardKey(static_cast<uint16_t>(code)) : Key{};
}

// The left and right buttons cannot be shortcuts: the program would become unusable.
static Key hotkey(const Json& j) {
    Key k = key(j);
    bool bad = k == mouseKey(MouseLeft) || k == mouseKey(MouseRight) || k == keyboardKey(kScanEsc);
    return bad ? Key{} : k;
}

static Macro readMacro(const Json& j) {
    Macro m;
    m.id = integer(j["id"], 0, 0, 1000000);
    m.name = name(j["name"], "Macro");
    m.hotkey = hotkey(j["hotkey"]);
    m.mode = choice(j["mode"], RunMode::Once, RunMode::Toggle);
    m.times = integer(j["times"], 3, 1, 9999);
    m.delayMode = choice(j["delayMode"], DelayMode::Recorded, DelayMode::Fixed);
    m.fixedDelay = integer(j["fixedDelay"], 100, 0, 60000);
    for (const Json& x : j["actions"].items()) {
        Action a{key(x["key"]), x["up"].asBool(false), integer(x["delay"], 0, 0, 600000)};
        if (a.key && m.actions.size() < kMaxActions) m.actions.push_back(a);
    }
    return m;
}

static void readLoop(const Json& a, AfkConfig& c, bool background) {
    c.hotkey = hotkey(a["hotkey"]);
    c.gap = num(a["gap"], c.gap, 0, 3600);
    c.loop = choice(a["loop"], c.loop, LoopMode::Unlimited);
    c.count = integer(a["count"], 20, 1, 99999);
    c.minutes = integer(a["minutes"], 30, 1, 99999);
    for (const Json& x : a["steps"].items()) {
        Step s;
        s.type = choice(x["type"], StepType::Wait, StepType::Wait);
        s.key = key(x["key"]);
        s.dir = choice(x["direction"], Direction::Right, Direction::Down);
        s.seconds = num(x["seconds"], 1, 0.1, 3600);
        if (background && s.type == StepType::Click) {
            s.x = num(x["x"], -1, -1, 1);
            s.y = num(x["y"], -1, -1, 1);
            if (s.x < 0 || s.y < 0) continue;  // a click without a place
        }
        if (background && (s.type == StepType::Click || s.type == StepType::HoldKey)) s.after = num(x["after"], 0, 0, 3600);
        bool ok = s.type == StepType::HoldKey ? s.key.type == Key::Keyboard : s.type != StepType::Click || s.key.type == Key::Mouse;
        if (ok && c.steps.size() < kMaxSteps) c.steps.push_back(s);
    }
}

static Profile readProfile(const Json& j) {
    Profile p;
    p.name = name(j["name"], "Profile");

    const Json& m = j["mouse"];
    MouseConfig& mc = p.mouse;
    mc.hotkey = hotkey(m["hotkey"]);
    mc.button = static_cast<uint16_t>(integer(m["button"], MouseLeft, MouseLeft, MouseMiddle));
    mc.whileHeld = m["whileHeld"].asBool(false);
    mc.holdButton = m["holdButton"].asBool(false);
    mc.manual = m["manual"].asBool(false);
    mc.autoCps = integer(m["autoCps"], 12, static_cast<int>(kMinAutoCps), static_cast<int>(kMaxCps));
    mc.manualCps = num(m["manualCps"], 35, kMinCps, kMaxCps);
    mc.duty = num(m["duty"], 50, 1, 99);
    mc.random = m["random"].asBool(false);
    mc.limited = m["limited"].asBool(false);
    mc.limit = integer(m["limit"], 5000, 1, 1000000000);

    for (const Json& x : j["keyboard"]["macros"].items()) {
        if (p.keyboard.macros.size() >= kMaxMacros) break;
        Macro macro = readMacro(x);
        if (macro.id == 0 || p.keyboard.find(macro.id)) p.keyboard.add(std::move(macro));
        else p.keyboard.macros.push_back(std::move(macro));
    }
    p.keyboard.selected = integer(j["keyboard"]["selected"], 0, 0, 1000000);
    p.keyboard.current();

    readLoop(j["afk"], p.afk, false);
    const Json& b = j["background"];
    readLoop(b, p.background, true);
    p.background.hold = b["hold"].asBool(false);
    p.background.holdKey = key(b["holdKey"]);
    if (!p.background.holdKey && !p.background.hold) p.background.holdKey = mouseKey(MouseLeft);
    p.background.field = b["field"].asBool(p.background.steps.empty());
    p.background.work = choice(b["work"], FieldWork::Both, FieldWork::Collect);
    p.background.seedSlots = integer(b["seedSlots"], 4, 1, BackgroundConfig::kMaxSeedSlots);
    p.background.columns = integer(b["columns"], 9, 1, BackgroundConfig::kMaxField);
    p.background.rows = integer(b["rows"], 9, 1, BackgroundConfig::kMaxField);
    p.background.waitInFront = b["waitInFront"].asBool(false);
    p.background.exe = name(b["exe"], "");
    p.background.title = name(b["title"], "");
    p.background.tried = choice(b["tried"], BackgroundConfig::Untried, BackgroundConfig::Failed);

    const Json& l = j["lock"];
    p.lock.on = l["on"].asBool(false);
    p.lock.exe = name(l["exe"], "");
    p.lock.title = name(l["title"], "");
    p.lock.resume = l["resume"].asBool(false);
    return p;
}

static bool usesKey(const Profile& p, Key k) {
    const auto& list = p.keyboard.macros;
    return p.mouse.hotkey == k || p.afk.hotkey == k || p.background.hotkey == k || std::any_of(list.begin(), list.end(), [&](const Macro& m) { return m.hotkey == k; });
}

bool settingsFromText(const std::string& text, Settings& out) {
    Json j;
    if (!Json::parse(text, j) || j["minifix"].asString() != "settings") return false;
    Settings s;
    s.lang = choice(j["language"], Lang::English, Lang::Russian);
    s.lightTheme = j["lightTheme"].asBool(false);
    s.accent = choice(j["accent"], Accent::Orange, Accent::White);
    s.riskAccepted = j["riskAccepted"].asBool(false);
    s.trayHintShown = j["trayHintShown"].asBool(false);
    s.panicKey = hotkey(j["panicKey"]);
    s.sounds = j["sounds"].asBool(false);
    s.soundOn = name(j["soundOn"], "");
    s.soundOff = name(j["soundOff"], "");
    s.deviceId = j["deviceId"].asString();
    s.deviceName = j["deviceName"].asString();
    s.seenVersion = j["seenVersion"].asString();
    for (const Json& p : j["profiles"].items())
        if (s.profiles.size() < kMaxProfiles) s.profiles.push_back(readProfile(p));
    if (s.profiles.empty()) s.profiles.push_back(emptyProfile("Default"));
    // Version 1 started without a panic key. Give it one unless a macro uses that key.
    Key f9 = keyboardKey(kScanF9);
    if (integer(j["version"], 1, 1, 1000) < 2 && !s.panicKey && std::none_of(s.profiles.begin(), s.profiles.end(), [&](const Profile& p) { return usesKey(p, f9); }))
        s.panicKey = f9;
    s.active = integer(j["active"], 0, 0, static_cast<int>(s.profiles.size()) - 1);
    out = std::move(s);
    return true;
}

bool profileFromText(const std::string& text, Profile& out) {
    Json j;
    if (!Json::parse(text, j) || j["minifix"].asString() != "profile" || !j["profile"].isObject()) return false;
    out = readProfile(j["profile"]);
    return true;
}

bool macroFromText(const std::string& text, Macro& out) {
    Json j;
    if (!Json::parse(text, j) || j["minifix"].asString() != "macro" || !j["macro"].isObject()) return false;
    out = readMacro(j["macro"]);
    return true;
}

bool isNewerVersion(const std::string& a, const std::string& b) {
    auto part = [](const char*& p) {
        while (*p && (*p < '0' || *p > '9')) ++p;
        char* end;
        long v = std::strtol(p, &end, 10);
        p = end;
        return v;
    };
    const char *x = a.c_str(), *y = b.c_str();
    for (int i = 0; i < 3; ++i) {
        long m = part(x), n = part(y);
        if (m != n) return m > n;
    }
    return false;
}

}  // namespace mf
