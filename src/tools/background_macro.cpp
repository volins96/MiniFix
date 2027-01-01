// SPDX-License-Identifier: GPL-3.0-only
// Clicks and presses keys in a game that is not in front, while the user plays
// another one. If the user wants, it pauses while they are in that game.
#include "../core/field.h"
#include "../platform/clipboard.h"
#include "../platform/keys.h"
#include "../platform/window_input.h"
#include "../platform/windows_list.h"
#include "step_loop.h"

#include <iterator>
#include <utility>

namespace mf {
namespace {

constexpr double kLeaveMs = 300;   // a game that has just lost the focus may still let go of its keys
constexpr double kWatchMs = 25;    // how often a held key looks whether the user left the game
constexpr double kSettleMs = 3000;  // the main game has to be in front this long before a trial
constexpr double kTryLongest = 3;  // seconds; a trial holds and waits like the step, but not longer

class BackgroundMacro : public StepLoop {
public:
    BackgroundMacro(const BackgroundConfig& c, HWND game) : StepLoop(c, {}), game_(game), waitInFront_(c.waitInFront), input_(game) {}
    ~BackgroundMacro() override { stop(); }

protected:
    bool press(Key key, double x, double y, bool hover = true) {
        // In front, a mouse move would turn the view that the user holds.
        if (hover && inFront(GetForegroundWindow())) hover = false;
        if (input_.press(key, x, y, hover)) return true;
        setHint(IsWindow(game_) ? Hint::GameBlocked : Hint::GameClosed);
        requestStop();
        return false;
    }
    void release(Key key) { input_.release(key); }
    WindowInput::Way mouseWay() { return input_.mouseWay(); }
    void trustMouse() { input_.trustMouse(); }
    bool readsMouse() const { return input_.readsMouse(); }
    bool showsMouse() const { return input_.showsMouse(); }
    bool knowsScreens() const { return input_.hidesMouse(); }

    void hold(const Step& s, double seconds) {
        if (!wait(0) || !press(s.key, s.x, s.y)) return;
        lostKeys();
        for (const double end = now() + seconds * 1000; !interrupted() && !timeIsUp();) {
            const double left = end - now();
            if (left <= 0) break;
            pause(std::min(left, kWatchMs) / 1000);
            if (lostKeys() == FieldGame::Lost::No || end - now() < kLeaveMs * 2 || !wait(kLeaveMs)) continue;
            release(s.key);  // the game has let go of it: press it again
            if (!press(s.key, s.x, s.y)) return;
        }
        release(s.key);
    }

    // Takes as long when the game cannot see it, so that the other steps keep their time.
    void move(const Step& s, double seconds) {
        RECT r{};
        GetClientRect(game_, &r);
        const int dx = moveX(s.dir), dy = moveY(s.dir);
        double t = now();
        for (int n = static_cast<int>(seconds * 1000 / kMoveEveryMs + 0.5); n > 0 && !interrupted() && !timeIsUp(); --n) {
            const WindowInput::Move way = input_.moveWay();
            if (way == WindowInput::Move::Real) {
                moveMouse(dx, dy);
            } else if (way == WindowInput::Move::Message && r.right > 0 && r.bottom > 0) {
                x_ = std::clamp(x_ + static_cast<double>(dx) / r.right, 0.0, 1.0);
                y_ = std::clamp(y_ + static_cast<double>(dy) / r.bottom, 0.0, 1.0);
                input_.moveTo(x_, y_);
            }
            waitUntil(t += kMoveEveryMs);
        }
    }

    // A game lets go of all keys when the user goes to another window or opens a menu.
    FieldGame::Lost lostKeys() {
        const HWND front = GetForegroundWindow();
        const bool escape = GetAsyncKeyState(VK_ESCAPE) != 0;  // down, or pressed since the last call
        if (!front) return FieldGame::Lost::No;  // a switch is in progress
        const bool was = wasFront_, wasEscape = wasEscape_;
        wasFront_ = front == game_;
        wasEscape_ = wasFront_ && escape;
        if (wasEscape_ && !wasEscape) return FieldGame::Lost::Menu;
        return was && !wasFront_ ? FieldGame::Lost::Left : FieldGame::Lost::No;
    }

