// SPDX-License-Identifier: GPL-3.0-only
#include "engine.h"

#include <algorithm>

#include "platform/keys.h"
#include "platform/windows_list.h"

namespace mf {

using Guard = std::lock_guard<std::recursive_mutex>;

Engine::Engine(std::function<void()> changed, std::function<void()> panicked, std::function<void(Tool)> refused)
    : changed_(std::move(changed)),
      panicked_(std::move(panicked)),
      refused_(std::move(refused)),
      listener_([this](Key k, bool down, const std::function<std::string()>& id) { onKey(k, down, id); }) {}

Engine::~Engine() { stopAll(); }

std::unique_ptr<Runner> Engine::make(Tool tool, int macroId) {
    switch (tool) {
        case Tool::Mouse: return makeMouseMacro(profile_.mouse, profile_.lock);
        case Tool::Keyboard: {
            const Macro* m = profile_.keyboard.find(macroId);
            return m && !m->actions.empty() ? makeKeyboardMacro(*m, profile_.lock) : nullptr;
        }
        case Tool::AntiAfk: return profile_.afk.steps.empty() ? nullptr : makeAntiAfk(profile_.afk, profile_.lock);
        case Tool::Background: {
            const BackgroundConfig& c = profile_.background;
            if (c.hold ? !c.holdKey : !c.field && !c.firstAction()) return nullptr;
            HWND game = findGame(c.exe, c.title, reinterpret_cast<HWND>(static_cast<UINT_PTR>(c.window))).window;
            return game && !blocksInput(game) ? makeBackgroundMacro(c, game, macroId == kTryRun, field_) : nullptr;
        }
    }
    return nullptr;
}

// Text that changes when a setting of the tool changes.
std::string Engine::fingerprint(Tool tool, int macroId) const {
    Profile p;
    if (tool == Tool::Background) {
        p.background = profile_.background;
        p.background.tried = BackgroundConfig::Untried;
        return profileToText(p) + std::to_string(p.background.window);
    }
    p.lock = profile_.lock;
    if (tool == Tool::Mouse) p.mouse = profile_.mouse;
    if (tool == Tool::AntiAfk) p.afk = profile_.afk;
    if (tool == Tool::Keyboard)
        if (const Macro* m = profile_.keyboard.find(macroId)) p.keyboard.macros.push_back(*m);
    return profileToText(p);
}

void Engine::configure(const Profile& profile, Key panicKey, const std::string& deviceId) {
    Guard g(mutex_);
    profile_ = profile;
    deviceId_ = deviceId;

    std::vector<Binding> list;
    auto add = [&](Key key, Tool tool, int macroId, bool whileHeld, bool panic) {
        if (!key) return;
        bool down = isKeyDown(key);  // the press that assigned the key must not start the tool
        for (const Binding& b : bindings_)
            if (b.key == key) down = b.down;
        list.push_back({key, tool, macroId, panic, whileHeld, down});
    };
    add(panicKey, Tool::Mouse, 0, false, true);
    add(profile.mouse.hotkey, Tool::Mouse, 0, profile.mouse.whileHeld && !profile.mouse.holdButton, false);
    for (const Macro& m : profile.keyboard.macros) add(m.hotkey, Tool::Keyboard, m.id, m.mode == RunMode::WhileHeld, false);
    add(profile.afk.hotkey, Tool::AntiAfk, 0, false, false);
    add(profile.background.hotkey, Tool::Background, 0, false, false);
    bindings_ = std::move(list);

    bool keyboard = false, mouse = false;
    for (const Binding& b : bindings_) (b.key.type == Key::Mouse ? mouse : keyboard) = true;
    listener_.listenTo(keyboard, mouse);

    for (int i = 0; i < kToolCount; ++i) {
        Slot& s = slots_[i];
        if (!s.running()) continue;
        Tool tool = static_cast<Tool>(i);
        if (s.fingerprint == fingerprint(tool, s.macroId)) continue;
        int macroId = s.macroId;
        stopLocked(tool);
        startLocked(tool, macroId);
    }
}

void Engine::block(Block b) {
    Guard g(mutex_);
    if (block_ != Block::Nothing && b == Block::Nothing) unblockedAt_ = GetTickCount64();
    block_ = b;
}

bool Engine::startLocked(Tool tool, int macroId) {
    stopLocked(tool);
    if (tool != Tool::Background && profile_.lock.on && profile_.lock.exe.empty()) return false;
    Slot& s = slots_[static_cast<int>(tool)];
    s.runner = make(tool, macroId);
    if (!s.runner) return false;
    s.macroId = macroId;
    s.fingerprint = fingerprint(tool, macroId);
    s.runner->start(changed_);
    return true;
}

void Engine::stopLocked(Tool tool) {
    // The runner calls changed_ while it ends; that must never need the engine.
    slots_[static_cast<int>(tool)].runner.reset();
}

bool Engine::start(Tool tool, int macroId) {
    bool ok;
    {
        Guard g(mutex_);
        ok = startLocked(tool, macroId);
    }
    changed_();
    return ok;
}

void Engine::stop(Tool tool) {
    {
        Guard g(mutex_);
        stopLocked(tool);
    }
    changed_();
}

void Engine::stopAll() {
    {
        Guard g(mutex_);
        for (Slot& s : slots_)
            if (s.runner) s.runner->requestStop();  // all at once, then wait for each
        for (Slot& s : slots_) s.runner.reset();
    }
    changed_();
}

void Engine::toggle(Tool tool, int macroId) {
    Guard g(mutex_);
    const Slot& s = slots_[static_cast<int>(tool)];
    if (s.running() && s.macroId == macroId) stop(tool);
    else start(tool, macroId);
}

ToolStatus Engine::status(Tool tool) const {
    Guard g(mutex_);
    const Slot& s = slots_[static_cast<int>(tool)];
    if (!s.running()) {
        ToolStatus off;
        if (s.runner) off.hint = s.runner->hint();
        return off;
    }
    return {s.runner->state(), s.runner->count(), s.runner->activeSeconds(), s.macroId, s.runner->hint()};
}

int Engine::fieldLeftAt() const {
    Guard g(mutex_);
    const BackgroundConfig& b = profile_.background;
    if (slots_[static_cast<int>(Tool::Background)].running() || field_.columns != b.columns || field_.rows != b.rows || field_.work != b.work) return 0;
    return field_.next > 0 && field_.next < field_.total ? std::max(1, field_.shown()) : 0;
}

int Engine::activeCount() const {
    Guard g(mutex_);
    int n = 0;
    for (const Slot& s : slots_) n += s.running();
    return n;
}

int Engine::activeInFront() const {
    Guard g(mutex_);
    return activeCount() - slots_[static_cast<int>(Tool::Background)].running();
}

void Engine::startByKey(Tool tool, int macroId) {
    if (tool == Tool::Background) {
        // It has a window of its own, so the window lock does not matter.
        if (!start(tool, macroId) && refused_) refused_(tool);
        return;
    }
    bool noWindow = profile_.lock.on && profile_.lock.exe.empty();
    if (!noWindow && shortcutAllowedHere()) start(tool, macroId);
    else if (refused_) refused_(tool);
}

// With the window lock on, a shortcut pressed in another program does nothing.
bool Engine::shortcutAllowedHere() const {
    if (!profile_.lock.on) return true;
    HWND front = GetForegroundWindow();
    DWORD pid = 0;
    GetWindowThreadProcessId(front, &pid);
    return pid == GetCurrentProcessId() || sameExe(exeOfWindow(front), profile_.lock.exe);
}

void Engine::onKey(Key key, bool down, const std::function<std::string()>& deviceId) {
    bool panic = false;
    {
        Guard g(mutex_);
        for (size_t i = 0; i < bindings_.size(); ++i) {
            Binding& b = bindings_[i];
            if (b.key != key) continue;
            bool repeat = b.down == down;
            b.down = down;
            if (repeat) continue;
            Tool tool = b.tool;
            int id = b.macroId;
            if (!down) {
                const Slot& s = slots_[static_cast<int>(tool)];
                if (b.whileHeld && !b.panic && s.running() && s.macroId == id) stop(tool);
                continue;
            }
            if (block_ == Block::Everything || GetTickCount64() - unblockedAt_ < 150) continue;
            if (b.panic) {
                // Works from every device, whatever is selected on the devices page.
                stopAll();
                panic = true;
                break;
            }
            if (block_ != Block::Nothing) continue;
            if (!deviceId_.empty() && deviceId() != deviceId_) continue;
            const Slot& s = slots_[static_cast<int>(tool)];
            bool isRunning = s.running() && s.macroId == id;
            if (b.whileHeld) {
                if (!isRunning) startByKey(tool, id);
            } else if (isRunning) {
                stop(tool);
            } else {
                startByKey(tool, id);
            }
        }
    }
    if (panic && panicked_) panicked_();
}

}  // namespace mf
