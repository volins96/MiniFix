// SPDX-License-Identifier: GPL-3.0-only
#include "ui.h"

#include <algorithm>
#include <cmath>

namespace mf {

static Id combine(Id a, uint32_t b) { return (a ^ (b + 0x9E3779B9u)) * 16777619u | 1u; }

Id makeId(const char* name, int index) {
    Id h = 2166136261u;
    for (; *name; ++name) h = (h ^ static_cast<unsigned char>(*name)) * 16777619u;
    return combine(h, static_cast<uint32_t>(index));
}

// ---- Events ------------------------------------------------------------------

void Ui::run(const std::function<void()>& page) {
    hits_.clear();
    clips_.clear();
    scrolls_.clear();
    open_.clear();
    disabled_.clear();
    overlays_.clear();
    modalStart_ = 0;
    page();
    for (size_t i = 0; i < overlays_.size(); ++i) {
        auto draw = std::move(overlays_[i]);
        draw();
    }
}

void Ui::paint(const std::function<void()>& page) {
    ev = {};
    drawing = true;
    run(page);
    drawing = false;
    again_ = false;
}

Id Ui::hitTest(float x, float y) const {
    for (size_t i = hits_.size(); i-- > modalStart_;)
        if (hits_[i].r.contains(x, y)) return hits_[i].enabled ? hits_[i].id : 0;
    return 0;
}

bool Ui::mouseMove(float x, float y) {
    mx_ = x;
    my_ = y;
    Id was = hot_;
    hot_ = hitTest(x, y);
    hotHand_ = hotText_ = false;
    for (const Hit& h : hits_)
        if (h.id == hot_) hotHand_ = h.hand, hotText_ = h.text;
    return hot_ != was;
}

void Ui::setFocus(Id id, bool byKeyboard) {
    focus_ = id;
    focusVisible_ = byKeyboard;
}

void Ui::clearFocus() {
    focus_ = editId_ = commitId_ = 0;
    popup_ = 0;
}

void Ui::moveFocus(bool back) {
    std::vector<Id> order;
    for (size_t i = modalStart_; i < hits_.size(); ++i)
        if (hits_[i].focusable && hits_[i].enabled) order.push_back(hits_[i].id);
    if (order.empty()) return;
    auto it = std::find(order.begin(), order.end(), focus_);
    size_t n = order.size(), i;
    if (it == order.end()) i = back ? n - 1 : 0;
    else i = (static_cast<size_t>(it - order.begin()) + (back ? n - 1 : 1)) % n;
    setFocus(order[i], true);
    for (const Hit& h : hits_)
        if (h.id == focus_ && h.text) wantFocus_ = h.id;
    reveal_ = {0, 0, -1, 0};  // filled in by area() when the focused widget is met
}

void Ui::dispatch(const InputEvent& e, const std::function<void()>& page) {
    auto pass = [&] {
        run(page);
        clicked_ = commitId_ = 0;
        ev = {};
    };
    auto commit = [&] {
        if (!editId_) return;
        commitId_ = editId_;
        commitText_ = edit_;
        editId_ = 0;
        pass();
    };

    switch (e.type) {
        case InputEvent::Press: {
            Id id = hitTest(e.x, e.y);
            if (editId_ && id != editId_) commit();
            active_ = id;
            setFocus(id, false);
            break;
        }
        case InputEvent::Click:
            clicked_ = hitTest(e.x, e.y) == active_ ? active_ : 0;
            active_ = 0;
            break;
        case InputEvent::KeyDown:
            if (e.vk == VK_TAB) {
                commit();
                popup_ = 0;
                moveFocus(e.shift);
            } else if (e.vk == VK_ESCAPE && popup_) {
                popup_ = 0;
            } else if (e.vk == VK_RETURN && editId_) {
                commitId_ = editId_;
                commitText_ = edit_;
                editId_ = 0;
            } else if ((e.vk == VK_RETURN || e.vk == VK_SPACE) && !editId_ && focus_ && focusVisible_) {
                clicked_ = focus_;
            }
            break;
        case InputEvent::Wheel:
            for (size_t i = scrolls_.size(); i-- > 0;) {
                Scroll& s = scroll_[scrolls_[i].id];
                float max = std::max(0.f, s.content - s.view);
                float next = std::clamp(s.offset - e.wheel * 96, 0.f, max);
                if (!scrolls_[i].view.contains(e.x, e.y) || next == s.offset) continue;
                if (popup_ == 0) s.offset = next;
                break;
            }
            break;
        default: break;
    }
    ev = e;
    again_ = false;
    pass();
    for (int i = 0; i < 4; ++i) {
        again_ = false;
        run(page);
        if (!again_) break;
    }
    if (mx_ >= 0) mouseMove(mx_, my_);
}

// ---- Areas -------------------------------------------------------------------

bool Ui::area(Id id, Rect r, bool enabled, bool focusable) {
    if (!disabled_.empty() && disabled_.back()) enabled = false;
    hits_.push_back({id, r.clippedTo(clip()), focusable, enabled, enabled, false});
    if (focus_ == id && reveal_.w < 0) reveal_ = open_.empty() ? Rect{} : r;
    return enabled && clicked(id);
}

void Ui::focusRing(Id id, Rect r, float radius) {
    if (drawing && focusVisible_ && focus_ == id) g.stroke(r.inset(-3, -3), theme.accentText, 2, radius + 3);
}

void Ui::modal() { modalStart_ = hits_.size(); }

void Ui::pushDisabled(bool disabled) {
    disabled_.push_back(disabled || (!disabled_.empty() && disabled_.back()));
    if (drawing) g.setOpacity(disabled_.back() ? 0.4f : 1);
}
void Ui::popDisabled() {
    disabled_.pop_back();
    if (drawing) g.setOpacity(!disabled_.empty() && disabled_.back() ? 0.4f : 1);
}

// ---- Text and icons ------------------------------------------------------------

float Ui::textHeight(const std::string& s, float width, TextStyle st) {
    st.wrap = true;
    return s.empty() ? 0 : g.measure(s, st, width).height;
}

float Ui::label(const std::string& s, float x, float y, float width, Color c, TextStyle st) {
    st.wrap = true;
    float h = textHeight(s, width, st);
    if (drawing) g.text(s, {x, y, width, h}, c, st);
    return h;
}

void Ui::icon(const char* path, Rect r, Color c, float stroke) {
    if (drawing) g.path(path, r, 0, 0, 24, 24, c, stroke);
}

// ---- Widgets -------------------------------------------------------------------

bool Ui::button(Id id, Rect r, const std::string& s, ButtonKind kind, bool enabled, float size) {
    bool hit = area(id, r, enabled);
    if (drawing) {
        bool off = !enabled;
        if (off) g.setOpacity(0.45f);
        bool hot = isHot(id) && enabled;
        Color back = hot ? theme.hover : theme.input, ink = theme.ink;
        if (kind == ButtonKind::Primary) back = theme.accent, ink = theme.onAccent;
        if (kind == ButtonKind::Danger) back = hot ? rgb(0xB8241A) : theme.red, ink = rgb(0xFFFFFF);
        g.fill(r, back, 8);
        if (kind == ButtonKind::Primary && hot) g.fill(r, 0x18FFFFFF, 8);
        g.text(s, r.inset(6, 0), ink, {size, kind != ButtonKind::Choice}, Align::Center);
        if (off) g.setOpacity(!disabled_.empty() && disabled_.back() ? 0.4f : 1);
    }
    focusRing(id, r);
    return hit;
}

bool Ui::iconButton(Id id, Rect r, const char* path, bool enabled, bool on, float size) {
    bool hit = area(id, r, enabled);
    if (drawing) {
        if (!enabled) g.setOpacity(0.45f);
        if (isHot(id)) g.fill(r, theme.hover, 8);
        icon(path, {r.x + (r.w - size) / 2, r.y + (r.h - size) / 2, size, size}, on ? theme.accentText : theme.ink);
        if (!enabled) g.setOpacity(1);
    }
    focusRing(id, r);
    return hit;
}

bool Ui::checkbox(Id id, float x, float y, float width, const std::string& s, bool on, bool enabled, bool bold, Color color) {
    TextStyle st{bold && color ? 16.f : 15.f, bold};
    float w = std::min(width, 30 + widthOf(s, st));
    bool hit = area(id, {x, y, w, 36}, enabled);
    Rect box{x, y + 8, 20, 20};
    if (drawing) {
        g.fill(box, on ? theme.accent : isHot(id) ? theme.hover : theme.input, 3);
        if (on) g.path("M5 12.5L10 17.5L19 7", box, 0, 0, 24, 24, theme.onAccent, 3);
        else g.stroke(box, theme.muted, 1, 3);
        g.text(s, {x + 30, y, width - 30, 36}, color ? color : theme.ink, st);
    }
    focusRing(id, box, 3);
    return hit;
}

bool Ui::radio(Id id, float x, float y, float width, const std::string& s, bool on) {
    float w = std::min(width, 30 + widthOf(s));
    bool hit = area(id, {x, y, w, 36});
    if (drawing) {
        g.circle(x + 10, y + 18, 10, isHot(id) ? theme.hover : theme.input);
        g.ring(x + 10, y + 18, 9.5f, on ? theme.accent : theme.muted, on ? 2.f : 1.f);
        if (on) g.circle(x + 10, y + 18, 5.5f, theme.accent);
        g.text(s, {x + 30, y, width - 30, 36}, theme.ink, {15});
    }
    focusRing(id, {x, y + 8, 20, 20}, 10);
    return hit;
}

float Ui::segmentsWidth(const std::vector<std::string>& items) {
    float w = 6;
    for (const auto& s : items) w += widthOf(s, {15, true}) + 28;
    return w;
}

int Ui::segments(Id id, float x, float y, float maxWidth, const std::vector<std::string>& items, int selected, float* height, bool enabled, bool rightAligned) {
    float total = segmentsWidth(items);
    bool stacked = total > maxWidth + 0.5f;
    float w = stacked ? maxWidth : total;
    if (rightAligned) x -= w;
    float h = stacked ? 6 + 40 * static_cast<float>(items.size()) : 46;
    if (height) *height = h;
    if (drawing) g.fill({x, y, w, h}, theme.input, 10);
    int result = -1;
    float cx = x + 3, cy = y + 3;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        const std::string& s = items[static_cast<size_t>(i)];
        float iw = stacked ? w - 6 : widthOf(s, {15, true}) + 28;
        Rect r{cx, cy, iw, 40};
        Id item = combine(id, static_cast<uint32_t>(i));
        if (area(item, r, enabled) && i != selected) result = i;
        if (drawing) {
            bool on = i == selected;
            if (on) g.fill(r, theme.accent, 8);
            g.text(s, r.inset(stacked ? 8.f : 4.f, 0), on ? theme.onAccent : isHot(item) ? theme.ink : theme.muted, {15, on}, Align::Center);
        }
        focusRing(item, r);
        if (stacked) cy += 40;
        else cx += iw;
    }
    return result;
}

