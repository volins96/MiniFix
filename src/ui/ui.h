// SPDX-License-Identifier: GPL-3.0-only
// Immediate-mode interface: the pages are plain functions that run once for
// every input event and once to draw. Nothing runs in between.
#pragma once
#include <functional>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "gfx.h"

namespace mf {

struct Theme {
    Color bg, bar, panel, input, hover, line, ink, muted, accent, accentText, onAccent, warn, bad, red, ok;
};

using Id = uint32_t;
Id makeId(const char* name, int index = 0);

struct InputEvent {
    enum Type { None, Click, Press, Drag, Char, KeyDown, Wheel } type = None;
    float x = 0, y = 0;
    float wheel = 0;
    wchar_t ch = 0;
    int vk = 0;
    bool shift = false, ctrl = false;
};

enum class ButtonKind { Normal, Primary, Danger, Plain, Choice };

class Ui {
public:
    explicit Ui(Gfx& g) : g(g) {}

    // --- Called by the window -------------------------------------------------
    // Runs `page` for an event. Repeats it until the layout is stable.
    void dispatch(const InputEvent& e, const std::function<void()>& page);
    void paint(const std::function<void()>& page);

    // Each returns true when the window has to be redrawn.
    bool mouseMove(float x, float y);
    void mouseLeave() { hot_ = 0; mx_ = my_ = -1; }
    Id hitTest(float x, float y) const;
    bool isPressed() const { return active_ != 0; }
    Id activeId() const { return active_; }
    bool editing() const { return editId_ != 0; }
    bool popupOpen() const { return popup_ != 0; }
    void closePopup() { popup_ = 0; }
    void clearFocus();
    bool wantsHand() const { return hot_ != 0 && hotHand_; }
    bool wantsText() const { return hot_ != 0 && hotText_; }

    // --- State ----------------------------------------------------------------
    Gfx& g;
    Theme theme{};
    bool drawing = false;
    InputEvent ev;
    HWND window = nullptr;  // for the clipboard

    // --- Building blocks --------------------------------------------------------
    // Registers a clickable area. Returns true in the pass in which it was clicked.
    bool area(Id id, Rect r, bool enabled = true, bool focusable = true);
    bool isHot(Id id) const { return hot_ == id; }
    void focusRing(Id id, Rect r, float radius = 8);

    float textHeight(const std::string& s, float width, TextStyle st);
    // Draws wrapped text and returns its height.
    float label(const std::string& s, float x, float y, float width, Color c, TextStyle st = {});
    float widthOf(const std::string& s, TextStyle st = {}) { return g.measure(s, st, 10000).width; }
    void icon(const char* path, Rect r, Color c, float stroke = 2);

    float buttonWidth(const std::string& s, float padding = 18) { return widthOf(s, {15, true}) + padding * 2; }
    bool button(Id id, Rect r, const std::string& s, ButtonKind kind = ButtonKind::Normal, bool enabled = true, float size = 15);
    bool iconButton(Id id, Rect r, const char* path, bool enabled = true, bool on = false, float size = 19);
    bool checkbox(Id id, float x, float y, float width, const std::string& s, bool on, bool enabled = true, bool bold = false, Color color = 0);
    bool radio(Id id, float x, float y, float width, const std::string& s, bool on);
    // Row of alternatives. Returns the clicked index or -1. `height` receives the used height.
    int segments(Id id, float x, float y, float maxWidth, const std::vector<std::string>& items, int selected, float* height = nullptr, bool enabled = true, bool rightAligned = false);
    float segmentsWidth(const std::vector<std::string>& items);
    int select(Id id, Rect r, const std::vector<std::string>& items, int selected);
    float selectWidth(const std::vector<std::string>& items);
    bool slider(Id id, Rect r, int& value, int lo, int hi, const std::vector<int>& marks);
    // Editable text. Returns true while the text changes; `committed` is set when
    // the field is left or Enter is pressed.
    bool textField(Id id, Rect r, std::string& value, bool enabled = true, bool* committed = nullptr, size_t maxChars = 60);
    void focusField(Id id) { wantFocus_ = id; }

    // Panels remember their height from the previous pass.
    struct Panel { Id id; float x, y, w, minH; float cx, cy, cw; };
    Panel beginPanel(Id id, float x, float y, float w, float minHeight = 0, Color border = 0, float padX = 18, float padY = 16);
    float endPanel(Panel& p, float contentBottom, float padY = 16);  // returns the bottom edge
    float naturalHeight(Id id) const;

    // Scrolling area. Content is laid out from the returned y position.
    float beginScroll(Id id, Rect view);
    void endScroll(float contentBottom);
    void scrollIntoView(Rect r) { reveal_ = r; }
    void scrollTo(Id id, float offset) { scroll_[id].offset = offset; }

    void pushDisabled(bool disabled);
    void popDisabled();
    void overlay(std::function<void()> draw) { overlays_.push_back(std::move(draw)); }
    void modal();  // everything registered before this can no longer be reached
    void requestPass() { again_ = true; }

private:
    struct Hit { Id id; Rect r; bool focusable; bool enabled; bool hand; bool text; };
    struct Scroll { float offset = 0, content = 0, view = 0; };
    struct ScrollFrame { Id id; Rect view; };

    void run(const std::function<void()>& page);
    void setFocus(Id id, bool byKeyboard);
    void moveFocus(bool back);
    bool clicked(Id id) const { return clicked_ == id && id; }
    Rect clip() const { return clips_.empty() ? Rect{-1e6f, -1e6f, 2e6f, 2e6f} : clips_.back(); }
    void editKey(std::string& value, size_t maxChars);

    std::vector<Hit> hits_;
    std::vector<Rect> clips_;
    std::vector<ScrollFrame> scrolls_;
    std::vector<size_t> open_;
    std::vector<bool> disabled_;
    std::vector<std::function<void()>> overlays_;
    std::unordered_map<Id, float> heights_;
    std::unordered_map<Id, Scroll> scroll_;
    size_t modalStart_ = 0;
    Id hot_ = 0, active_ = 0, clicked_ = 0, focus_ = 0, popup_ = 0;
    Id editId_ = 0, commitId_ = 0, wantFocus_ = 0;
    std::wstring edit_, commitText_;
    size_t caret_ = 0;
    bool selectAll_ = false, focusVisible_ = false, hotHand_ = false, hotText_ = false, again_ = false;
    float mx_ = -1, my_ = -1;
    Rect reveal_{};
};

}  // namespace mf