    void run(const Step& s) override {
        if (s.type == StepType::Wait) return pause(s.seconds);
        if (s.type == StepType::Move) return move(s, s.seconds);
        hold(s, s.seconds);
        if (s.type == StepType::Click) x_ = s.x, y_ = s.y;
        if (!interrupted() && s.after > 0) pause(s.after);
    }

    bool step() override {
        if (!settled()) return true;
        return StepLoop::step();
    }

    bool settled() {
        if (left_ && !wait(kLeaveMs)) return false;
        left_ = false;
        return true;
    }

    virtual Hint quietHint() const { return Hint::None; }  // while it works
    bool inFront(HWND front) const { return front && (front == game_ || GetAncestor(front, GA_ROOTOWNER) == game_); }

    const HWND game_;

    bool allowed() override {
        if (!IsWindow(game_)) {
            setHint(Hint::GameClosed);
            requestStop();
            return false;
        }
        Hint h = Hint::None;
        if (IsIconic(game_) || !IsWindowVisible(game_)) {
            h = Hint::GameMinimized;
        } else if (waitInFront_) {
            const HWND front = GetForegroundWindow();
            // No window: a switch is in progress.
            if (front ? inFront(front) : hint() == Hint::GameFront) h = Hint::GameFront;
        }
        setHint(h == Hint::None ? quietHint() : h);
        return h == Hint::None;
    }

private:
    void releaseAll() override {
        input_.releaseAll();
        left_ = true;
    }

    const bool waitInFront_;
    WindowInput input_;
    double x_ = 0.5, y_ = 0.5;  // where the mouse is for a game in the background
    bool wasFront_ = false, wasEscape_ = false;
    bool left_ = true;  // the user may have been in that game just now
};

// The "Try" button: sends the first click or key a few times, so that the user
// can see whether the game accepts it.
class BackgroundTrial final : public BackgroundMacro {
public:
    BackgroundTrial(const BackgroundConfig& c, HWND game) : BackgroundMacro(c, game) {
        if (const Step* s = c.firstAction()) first_ = *s;
    }
    ~BackgroundTrial() override { stop(); }

private:
    bool step() override {
        if (first_.type == StepType::Wait) return false;
        for (double since = now(); now() - since < kSettleMs;) {
            if (!wait(50)) return true;
            DWORD pid = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            if (!pid || pid == GetCurrentProcessId()) since = now();
        }
        while (count() < kTryCount) {
            if (first_.type == StepType::Move) move(first_, std::min(first_.seconds, kTryLongest));
            else hold(first_, std::min(first_.seconds, kTryLongest));
            if (interrupted()) return true;
            setCount(count() + 1);
            if (!wait(std::clamp(first_.after, 0.4, kTryLongest) * 1000)) return true;
        }
        setHint(Hint::TryDone);
        return false;
    }

    Step first_;  // Wait if there is none
};

// Knows when a menu, the chat or the inventory of Minecraft is open and waits for as long.
class MinecraftMacro : public BackgroundMacro {
public:
    // `minecraft`: another game may show the mouse while it is played.
    MinecraftMacro(const BackgroundConfig& c, HWND game, bool minecraft) : BackgroundMacro(c, game), guarded_(minecraft && knowsScreens()) {}

protected:
    // Keys would go into the chat and clicks into the inventory, so nothing is sent
    // while one of them is open.
    bool allowed() override {
        const bool open = screenOpen();
        if (!BackgroundMacro::allowed()) return false;
        if (open) setHint(Hint::GameMenu);
        return !open;
    }