float Ui::selectWidth(const std::vector<std::string>& items) {
    float w = 0;
    for (const auto& s : items) w = std::max(w, widthOf(s));
    return w + 46;
}

int Ui::select(Id id, Rect r, const std::vector<std::string>& items, int selected) {
    int result = -1;
    bool closer = clicked(combine(id, 9999));
    if (area(id, r)) popup_ = popup_ == id ? 0 : id;
    else if (closer) popup_ = 0;
    for (int i = 0; i < static_cast<int>(items.size()); ++i) {
        if (!clicked(combine(id, static_cast<uint32_t>(i)))) continue;
        popup_ = 0;
        setFocus(id, focusVisible_);
        if (i != selected) result = i;
    }
    if (ev.type == InputEvent::KeyDown && focus_ == id && !popup_) {
        if (ev.vk == VK_DOWN && selected + 1 < static_cast<int>(items.size())) result = selected + 1;
        if (ev.vk == VK_UP && selected > 0) result = selected - 1;
    }
    if (drawing) {
        g.fill(r, isHot(id) ? theme.hover : theme.input, 8);
        g.stroke(r, theme.line, 1, 8);
        const std::string& s = items[static_cast<size_t>(std::clamp(selected, 0, static_cast<int>(items.size()) - 1))];
        g.text(s, {r.x + 13, r.y, r.w - 42, r.h}, theme.ink, {15});
        icon("M6 9l6 6l6 -6", {r.right() - 26, r.y + (r.h - 16) / 2, 16, 16}, theme.ink, 2.5f);
    }
    focusRing(id, r);
    if (popup_ == id) {
        overlay([=, this] {
            RECT rc;
            GetClientRect(window, &rc);
            float bottom = static_cast<float>(rc.bottom) * 96 / g.dpi();
            Rect full{0, 0, static_cast<float>(rc.right) * 96 / g.dpi(), bottom};
            float w = std::max(r.w, selectWidth(items) - 10), h = 8 + 40 * static_cast<float>(items.size());
            Rect p{std::min(r.x, full.w - w - 8), r.bottom() + 4, w, h};
            if (p.bottom() > bottom - 4) p.y = std::max(4.f, r.y - h - 4);
            area(combine(id, 9999), full, true, false);
            hits_.back().hand = false;
            if (drawing) {
                g.fill(p.inset(-1, -1), theme.line, 9);
                g.fill(p, theme.panel, 8);
            }
            for (int i = 0; i < static_cast<int>(items.size()); ++i) {
                Rect o{p.x + 4, p.y + 4 + 40 * static_cast<float>(i), p.w - 8, 40};
                Id oid = combine(id, static_cast<uint32_t>(i));
                area(oid, o);
                if (drawing) {
                    if (isHot(oid) || i == selected) g.fill(o, isHot(oid) ? theme.hover : theme.input, 6);
                    g.text(items[static_cast<size_t>(i)], o.inset(10, 0), i == selected ? theme.accentText : theme.ink, {15, i == selected});
                }
                focusRing(oid, o, 4);
            }
        });
    }
    return result;
}

