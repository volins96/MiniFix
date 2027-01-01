// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <memory>
#include <string>
#include <vector>

#include "../engine.h"
#include "../platform/devices.h"
#include "../platform/windows_list.h"
#include "ui.h"

namespace mf {

class App {
public:
    int run(HINSTANCE instance, bool startInTray);

private:
    enum class Page { Mouse, Keyboard, AntiAfk, Background, Profiles, Settings, Devices };
    enum class Listen { None, Hotkey, Panic, Insert, Edit, Step, Hold };
    enum class Dialog { None, Risk, Windows, Name, Delete };
    enum class Job { NewProfile, RenameProfile, DeleteProfile, NewMacro, RenameMacro, DeleteMacro };

    // --- app.cpp: window, messages, files ---------------------------------------
    static LRESULT CALLBACK windowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT onMessage(UINT m, WPARAM wp, LPARAM lp);
    LRESULT hitTestFrame(LPARAM lp);
    bool createWindow(HINSTANCE instance);
    void paint();
    void event(InputEvent e);
    void refresh() { InvalidateRect(window_, nullptr, FALSE); }
    bool onKeyDown(WPARAM vk, LPARAM lp);
    bool onMouseButton(uint16_t button, bool down, float x, float y);
    void afterEvent();
    void leaveInput();
    void showWindow();
    void hideToTray();
    void updateTray(bool add);
    void trayMenu();
    void balloon(const std::string& s);
    RunState activity() const;  // of all tools together
    void unlock();         // turns the window lock off
    void refused(Tool tool);
    std::string lockedGame() const;
    void toolsChanged();   // a tool turned on or off, by whatever way
    void frontChanged();   // another window came to the front
    void checkFront();     // tell the user when Windows blocks input to it
    std::wstring soundFile(bool on) const;
    void testSound(bool on);
    void chooseSound(bool on);
    void loadSettings();
    void saveSettings();
    void applySettings();
    void touched();  // a setting changed: apply and save it shortly
    void updateTimer();
    void say(const std::string& s);
    bool pickFile(bool save, const std::string& name, std::wstring& path, bool sound = false);
    // The background macro
    HWND game() const { return findGame(background().exe, background().title, chosenGame()).window; }
    HWND chosenGame() const { return reinterpret_cast<HWND>(static_cast<UINT_PTR>(background().window)); }
    const BackgroundConfig& background() const { return s_.profile().background; }
    std::string backgroundProblem() const;  // why it cannot start, or nothing
    void chooseWindow(const OpenWindow& o);
    void startTrial();
    void pickSpot();  // starts or cancels it
    void spotTick();
    void endSpot();
    void openUrl(const wchar_t* url);
    // Runs after the current pass. For everything that opens a system dialog or
    // changes a list the page is looping over.
    void later(std::function<void()> f) { later_.push_back(std::move(f)); }

    // --- Actions ------------------------------------------------------------------
    Profile& profile() { return s_.profile(); }
    Macro& macro() { return profile().keyboard.current(); }
    void go(Page p);
    void startOrStop(Tool tool);
    void panic();
    void listen(Listen target);
    void capture(Key key);
    void startRecording();
    void stopRecording();
    void record(Key key, bool up);
    void selectAction(int i);
    void ask(Job job, int index, const std::string& name);
    void finishName();
    void finishDelete();
    void useProfile(int i);
    void exportProfile(const Profile& p);
    void importProfile();
    void exportMacro();
    void importMacro();
    std::string ownerOf(Key key) const;  // what already uses this shortcut