    bool closeScreen() {
        if (!std::exchange(closeIt_, false)) return true;
        const Key escape = keyboardKey(0x01);
        if (!wait(0) || !press(escape, 0, 0)) return false;
        release(escape);
        return wait(kLeaveMs);
    }

    virtual void screenOpens(double) {}

    static constexpr double kNever = 1e18;

private:
    bool screenOpen() {
        const HWND front = GetForegroundWindow();
        const double at = now();
        // The game opens it a moment after the key. These are the usual keys.
        bool opens = false;
        static constexpr uint16_t kOpen[] = {0x01, 0x12, 0x14, 0x35};  // Esc, E, T, /
        for (size_t i = 0; guarded_ && i < std::size(kOpen); ++i) {
            const bool down = GetAsyncKeyState(static_cast<int>(MapVirtualKeyW(kOpen[i], MAPVK_VSC_TO_VK))) != 0;
            opens |= down && !openKey_[i];
            openKey_[i] = down;
        }
        if (!front) return screen_;  // a switch is in progress
        if (front != game_) {
            // Left open: it has to be closed before the macro can go on. The mouse also shows
            // for a moment when the game loses the focus.
            if (screen_ && shownAt_ < at - kShownMs) closeIt_ = true;
            screen_ = false;
            shownAt_ = kNever;
            frontAt_ = kNever;
            opensUntil_ = 0;
            return false;
        }
        if (frontAt_ == kNever) frontAt_ = at, closeIt_ = false;
        const bool was = screen_;
        if (!showsMouse()) {
            shownAt_ = kNever;
            frontAt_ = -kNever;  // the game has the mouse
        } else if (shownAt_ == kNever) {
            shownAt_ = at;
        }
        // Coming to the front, the game needs a moment to take the mouse.
        screen_ = shownAt_ != kNever && at > frontAt_ + kTakesMouseMs;
        if (opens) opensUntil_ = at + kShownMs;
        if (at < opensUntil_) screen_ = true;
        if (screen_ && !was) screenOpens(at);
        return screen_;
    }

    static constexpr double kShownMs = 150;      // the mouse shows for so long: something is open
    static constexpr double kTakesMouseMs = 250;

    const bool guarded_;
    bool screen_ = false, closeIt_ = false;  // a menu, the chat or the inventory is open; it was open when the user left
    bool openKey_[4] = {};
    double shownAt_ = kNever, frontAt_ = kNever, opensUntil_ = 0;
};

// Keeps one button or key down until the user stops it.
class HoldRun final : public MinecraftMacro {
public:
    HoldRun(const BackgroundConfig& c, HWND game) : MinecraftMacro(c, game, isJava(c.exe)), key_(c.holdKey) {}
    ~HoldRun() override { stop(); }

private:
    bool step() override {
        if (!settled() || !closeScreen()) return true;
        while (key_.type == Key::Mouse && mouseWay() == WindowInput::Way::Unsure)
            if (!wait(kLookMs)) return true;
        if (!wait(0) || !press(key_, 0.5, 0.5)) return true;
        const WindowInput::Way way = mouseWay();
        const bool front = inFront(GetForegroundWindow());
        for (bool down = false;;) {
            if (!wait(kLookMs)) return true;
            const HWND w = GetForegroundWindow();
            if (!w) continue;  // a switch is in progress
            // A game lets go of everything when the user comes or leaves.
            if (inFront(w) != front || mouseWay() != way) {
                release(key_);
                wait(kLeaveMs);
                return true;
            }
            // The user pressed the same button in the game, and letting go of it counts for both.
            const bool was = down;
            down = front && isKeyDown(key_);
            if (was && !down) {
                release(key_);
                wait(kAgainMs);
                return true;
            }
        }
    }