bool Ui::slider(Id id, Rect r, int& value, int lo, int hi, const std::vector<int>& marks) {
    area(id, {r.x, r.y, r.w, 44});
    int before = value;
    const float thumb = 20;
    if (active_ == id && (ev.type == InputEvent::Press || ev.type == InputEvent::Drag)) {
        float f = (ev.x - r.x - thumb / 2) / (r.w - thumb);
        value = static_cast<int>(std::lround(static_cast<float>(lo) + f * static_cast<float>(hi - lo)));
    }
    if (ev.type == InputEvent::KeyDown && focus_ == id) {
        if (ev.vk == VK_LEFT || ev.vk == VK_DOWN) --value;
        if (ev.vk == VK_RIGHT || ev.vk == VK_UP) ++value;
        if (ev.vk == VK_PRIOR) value += 10;
        if (ev.vk == VK_NEXT) value -= 10;
        if (ev.vk == VK_HOME) value = lo;
        if (ev.vk == VK_END) value = hi;
    }
    value = std::clamp(value, lo, hi);
    auto at = [&](int v) { return r.x + thumb / 2 + (r.w - thumb) * static_cast<float>(v - lo) / static_cast<float>(hi - lo); };
    if (drawing) {
        float x = at(value);
        g.fill({r.x, r.y + 12, r.w, 20}, theme.hover);
        g.gradient({r.x, r.y + 12, x - r.x, 20});
        Rect t{x - thumb / 2, r.y + 5, thumb, 34};
        g.fill(t.inset(-1, -1), 0x66000000);
        g.fill(t, rgb(0xFFFFFF));
        for (int m : marks) g.text(std::to_string(m), {at(m) - 25, r.y + 44, 50, 20}, theme.muted, {13}, Align::Center);
        focusRing(id, t, 2);
    }
    return value != before;
}

