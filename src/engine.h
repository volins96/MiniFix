// SPDX-License-Identifier: GPL-3.0-only
// Connects shortcuts to tools. Knows nothing about the interface.
#pragma once
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "core/model.h"
#include "platform/input_listener.h"
#include "tools/runner.h"

namespace mf {

// To add a tool: add it here, to kToolCount, and to Engine::make / bindings,
// then give it a page in ui/pages.cpp. See docs/ADDING_A_TOOL.md.
enum class Tool { Mouse, Keyboard, AntiAfk, Background };
constexpr int kToolCount = 4;
constexpr int kTryRun = 1;  // as macroId of Tool::Background: only a trial

struct ToolStatus {
    RunState state = RunState::Off;
    long long count = 0;
    double seconds = 0;
    int macroId = 0;  // which keyboard macro is running
    Hint hint = Hint::None;  // also after the tool has stopped by itself
};

class Engine {
public:
    enum class Block { Nothing, Tools, Everything };

    // `changed` and `panicked` may be called from any thread.
    // `refused`: a shortcut did nothing because of the window lock, or because
    // the background macro has no game to work in.
    Engine(std::function<void()> changed, std::function<void()> panicked, std::function<void(Tool)> refused = {});
    ~Engine();

    // Takes over new settings. A running tool whose settings changed starts again.
    void configure(const Profile& profile, Key panicKey, const std::string& deviceId);
    // Ignore shortcuts, for example while the user types or records.
    void block(Block b);

    // `macroId` selects the keyboard macro. False when there is nothing to run.
    bool start(Tool tool, int macroId = 0);
    void stop(Tool tool);
    void stopAll();
    void toggle(Tool tool, int macroId = 0);

    ToolStatus status(Tool tool) const;
    int fieldLeftAt() const;  // the blocks done when a field was stopped, or 0
    int activeCount() const;
    int activeInFront() const;  // the tools that work in the window in front
    void devicesChanged() { listener_.forgetDevices(); }

private:
    struct Binding {
        Key key;
        Tool tool;
        int macroId;
        bool panic;
        bool whileHeld;
        bool down;
    };

    void onKey(Key key, bool down, const std::function<std::string()>& deviceId);
    std::unique_ptr<Runner> make(Tool tool, int macroId);
    std::string fingerprint(Tool tool, int macroId) const;
    bool shortcutAllowedHere() const;
    void startByKey(Tool tool, int macroId);
    bool startLocked(Tool tool, int macroId);
    void stopLocked(Tool tool);

    struct Slot {
        std::unique_ptr<Runner> runner;
        int macroId = 0;
        std::string fingerprint;
        bool running() const { return runner && runner->state() != RunState::Off; }
    };

    std::function<void()> changed_, panicked_;
    std::function<void(Tool)> refused_;
    mutable std::recursive_mutex mutex_;
    Profile profile_;
    std::string deviceId_;
    std::vector<Binding> bindings_;
    FieldProgress field_;  // before the slots: the runner writes to it
    Slot slots_[kToolCount];
    Block block_ = Block::Nothing;
    ULONGLONG unblockedAt_ = 0;
    InputListener listener_;  // last: its thread uses everything above
};

}  // namespace mf