    static constexpr double kLookMs = 10, kAgainMs = 60;
    const Key key_;
};

// Works on a field once. After an interruption it goes on where it was.
class FieldRun final : public MinecraftMacro, private FieldGame {
public:
    FieldRun(const BackgroundConfig& c, HWND game, FieldProgress& p) : MinecraftMacro(c, game, true), columns_(c.columns), rows_(c.rows), work_(c.work), seedSlots_(c.seedSlots), progress_(p) {}
    ~FieldRun() override { stop(); }

private:
    bool step() override {
        if (!settled() || !closeScreen()) return true;
        doubt_ = kNever;
        lastClick_ = -kNever;
        unsure_ = 0;
        const FieldEnd end = workField(*this, columns_, rows_, progress_, work_, seedSlots_, std::exchange(again_, true));
        Hint why = Hint::None;
        switch (end) {
            case FieldEnd::Interrupted: return true;
            case FieldEnd::Done: why = Hint::FieldDone; break;
            case FieldEnd::NoPlace: why = Hint::FieldNoPlace; break;
            case FieldEnd::Look: why = Hint::FieldLook; break;
            case FieldEnd::Outside: why = Hint::FieldOutside; break;
            case FieldEnd::Stuck: why = Hint::FieldStuck; break;
        }
        // The user may be looking around in the game or have a menu open. Only they end
        // a field that has begun, so it waits until it can go on.
        const bool begun = progress_.begun && progress_.next > 0 && end != FieldEnd::Done;
        if (begun) {
            if (progress_.next != lastNext_) troubleSince_ = now(), escapes_ = 0;
            lastNext_ = progress_.next;
            const double since = now() - troubleSince_;
            waitingFor_ = why;
            setHint(why);
            if (since > kTellMs && !told_) told_ = true, notify();
            // The user left the game with its menu open. After an even number of keys
            // everything is as before if that was not the reason.
            const HWND front = GetForegroundWindow();
            if ((end == FieldEnd::Stuck || end == FieldEnd::NoPlace) && front && !inFront(front) && escapes_ < kMostEscapes) {
                ++escapes_;
                const Key escape = keyboardKey(0x01);
                if (!key(escape, true)) return true;
                release(escape);
            }
            lost_ = Lost::No;
            wait(since < 60000 ? kFieldPauseMs : kFieldPauseMs * 8);
            return true;
        }
        waitingFor_ = Hint::None;
        setHint(why);
        return false;
    }

    Hint quietHint() const override { return waitingFor_; }
    void screenOpens(double at) override { doubt_ = std::min(doubt_, at - kDoubtMs); }

    double now() override { return Runner::now(); }
    bool waitUntil(double ms) override {
        for (;;) {
            if (!Runner::waitUntil(std::min(ms, now() + kLookMs))) return false;
            lost_ = std::max(lost_, BackgroundMacro::lostKeys());
            watchMouse();
            if (now() >= ms) return true;
        }
    }
    bool key(Key k, bool down) override {
        if (interrupted() || (down && !wait(0))) return false;
        if (down && k.type == Key::Mouse && !clickArrives()) return true;
        // The game looks where the player looks, not at the mouse. At the edge a click
        // does not meet a button if a menu is open after all.
        if (down) return press(k, 0.01, 0.5);
        release(k);
        return true;
    }
    Lost lostKeys() override { return std::exchange(lost_, Lost::No); }
    double doubtSince() override {
        watchMouse();
        return std::exchange(doubt_, kNever);
    }

    // A click on its way while the user goes to the game or leaves it can get lost.
    void watchMouse() {
        const WindowInput::Way way = mouseWay();
        const HWND w = GetForegroundWindow();
        const bool front = w ? w == game_ : front_;  // null: a switch is in progress
        if (way != way_ || front != front_) {
            if (lastClick_ >= steady_ - kDoubtMs) {
                doubt_ = std::min(doubt_, steady_ - kDoubtMs);
                lost_ = std::max(lost_, Lost::Left);
            }
            switchedAt_ = now();
        }
        way_ = way;
        front_ = front;
        steady_ = now();
    }