// ---- Text input ---------------------------------------------------------------

void Ui::editKey(std::string& value, size_t maxChars) {
    auto erase = [&] {
        if (!selectAll_) return false;
        edit_.clear();
        caret_ = 0;
        selectAll_ = false;
        return true;
    };
    auto insert = [&](const std::wstring& s) {
        erase();
        for (wchar_t c : s) {
            if (c < 0x20 || c == 0x7F || edit_.size() >= maxChars) continue;
            edit_.insert(caret_++, 1, c);
        }
    };
    if (ev.type == InputEvent::Char) insert(std::wstring(1, ev.ch));
    if (ev.type == InputEvent::KeyDown) {
        switch (ev.vk) {
            case VK_BACK: if (!erase() && caret_ > 0) edit_.erase(--caret_, 1); break;
            case VK_DELETE: if (!erase() && caret_ < edit_.size()) edit_.erase(caret_, 1); break;
            case VK_LEFT: caret_ = selectAll_ ? 0 : caret_ ? caret_ - 1 : 0; selectAll_ = false; break;
            case VK_RIGHT: caret_ = selectAll_ ? edit_.size() : std::min(caret_ + 1, edit_.size()); selectAll_ = false; break;
            case VK_HOME: caret_ = 0; selectAll_ = false; break;
            case VK_END: caret_ = edit_.size(); selectAll_ = false; break;
            case 'A': if (ev.ctrl) selectAll_ = true; break;
            case 'C':
            case 'X':
                if (ev.ctrl && !edit_.empty() && OpenClipboard(window)) {
                    EmptyClipboard();
                    size_t bytes = (edit_.size() + 1) * sizeof(wchar_t);
                    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
                        memcpy(GlobalLock(mem), edit_.c_str(), bytes);
                        GlobalUnlock(mem);
                        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
                    }
                    CloseClipboard();
                    if (ev.vk == 'X') { selectAll_ = true; erase(); }
                }
                break;
            case 'V':
                if (ev.ctrl && OpenClipboard(window)) {
                    if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
                        if (auto* s = static_cast<const wchar_t*>(GlobalLock(h))) {
                            insert(std::wstring(s).substr(0, 1000));
                            GlobalUnlock(h);
                        }
                    CloseClipboard();
                }
                break;
        }
    }
    value = utf8(edit_);
}

