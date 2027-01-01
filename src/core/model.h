// SPDX-License-Identifier: GPL-3.0-only
// Everything the user can set, independent of Windows and of the interface.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "i18n.h"

namespace mf {

// A physical key or mouse button. Keyboard keys are stored as scan codes, so a
// shared profile means the same key position on every keyboard layout.
struct Key {
    enum Type : uint8_t { None, Keyboard, Mouse };
    Type type = None;
    uint16_t code = 0;  // scan code (0xE0xx when extended), or a MouseButton

    explicit operator bool() const { return type != None; }
    bool operator==(const Key& o) const { return type == o.type && code == o.code; }
    bool operator!=(const Key& o) const { return !(*this == o); }
};

enum MouseButton : uint16_t { MouseLeft = 1, MouseRight, MouseMiddle, MouseX1, MouseX2 };

inline Key keyboardKey(uint16_t scan) { return {Key::Keyboard, scan}; }
inline Key mouseKey(uint16_t button) { return {Key::Mouse, button}; }
constexpr uint16_t kScanPause = 0xE11D;
constexpr uint16_t kScanEsc = 0x01;
constexpr uint16_t kScanF9 = 0x43;  // the panic key until the user picks another

constexpr double kMinCps = 1, kMinAutoCps = 5, kMaxCps = 100;

struct MouseConfig {
    Key hotkey;
    uint16_t button = MouseLeft;
    bool whileHeld = false;   // run while the shortcut is held instead of toggling
    bool holdButton = false;  // keep the button down instead of clicking
    bool manual = false;
    int autoCps = 12;
    double manualCps = 35;
    double duty = 50;  // share of each click during which the button is down, in %
    bool random = false;
    bool limited = false;
    int limit = 5000;

    double cps() const { return manual ? manualCps : autoCps; }
    double periodMs() const { return 1000.0 / cps(); }
    double heldMs() const { return periodMs() * (manual ? duty : 50.0) / 100.0; }
};

enum class SpeedWarning { None, Fast, Danger };
SpeedWarning speedWarning(const MouseConfig& c);

struct Action {
    Key key;
    bool up = false;
    int delay = 0;  // recorded wait after this action, in ms
};

enum class RunMode { Once, Times, WhileHeld, Toggle };
enum class DelayMode { Recorded, None, Fixed };

struct Macro {
    int id = 0;
    std::string name;
    Key hotkey;
    RunMode mode = RunMode::Once;
    int times = 3;
    DelayMode delayMode = DelayMode::Recorded;
    int fixedDelay = 100;
    std::vector<Action> actions;

    int delayOf(const Action& a) const;
    long long totalMs() const;
};

struct KeyboardConfig {
    int selected = 0;  // id of the macro shown on the page
    std::vector<Macro> macros;

    Macro* find(int id);
    const Macro* find(int id) const { return const_cast<KeyboardConfig*>(this)->find(id); }
    Macro& current();
    const Macro& current() const { return const_cast<KeyboardConfig*>(this)->current(); }
    Macro& add(Macro m);  // gives it a free id and selects it
};

enum class StepType { HoldKey, Click, Move, Wait };
enum class Direction { Left, Right, Up, Down };

struct Step {
    StepType type = StepType::Wait;
    Key key;  // HoldKey: keyboard key, Click: mouse button
    Direction dir = Direction::Right;
    double seconds = 1;
    double x = -1, y = -1;  // Auto-Farm clicks: share of the game window
    double after = 0;  // Auto-Farm: seconds to wait after letting go
};

enum class LoopMode { Count, Duration, Unlimited };

struct AfkConfig {
    Key hotkey;
    std::vector<Step> steps;
    double gap = 5;  // seconds between loops
    LoopMode loop = LoopMode::Count;
    int count = 20;
    int minutes = 30;

    double loopSeconds() const;
};

constexpr double kTapSeconds = 0.1;  // a short click or key press

// What the player does on every block of a field.
enum class FieldWork { Both, Harvest, Collect };  // Both: harvest and replant

// Auto-Farm: repeats its steps in a window that is not in front.
struct BackgroundConfig : AfkConfig {
    enum Tried { Untried, Worked, Disturbed, Failed };
    static constexpr int kMaxField = 32;  // blocks
    static constexpr int kMaxSeedSlots = 9;

    BackgroundConfig() {
        gap = 0;  // every step has a wait of its own
        loop = LoopMode::Unlimited;
    }
    const Step* firstAction() const;  // the first click or key

    bool hold = false;  // only keep one button or key down; comes before `field`
    Key holdKey = mouseKey(MouseLeft);
    bool field = true;  // work on a field instead of repeating the steps
    bool onField() const { return field && !hold; }
    bool onSteps() const { return !field && !hold; }
    FieldWork work = FieldWork::Both;
    int seedSlots = 4;  // slots with seeds, from the first one on
    int columns = 9, rows = 9;

    bool waitInFront = false;  // wait while the user is in this game

    std::string exe;
    std::string title;    // tells several windows of one program apart
    uint64_t window = 0;  // the chosen window, only until the program closes
    Tried tried = Untried;  // what the user said after a trial in this game
};

struct WindowLock {
    bool on = false;
    std::string exe;    // "javaw.exe"
    std::string title;  // last seen title, only for display
    bool resume = false;  // continue when the game comes back to the front
};

struct Profile {
    std::string name;
    MouseConfig mouse;
    KeyboardConfig keyboard;
    AfkConfig afk;
    BackgroundConfig background;
    WindowLock lock;
};

enum class Accent { Orange, Blue, Purple, Pink, Teal, White, Count };

struct Settings {
    Lang lang = Lang::English;
    bool lightTheme = false;
    Accent accent = Accent::Orange;
    bool riskAccepted = false;
    bool trayHintShown = false;
    Key panicKey;
    bool sounds = false;  // play a sound when a tool turns on or off
    std::string soundOn, soundOff;  // names of the user's own sounds, empty: ours
    std::string deviceId;  // empty: every device
    std::string deviceName;
    std::string seenVersion;  // newest version the user has already been told about
    std::vector<Profile> profiles;
    int active = 0;

    Profile& profile() { return profiles[static_cast<size_t>(active)]; }
    const Profile& profile() const { return profiles[static_cast<size_t>(active)]; }
};

Profile emptyProfile(std::string name);
Settings defaultSettings();

// Files. The from... functions accept anything and correct values out of range.
std::string settingsToText(const Settings& s);
bool settingsFromText(const std::string& text, Settings& out);
std::string profileToText(const Profile& p);
std::string macroToText(const Macro& m);
bool profileFromText(const std::string& text, Profile& out);
bool macroFromText(const std::string& text, Macro& out);

// True when version a ("1.2.0", "v1.2.0") is newer than b.
bool isNewerVersion(const std::string& a, const std::string& b);

template <class T>
T clampTo(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }

}  // namespace mf