    // --- pages.cpp: everything visible ----------------------------------------------
    void frame();
    void header(float w);
    void windowButtons(float w);
    void sidebar(float h);
    void bellPopup(Rect button);
    void dialogs(float w, float h);
    float toolHead(Tool tool, float x, float y, float w);
    float stepsPanel(AfkConfig& f, bool background, float x, float y, float w, float minH);
    float loopPanel(AfkConfig& f, float x, float y, float w, float minH);
    float gamePanel(float x, float y, float w, float minH);
    float fieldPanel(float x, float y, float w);
    float holdPanel(float x, float y, float w);
    uint16_t mousePicker(const char* id, uint16_t selected, float x, float y, float w);
    float tryPanel(float x, float y, float w);
    float hotkeyPanel(Tool tool, float x, float y, float w, float minH);
    float lockPanel(float x, float y, float w, float minH);
    float mousePage(float x, float y, float w);
    float keyboardPage(float x, float y, float w);
    float antiAfkPage(float x, float y, float w);
    float backgroundPage(float x, float y, float w);
    float profilesPage(float x, float y, float w);
    float settingsPage(float x, float y, float w);
    float devicesPage(float x, float y, float w);
    float macroListPanel(float x, float y, float w, float minH);
    float delayPanel(float x, float y, float w);
    float actionPanel(float x, float y, float w, float minH);
    float insertPanel(float x, float y, float w);
    float editPanel(float x, float y, float w);
    bool keyButton(Id id, Rect r, Key key, Listen target, Str whenEmpty);
    float keyButtonWidth(Key key, Str whenEmpty);
    bool number(Id id, Rect r, double& value, double lo, double hi, int decimals, bool enabled = true);
    bool number(Id id, Rect r, int& value, int lo, int hi, bool enabled = true);
    float heading(const std::string& s, float x, float y, float w);
    void logo(Rect r, float stroke);
    std::string t(Str id) const { return text(id, s_.lang); }
    std::string num(double v, int decimals = 1) const { return formatNumber(v, decimals, s_.lang); }
    std::string buttonName(uint16_t button) const;
    std::string actionName(Key key) const;
    std::string spotText(const Step& s) const;
    std::string stepText(const Step& s, bool background) const;
    std::string stepTiming(const Step& s) const;
    std::string statusText(Tool tool, const ToolStatus& st) const;
    Theme theme() const;

    HWND window_ = nullptr;
    HINSTANCE instance_ = nullptr;
    Gfx gfx_;
    Ui ui_{gfx_};
    Settings s_;
    std::unique_ptr<Engine> engine_;

    Page page_ = Page::Mouse, lastTool_ = Page::Mouse;
    Listen listen_ = Listen::None;
    Dialog dialog_ = Dialog::None;
    Job job_ = Job::NewProfile;
    int jobIndex_ = 0;
    std::string name_, toast_, newVersion_;
    std::string adminGame_, adminTold_;  // the game that blocks input; the last one a balloon was shown for
    enum class LoadNotice { None, Restored, Reset } loadNotice_ = LoadNotice::None;  // the settings file was damaged
    bool loadSeen_ = false;
    bool adminSeen_ = false, adminFront_ = false;
    int refused_ = -1;         // tool whose shortcut did nothing because of the window lock
    ULONGLONG refusedAt_ = 0;  // last time the user was told
    bool fieldTrouble_ = false;
    int toolWas_[kToolCount]{};  // 0: off, otherwise 1 + macro id
    bool bell_ = false, visible_ = false, saveWarned_ = false, startsWithWindows_ = false;
    bool pointerOnMax_ = false, pressedOnMax_ = false;

    bool recording_ = false, recorded_ = false;
    double lastRecord_ = 0;
    Rect recordArea_{}, bellRect_{}, maxRect_{};

    int action_ = 0;  // selected action of the keyboard macro
    struct { bool before = false, mouse = false; Key key; uint16_t button = MouseLeft; } insert_;
    struct { int delay = 0; bool mouse = false; Key key; uint16_t button = MouseLeft; } edit_;
    Step newStep_{StepType::HoldKey, {}, Direction::Right, 1};
    uint16_t stepButton_ = MouseLeft;
    Step newBackStep_{StepType::Click, {}, Direction::Right, 1, -1, -1, 1};
    bool newBackHold_ = false;  // hold for newBackStep_.seconds instead of a short press
    int spotLeft_ = 0;         // seconds until the place under the mouse is taken
    HWND spotHint_ = nullptr;  // tells them above the game
    bool tryAsk_ = false;      // a trial has ended, how was it?
    bool pickGame_ = false;    // the window list is for the background macro

    std::vector<OpenWindow> windows_;
    std::vector<Device> devices_;
    std::vector<std::function<void()>> later_;
    HICON trayIdle_ = nullptr, trayActive_ = nullptr, trayWaiting_ = nullptr;
    int trayState_ = -1;
};

}  // namespace mf