bool Ui::textField(Id id, Rect r, std::string& value, bool enabled, bool* committed, size_t maxChars) {
    area(id, r, enabled);
    hits_.back().text = hits_.back().enabled;
    hits_.back().hand = false;
    const TextStyle st{15};
    if (committed) *committed = false;
    bool changed = false;
    if (commitId_ == id) {
        value = utf8(commitText_);
        if (committed) *committed = true;
        changed = true;
    }
    bool press = ev.type == InputEvent::Press && active_ == id;
    if (enabled && ((press && editId_ != id) || wantFocus_ == id)) {
        wantFocus_ = 0;
        editId_ = id;
        focus_ = id;
        edit_ = wide(value);
        caret_ = edit_.size();
        selectAll_ = true;
    } else if (press) {
        selectAll_ = false;
        caret_ = std::min<size_t>(g.caretIndex(utf8(edit_), st, ev.x - r.x - 13), edit_.size());
    } else if (editId_ == id && (ev.type == InputEvent::Char || ev.type == InputEvent::KeyDown)) {
        std::string before = value;
        editKey(value, maxChars);
        changed = value != before;
    }
    if (drawing) {
        bool on = editId_ == id;
        if (!enabled) g.setOpacity(0.45f);
        g.fill(r, theme.input, 8);
        g.stroke(r, on ? theme.accent : theme.line, on ? 1.5f : 1.f, 8);
        std::string s = on ? utf8(edit_) : value;
        Rect inner{r.x + 13, r.y, r.w - 26, r.h};
        if (on) {
            float caret = g.caretX(s, st, static_cast<UINT32>(caret_)), shift = std::max(0.f, caret - inner.w + 2);
            g.pushClip(inner.inset(-2, 2));
            if (selectAll_ && !s.empty()) g.fill({inner.x - 2, r.y + 11, widthOf(s) + 3, r.h - 22}, (theme.accent & 0xFFFFFF) | 0x66000000, 2);
            g.text(s, {inner.x - shift, r.y, 5000, r.h}, theme.ink, st);
            g.fill({inner.x + caret - shift, r.y + 11, 1.2f, r.h - 22}, theme.ink);
            g.popClip();
        } else {
            g.text(s, inner, theme.ink, st);
        }
        if (!enabled) g.setOpacity(!disabled_.empty() && disabled_.back() ? 0.4f : 1);
    }
    return changed;
}