    // False: the game would not see it, so the block has to wait.
    bool clickArrives() {
        watchMouse();
        const double at = now();
        if (readsMouse() && at < switchedAt_ + kDoubtMs) {
            // The user has just come back, maybe after half an Alt+Tab. The mouse can still be
            // hidden from before although the game does not have it again yet.
            doubt_ = std::min(doubt_, at - 5);
            lost_ = std::max(lost_, Lost::Left);
            return false;
        }
        if (mouseWay() == WindowInput::Way::Unsure) {
            // A menu is open, or the game is about to take the mouse. The second time the
            // field looks whether the player walks. If so, no menu is open.
            if (at - lastUnsure_ > kDoubtMs) ++unsure_;
            lastUnsure_ = at;
            if (unsure_ < 3) {
                doubt_ = std::min(doubt_, at - 5);
                lost_ = std::max(lost_, unsure_ > 1 ? Lost::Menu : Lost::Left);
                return false;
            }
            trustMouse();
        } else {
            unsure_ = 0;
        }
        lastClick_ = at;
        return true;
    }

    void progress(int block) override {
        setCount(block);
        if (waitingFor_ == Hint::None) return;
        waitingFor_ = Hint::None;
        setHint(Hint::None);
        if (told_) told_ = false, notify();
    }

    // F3 + C: the game copies the place and the view of the player.
    bool place(FieldPlace& at, bool& known) override {
        const Key f3 = keyboardKey(0x3D), c = keyboardKey(0x2E);
        known = false;
        for (int tries = 0; tries < 2 && !known; ++tries) {
            if (!clipboard_.remember()) {
                if (!wait(100)) return false;
                continue;
            }
            // All at once: holding both keys for long is a command to crash the game.
            if (!key(f3, true) || !key(c, true)) return false;
            release(c);
            release(f3);
            for (int ms = 0; ms < 600 && !known; ms += 4) {
                // Not wait(): the answer has to be taken off the clipboard in any case.
                Sleep(4);
                watchMouse();
                if (!clipboard_.changed()) {
                    if (ms > 200 && !wait(0)) return false;
                    continue;
                }
                std::string text;
                if (!clipboard_.text(text) || !parsePlace(text, at)) break;  // the user copied something
                known = true;
            }
            if (known) clipboard_.giveBack();
        }
        return wait(0);
    }

    static constexpr double kTellMs = 8000;
    static constexpr double kDoubtMs = 150;  // a game that is busy with the switch takes this long to read a click
    static constexpr int kMostEscapes = 4;
    static constexpr double kLookMs = 10;  // a window can be in front for a moment only
    static constexpr double kFieldPauseMs = 500;

    const int columns_, rows_;
    const FieldWork work_;
    const int seedSlots_;
    FieldProgress& progress_;
    ClipboardLoan clipboard_;
    std::atomic<Hint> waitingFor_{Hint::None};
    Lost lost_ = Lost::No;
    WindowInput::Way way_ = WindowInput::Way::Message;
    double doubt_ = kNever, steady_ = 0, lastClick_ = -kNever, lastUnsure_ = -kNever;
    bool front_ = false;
    double switchedAt_ = -kNever;
    int unsure_ = 0;
    bool again_ = false;
    int lastNext_ = -1, escapes_ = 0;
    bool told_ = false;  // the user has been told that the field cannot go on
    double troubleSince_ = 0;
};

}  // namespace

std::unique_ptr<Runner> makeBackgroundMacro(const BackgroundConfig& c, HWND game, bool trial, FieldProgress& progress) {
    if (c.hold) return std::make_unique<HoldRun>(c, game);
    if (c.field) return std::make_unique<FieldRun>(c, game, progress);
    if (trial) return std::make_unique<BackgroundTrial>(c, game);
    return std::make_unique<BackgroundMacro>(c, game);
}

}  // namespace mf