// ---- Panels and scrolling -------------------------------------------------------

float Ui::naturalHeight(Id id) const {
    auto it = heights_.find(id);
    return it == heights_.end() ? 0 : it->second;
}

Ui::Panel Ui::beginPanel(Id id, float x, float y, float w, float minH, Color border, float padX, float padY) {
    float h = std::max(naturalHeight(id), minH);
    if (drawing) {
        g.fill({x, y, w, h}, theme.panel, 12);
        if (border) g.stroke({x, y, w, h}, border, 2, 11);
    }
    return {id, x, y, w, minH, x + padX, y + padY, w - 2 * padX};
}

float Ui::endPanel(Panel& p, float contentBottom, float padY) {
    float h = contentBottom + padY - p.y;
    float& known = heights_[p.id];
    if (std::fabs(known - h) > 0.5f) {
        known = h;
        again_ = true;
    }
    return p.y + std::max(h, p.minH);
}

float Ui::beginScroll(Id id, Rect view) {
    scrolls_.push_back({id, view});
    clips_.push_back(view.clippedTo(clip()));
    if (drawing) g.pushClip(clips_.back());
    Scroll& s = scroll_[id];
    s.view = view.h;
    open_.push_back(scrolls_.size() - 1);
    return view.y - s.offset;
}

void Ui::endScroll(float contentBottom) {
    ScrollFrame f = scrolls_[open_.back()];
    open_.pop_back();
    Scroll& s = scroll_[f.id];
    s.content = contentBottom - (f.view.y - s.offset);
    float max = std::max(0.f, s.content - s.view), offset = s.offset;
    if (reveal_.w > 0) {
        if (reveal_.y - 8 < f.view.y) offset -= f.view.y - reveal_.y + 8;
        else if (reveal_.bottom() + 8 > f.view.bottom()) offset += reveal_.bottom() + 8 - f.view.bottom();
        reveal_ = {};
    }
    offset = std::clamp(offset, 0.f, max);
    if (offset != s.offset) {
        s.offset = offset;
        again_ = true;
    }
    if (drawing) {
        g.popClip();
        if (max > 0) {
            float h = std::max(28.f, f.view.h * f.view.h / s.content);
            float y = f.view.y + (f.view.h - h) * (s.offset / max);
            g.fill({f.view.right() - 7, y + 2, 4, h - 4}, theme.line, 2);
        }
    }
    clips_.pop_back();
}

}  // namespace mf
