// SPDX-License-Identifier: GPL-3.0-only
// Everything the user sees. Each function lays out, draws and reacts.
#include <algorithm>
#include <cmath>

#include "../core/field.h"
#include "../platform/keys.h"
#include "../platform/system.h"
#include "../version.h"
#include "app.h"

namespace mf {
namespace {

constexpr float kGap = 16, kHeader = 60, kSide = 236;
constexpr TextStyle kSmall{13.5f}, kBold{15, true};
const char* const kLanguages[] = {"English", "Türkçe", "Español", "Русский"};
const char* const kLangCodes[] = {"EN", "TR", "ES", "RU"};
constexpr uint32_t kAccents[] = {0xFF8A1F, 0x4DA3FF, 0xB18CFF, 0xFF6FAE, 0x2FCFC0, 0x9A9A9A};

constexpr char kUser[] = "M8 8A4 4 0 1 1 16 8A4 4 0 1 1 8 8M4 21C5 16 8 14 12 14C16 14 19 16 20 21";
constexpr char kMoon[] = "M20 14.5A8.5 8.5 0 0 1 9.5 4A8.5 8.5 0 1 0 20 14.5Z";
constexpr char kSun[] = "M8 12A4 4 0 1 1 16 12A4 4 0 1 1 8 12M12 2V5M12 19V22M2 12H5M19 12H22M5 5L7 7M17 17L19 19M5 19L7 17M17 7L19 5";
constexpr char kBell[] = "M6 17V11A6 6 0 0 1 18 11V17L20 18H4ZM10 21H14";
constexpr char kGrid[] = "M4 4H10V10H4ZM14 4H20V10H14ZM4 14H10V20H4ZM14 14H20V20H14Z";
constexpr char kHelp[] = "M2.5 12A9.5 9.5 0 1 1 21.5 12A9.5 9.5 0 1 1 2.5 12M9 9.5A3 3 0 1 1 13 12.3C12.3 12.6 12 13.1 12 14M12 17V17.5";
constexpr char kImport[] = "M12 3V15M7 10L12 15L17 10M4 20H20";
constexpr char kExport[] = "M12 15V3M7 8L12 3L17 8M4 20H20";
constexpr char kPlus[] = "M12 4V20M4 12H20";
constexpr char kTrash[] = "M4 6H20M9 6V3H15V6M6 6L7 21H17L18 6";
constexpr char kUp[] = "M12 20V4M6 10L12 4L18 10";
constexpr char kDown[] = "M12 4V20M6 14L12 20L18 14";
constexpr char kCross[] = "M5 5L19 19M19 5L5 19";
constexpr char kLogo[] =
    "M151 298H460L630 508L801 298H1109L884 559L629 992L378 559ZM378 559H190L629 992M884 559H1071L629 992";

}  // namespace

Theme App::theme() const {
    static const uint32_t darkText[] = {0xFF9A3D, 0x6FB4FF, 0xC0A2FF, 0xFF8ABD, 0x4FDCCF, 0xF3F3F3};
    static const uint32_t lightText[] = {0xA34700, 0x0A5CB8, 0x6A3FD0, 0xB01F63, 0x0B6F66, 0x161616};
    size_t a = static_cast<size_t>(s_.accent);
    bool white = s_.accent == Accent::White;
    if (s_.lightTheme)
        return {rgb(0xEFEFED), rgb(0xFFFFFF), rgb(0xFFFFFF), rgb(0xECECEA), rgb(0xDFDFDC), rgb(0xC9C9C5), rgb(0x161616), rgb(0x5A5A5A),
                rgb(white ? 0x161616 : kAccents[a]), rgb(lightText[a]), rgb(white ? 0xFFFFFF : 0x141414),
                rgb(0x855C00), rgb(0xC0231A), rgb(0xD92D20), rgb(0x14894A)};
    return {rgb(0x111111), rgb(0x181818), rgb(0x1D1D1D), rgb(0x2A2A2A), rgb(0x343434), rgb(0x3A3A3A), rgb(0xF3F3F3), rgb(0xB0B0B0),
            rgb(white ? 0xF3F3F3 : kAccents[a]), rgb(darkText[a]), rgb(0x141414),
            rgb(0xFFD24A), rgb(0xFF7B72), rgb(0xD92D20), rgb(0x3DDC84)};
}

// ---- Texts -----------------------------------------------------------------------

std::string App::buttonName(uint16_t b) const {
    if (b == MouseLeft) return t(Str::left);
    if (b == MouseRight) return t(Str::right);
    if (b == MouseMiddle) return t(Str::middle);
    return keyName(mouseKey(b));
}

std::string App::actionName(Key key) const {
    if (key.type == Key::Mouse) return key.code <= MouseMiddle ? t(Str::kMouse) + " " + buttonName(key.code) : buttonName(key.code);
    return keyName(key);
}

// Where a background click goes, as shares of the game window.
std::string App::spotText(const Step& s) const { return "X " + num(s.x * 100, 0) + "%, Y " + num(s.y * 100, 0) + "%"; }

std::string App::stepText(const Step& s, bool background) const {
    static const Str dirs[] = {Str::mL, Str::mR, Str::mU, Str::mD};
    std::string x;
    switch (s.type) {
        case StepType::HoldKey: x = t(background ? Str::sPress : Str::sKey) + ": " + keyName(s.key); break;
        case StepType::Click:
            x = t(Str::sClick) + ": " + buttonName(s.key.code);
            if (s.x >= 0) x += " (" + spotText(s) + ")";
            break;
        case StepType::Move: x = t(Str::sMove) + ": " + t(dirs[static_cast<int>(s.dir)]); break;
        case StepType::Wait: x = t(Str::sWait); break;
    }
    if (background && (s.type == StepType::Click || s.type == StepType::HoldKey)) return x;
    return x + ", " + num(s.seconds, 2) + " " + t(Str::s);
}

// The second line of an Auto-Farm step.
std::string App::stepTiming(const Step& s) const {
    std::string x = s.seconds > kTapSeconds ? fill(t(Str::stepHold), num(s.seconds, 2)) : t(Str::stepTap);
    return s.after > 0 ? x + ", " + fill(t(Str::stepThen), num(s.after, 2)) : x;
}

std::string App::statusText(Tool tool, const ToolStatus& st) const {
    const WindowLock& lock = s_.profile().lock;
    if (tool == Tool::Background) {
        const BackgroundConfig& b = background();
        if (st.hint == Hint::GameClosed) return t(Str::backClosed);
        if (st.hint == Hint::FieldDone) return t(b.work == FieldWork::Harvest ? Str::fieldDoneBreak : b.work == FieldWork::Collect ? Str::fieldDoneCollect : Str::fieldDone);
        if (st.hint == Hint::FieldNoPlace) return t(Str::fieldNoPlace);
        if (st.hint == Hint::FieldLook) return t(Str::fieldLook);
        if (st.hint == Hint::FieldOutside) return t(Str::fieldOutside);
        if (st.hint == Hint::FieldStuck) return t(Str::fieldStuck);
        if (st.hint == Hint::GameBlocked) return fill(t(Str::backAdmin), b.exe);
        if (st.state == RunState::Off) {
            if (refused_ == static_cast<int>(tool)) {
                std::string problem = backgroundProblem();
                if (!problem.empty()) return problem;
            }
            if (int done = b.onField() ? engine_->fieldLeftAt() : 0) return fill(t(Str::fieldLeft), std::to_string(done) + " / " + std::to_string(b.columns * b.rows));
            bool untried = b.tried == BackgroundConfig::Untried && !tryAsk_ && !b.exe.empty() && b.onSteps() && b.firstAction();
            return t(Str::ready) + (untried ? ". " + t(Str::tryFirst) : "");
        }
        if (st.hint == Hint::GameMinimized) return t(Str::backMin);
        if (st.hint == Hint::GameMenu) return t(Str::backMenu);
        if (st.state == RunState::Waiting) return t(Str::backFront);
        if (b.hold) return t(Str::running) + ", " + t(Str::holding) + ", " + formatClock(st.seconds);
        if (b.onField()) return t(Str::running) + ", " + t(Str::blockN) + " " + std::to_string(std::max(1LL, st.count)) + " / " + std::to_string(b.columns * b.rows) + ", " + formatClock(st.seconds);
        if (st.macroId == kTryRun) return st.count == 0 ? t(Str::tryGo) : t(Str::tryRun) + " " + std::to_string(st.count) + " / " + std::to_string(kTryCount);
        return t(Str::running) + ", " + t(Str::loopN) + " " + std::to_string(st.count) + ", " + formatClock(st.seconds);
    }
    if (st.state == RunState::Off) {
        if (refused_ != static_cast<int>(tool) || !lock.on) return t(Str::ready);
        return lock.exe.empty() ? t(Str::refusedNone) : fill(t(Str::refused), lockedGame());
    }
    if (st.state == RunState::Waiting) return lock.on ? fill(t(Str::waitLock), lockedGame()) : t(Str::waitWin);
    if (adminFront_) return t(Str::adminStatus);
    std::string x = t(Str::running);
    if (tool == Tool::Mouse) {
        if (s_.profile().mouse.holdButton) return x + ", " + t(Str::holding);
        return x + ", " + std::to_string(st.count) + " " + t(Str::clicks);
    }
    if (tool == Tool::Keyboard)
        if (const Macro* m = s_.profile().keyboard.find(st.macroId)) x += " (" + m->name + ")";
    return x + ", " + t(Str::loopN) + " " + std::to_string(st.count) + ", " + formatClock(st.seconds);
}

// ---- Shared parts ------------------------------------------------------------------

void App::logo(Rect r, float stroke) {
    if (ui_.drawing) gfx_.path(kLogo, r, 85, 255, 1090, 800, ui_.theme.ink, stroke);
}

float App::heading(const std::string& s, float x, float y, float w) { return ui_.label(s, x, y, w, ui_.theme.accentText, {16, true}); }

float App::keyButtonWidth(Key key, Str whenEmpty) {
    float w = std::max(ui_.widthOf(t(Str::press), kBold), ui_.widthOf(key ? keyName(key) : t(whenEmpty), kBold));
    return std::max(150.f, w + 34);
}

bool App::keyButton(Id id, Rect r, Key key, Listen target, Str whenEmpty) {
    bool hit = ui_.area(id, r), on = listen_ == target;
    if (ui_.drawing) {
        gfx_.fill(r, ui_.isHot(id) ? ui_.theme.hover : ui_.theme.input, 8);
        if (on) gfx_.stroke(r, ui_.theme.accent, 1.5f, 8);
        else if (key) gfx_.stroke(r, ui_.theme.line, 1.5f, 8);
        else gfx_.stroke(r, ui_.theme.warn, 1.5f, 8, true);
        gfx_.text(on ? t(Str::press) : key ? keyName(key) : t(whenEmpty), r.inset(8, 0), on ? ui_.theme.accentText : ui_.theme.ink, kBold, Align::Center);
    }
    ui_.focusRing(id, r);
    if (hit) listen(target);
    return hit;
}

bool App::number(Id id, Rect r, double& value, double lo, double hi, int decimals, bool enabled) {
    std::string s = num(value, decimals);
    bool committed = false;
    double v, before = value;
    if (ui_.textField(id, r, s, enabled, &committed, 12) && parseNumber(s, v)) {
        double scale = std::pow(10.0, decimals);
        v = std::round(v * scale) / scale;
        if (committed) value = clampTo(v, lo, hi);
        else if (v >= lo && v <= hi) value = v;
    }
    if (value == before) return false;
    touched();
    return true;
}

bool App::number(Id id, Rect r, int& value, int lo, int hi, bool enabled) {
    double v = value;
    bool changed = number(id, r, v, lo, hi, 0, enabled);
    value = static_cast<int>(v);
    return changed;
}

// ---- Frame ----------------------------------------------------------------------------

void App::frame() {
    RECT rc;
    GetClientRect(window_, &rc);
    float w = static_cast<float>(rc.right) * 96 / gfx_.dpi(), h = static_cast<float>(rc.bottom) * 96 / gfx_.dpi();

    Rect view{kSide, kHeader, w - kSide, h - kHeader};
    float y = ui_.beginScroll(makeId("main"), view) + 22;
    float x = view.x + 26, cw = view.w - 52;
    if (engine_ && engine_->activeInFront() > 1) {
        TextStyle st{15, true};
        float th = ui_.textHeight(t(Str::multi), cw - 32, st);
        if (ui_.drawing) {
            gfx_.fill({x, y, cw, th + 24}, ui_.theme.panel, 10);
            gfx_.stroke({x, y, cw, th + 24}, ui_.theme.red, 1.5f, 10);
        }
        ui_.label(t(Str::multi), x + 16, y + 12, cw - 32, ui_.theme.bad, st);
        y += th + 24 + kGap;
    }
    switch (page_) {
        case Page::Mouse: y = mousePage(x, y, cw); break;
        case Page::Keyboard: y = keyboardPage(x, y, cw); break;
        case Page::AntiAfk: y = antiAfkPage(x, y, cw); break;
        case Page::Background: y = backgroundPage(x, y, cw); break;
        case Page::Profiles: y = profilesPage(x, y, cw); break;
        case Page::Settings: y = settingsPage(x, y, cw); break;
        case Page::Devices: y = devicesPage(x, y, cw); break;
    }
    ui_.endScroll(y + 28);

    sidebar(h);
    header(w);
    if (dialog_ != Dialog::None) dialogs(w, h);
    windowButtons(w);
    if (ui_.drawing && !toast_.empty())
        ui_.overlay([=, this] {
            float tw = std::min(560.f, ui_.widthOf(toast_, {15}) + 36), th = ui_.textHeight(toast_, tw - 36, {15}) + 24;
            Rect r{(w - tw) / 2, h - 28 - th, tw, th};
            gfx_.fill(r, ui_.theme.ink, 10);
            ui_.label(toast_, r.x + 18, r.y + 12, tw - 36, ui_.theme.bg);
        });
}

void App::header(float w) {
    if (ui_.drawing) {
        gfx_.fill({0, 0, w, kHeader}, ui_.theme.bar);
        gfx_.fill({0, kHeader - 1, w, 1}, ui_.theme.line);
    }
    logo({16, 9, 57, 42}, 36);
    if (ui_.drawing) gfx_.text("MiniFix", {83, 0, 90, kHeader - 1}, ui_.theme.ink, {20, true});

    float x = 176;
    bool toolPage = page_ == Page::Mouse || page_ == Page::Keyboard || page_ == Page::AntiAfk || page_ == Page::Background;
    auto tab = [&](const char* id, Str s, bool on, Page target) {
        float tw = ui_.widthOf(t(s)) + 28;
        Rect r{x, 0, tw, kHeader};
        if (ui_.area(makeId(id), r)) go(target);
        if (ui_.drawing) {
            gfx_.text(t(s), r, on || ui_.isHot(makeId(id)) ? ui_.theme.ink : ui_.theme.muted, {15}, Align::Center);
            if (on) gfx_.fill({x, kHeader - 3, tw, 3}, ui_.theme.accent);
        }
        ui_.focusRing(makeId(id), r.inset(3, 8));
        x += tw + 6;
    };
    tab("tab.tools", Str::tools, toolPage, lastTool_);
    tab("tab.profiles", Str::profiles, page_ == Page::Profiles, Page::Profiles);
    tab("tab.settings", Str::settings, page_ == Page::Settings, Page::Settings);

    // From the right edge to the left.
    float r = w - 3 * 46 - 8;
    r -= 70;
    int lang = ui_.select(makeId("lang"), {r, 8, 70, 44}, {kLangCodes, kLangCodes + 4}, static_cast<int>(s_.lang));
    if (lang >= 0) { s_.lang = static_cast<Lang>(lang); touched(); }

    float pw = ui_.widthOf(t(Str::panic), kBold) + 52;
    r -= pw + 6;
    Rect p{r, 10, pw, 40};
    if (ui_.area(makeId("panic"), p)) panic();
    if (ui_.drawing) {
        gfx_.fill(p, ui_.isHot(makeId("panic")) ? rgb(0xB8241A) : ui_.theme.red, 8);
        gfx_.fill({p.x + 16, p.y + 14, 12, 12}, rgb(0xFFFFFF), 2);
        gfx_.text(t(Str::panic), {p.x + 38, p.y, pw - 40, 40}, rgb(0xFFFFFF), kBold);
    }
    ui_.focusRing(makeId("panic"), p);
    if (ui_.drawing && ui_.isHot(makeId("panic")) && !bell_ && !ui_.popupOpen())
        ui_.overlay([=, this] {
            std::string key = t(Str::hk) + ": " + (s_.panicKey ? keyName(s_.panicKey) : t(Str::none));
            float tw = std::min(260.f, std::max(ui_.widthOf(t(Str::panicTip), kSmall), ui_.widthOf(key, kSmall)) + 2);
            float a = ui_.textHeight(t(Str::panicTip), tw, kSmall), th = a + 4 + ui_.textHeight(key, tw, kSmall);
            Rect b{std::min(p.x + (p.w - tw - 24) / 2, w - tw - 32), p.bottom() + 10, tw + 24, th + 20};
            gfx_.fill({b.x - 1, b.y - 1, b.w + 2, b.h + 2}, ui_.theme.line, 9);
            gfx_.fill(b, ui_.theme.panel, 8);
            ui_.label(t(Str::panicTip), b.x + 12, b.y + 10, tw, ui_.theme.ink, kSmall);
            ui_.label(key, b.x + 12, b.y + 14 + a, tw, ui_.theme.muted, kSmall);
        });

    r -= 50;
    bellRect_ = {r, 8, 44, 44};
    if (ui_.iconButton(makeId("bell"), bellRect_, kBell, true, bell_, 20)) {
        bell_ = !bell_;
        adminSeen_ = loadSeen_ = true;
        if (!newVersion_.empty() && s_.seenVersion != newVersion_) { s_.seenVersion = newVersion_; touched(); }
    }
    bool important = (!adminGame_.empty() && !adminSeen_) || (loadNotice_ != LoadNotice::None && !loadSeen_);
    if (ui_.drawing && (important || (!newVersion_.empty() && s_.seenVersion != newVersion_))) gfx_.circle(r + 31, 21, 4.5f, important ? ui_.theme.red : ui_.theme.accent);
    if (bell_) bellPopup(bellRect_);

    auto sep = [&] { r -= 7; if (ui_.drawing) gfx_.fill({r, 17, 1, 26}, ui_.theme.line); r -= 6; };
    if (r - x > 116) {  // in a narrow window the theme is only on the settings page
        sep();
        r -= 44;
        if (ui_.iconButton(makeId("light"), {r, 8, 44, 44}, kSun, true, s_.lightTheme, 20) && !s_.lightTheme) { s_.lightTheme = true; touched(); }
        r -= 46;
        if (ui_.iconButton(makeId("dark"), {r, 8, 44, 44}, kMoon, true, !s_.lightTheme, 20) && s_.lightTheme) { s_.lightTheme = false; touched(); }
        sep();
    }

    const std::string& name = profile().name;
    float nw = std::min({190.f, ui_.widthOf(name) + 52, r - x - 8});
    if (nw >= 44) {
        Rect q{r - nw, 8, nw, 44};
        if (ui_.area(makeId("profile"), q)) go(Page::Profiles);
        if (ui_.drawing) {
            if (ui_.isHot(makeId("profile"))) gfx_.fill(q, ui_.theme.hover, 8);
            ui_.icon(kUser, {q.x + 13, q.y + 13, 18, 18}, ui_.theme.ink);
            if (nw > 70) gfx_.text(name, {q.x + 39, q.y, nw - 51, 44}, ui_.theme.ink, {15});
        }
        ui_.focusRing(makeId("profile"), q);
    }
}

// Registered last so that the window can be closed while a dialog is open.
void App::windowButtons(float w) {
    float x = w - 3 * 46;
    maxRect_ = {x + 46, 0, 46, kHeader - 1};
    auto button = [&](const char* name, Rect r, const char* path, bool hot, bool close) {
        if (!ui_.drawing) return;
        (void)name;
        if (hot) gfx_.fill(r, close ? rgb(0xC42B1C) : ui_.theme.hover);
        gfx_.path(path, {r.x + 17, r.y + 24, 12, 12}, 0, 0, 12, 12, hot && close ? rgb(0xFFFFFF) : ui_.theme.ink, 1);
    };
    Id min = makeId("win.min"), close = makeId("win.close");
    Rect a{x, 0, 46, kHeader - 1}, c{x + 92, 0, 46, kHeader - 1};
    if (ui_.area(min, a, true, false)) later([this] { ShowWindow(window_, SW_MINIMIZE); });
    if (ui_.area(close, c, true, false)) later([this] { hideToTray(); });
    button("min", a, "M1 6H11", ui_.isHot(min), false);
    button("max", maxRect_, IsZoomed(window_) ? "M3.5 3.5V1.5H10.5V8.5H8.5M1.5 3.5H8.5V10.5H1.5Z" : "M1.5 1.5H10.5V10.5H1.5Z", pointerOnMax_, false);
    button("close", c, "M1 1L11 11M11 1L1 11", ui_.isHot(close), true);
}

void App::sidebar(float h) {
    if (ui_.drawing) {
        gfx_.fill({0, kHeader, kSide, h - kHeader}, ui_.theme.bar);
        gfx_.fill({kSide - 1, kHeader, 1, h - kHeader}, ui_.theme.line);
    }
    static const struct { Tool tool; Str name; Page page; } cards[] = {
        {Tool::Mouse, Str::mouse, Page::Mouse}, {Tool::Keyboard, Str::kb, Page::Keyboard}, {Tool::AntiAfk, Str::afk, Page::AntiAfk}, {Tool::Background, Str::back, Page::Background}};
    float y = kHeader + 16, row = std::min(100.f, (h - 138 - y) / kToolCount), top = (100 - row) / 2;
    for (int i = 0; i < kToolCount; ++i) {
        const auto& c = cards[i];
        Id id = makeId("card", i);
        Rect r{14, y, kSide - 29, row - 12};
        if (ui_.area(id, r)) go(c.page);
        if (ui_.drawing) {
            bool on = page_ == c.page;
            RunState st = engine_->status(c.tool).state;
            if (on || ui_.isHot(id)) gfx_.fill(r, on ? ui_.theme.input : ui_.theme.hover, 12);
            gfx_.stroke(r, on ? ui_.theme.accent : ui_.theme.line, 2, 11);
            gfx_.text(t(c.name), {r.x + 8, r.y + 18 - top, r.w - 16, 26}, ui_.theme.ink, {17, true}, Align::Center);
            std::string s = t(st == RunState::Off ? Str::off : st == RunState::Waiting ? Str::waiting : Str::running);
            float tw = ui_.widthOf(s, {13}), sx = r.x + (r.w - tw - 16) / 2;
            Color col = st == RunState::Off ? ui_.theme.muted : st == RunState::Waiting ? ui_.theme.warn : ui_.theme.ok;
            if (st == RunState::Running) gfx_.circle(sx + 4.5f, r.y + 58 - top, 4.5f, col);
            else gfx_.ring(sx + 4.5f, r.y + 58 - top, 3.75f, col, 1.5f);
            gfx_.text(s, {sx + 16, r.y + 48 - top, tw + 2, 20}, col, {13});
        }
        ui_.focusRing(id, r, 12);
        y += row;
    }

    y = std::max(y, h - 138);
    if (ui_.drawing) gfx_.fill({14, y, kSide - 29, 1}, ui_.theme.line);
    y += 11;
    auto link = [&](const char* id, const char* path, const std::string& s, bool on) {
        Rect r{14, y, kSide - 29, 44};
        bool hit = ui_.area(makeId(id), r);
        if (ui_.drawing) {
            if (on || ui_.isHot(makeId(id))) gfx_.fill(r, ui_.theme.hover, 8);
            ui_.icon(path, {r.x + 10, r.y + 12, 20, 20}, ui_.theme.ink);
            gfx_.text(s, {r.x + 42, r.y, r.w - 50, 44}, ui_.theme.ink, {15});
        }
        ui_.focusRing(makeId(id), r);
        y += 44;
        return hit;
    };
    std::string device = s_.deviceId.empty() ? t(Str::devices) : s_.deviceName.empty() ? t(Str::unkDev) : s_.deviceName;
    if (link("devices", kGrid, device, page_ == Page::Devices)) go(Page::Devices);
    if (link("support", kHelp, t(Str::support), false)) later([this] { openUrl(L"https://github.com/" MINIFIX_REPO "/issues"); });
    if (ui_.drawing) gfx_.text("MiniFix v" MINIFIX_VERSION, {24, y + 6, kSide - 40, 22}, ui_.theme.muted, {13});
}

void App::bellPopup(Rect button) {
    ui_.overlay([=, this] {
        RECT rc;
        GetClientRect(window_, &rc);
        float k = 96 / gfx_.dpi();
        if (ui_.area(makeId("bell.close"), {0, kHeader, static_cast<float>(rc.right) * k, static_cast<float>(rc.bottom) * k}, true, false)) {
            bell_ = false;
            ui_.requestPass();
        }
        float w = 340, x = button.right() - w, y = button.bottom() + 8;
        ui_.area(makeId("bell.body"), {x, y, w, ui_.naturalHeight(makeId("bell.panel"))}, false, false);
        if (ui_.drawing) gfx_.fill({x - 1, y - 1, w + 2, ui_.naturalHeight(makeId("bell.panel")) + 2}, ui_.theme.line, 13);
        auto p = ui_.beginPanel(makeId("bell.panel"), x, y, w, 0, 0, 16, 14);
        float cy = p.cy + heading(t(Str::notif), p.cx, p.cy, p.cw) + 10;
        bool any = false;
        if (!adminGame_.empty()) {
            cy += ui_.label(fill(t(Str::adminGame), adminGame_), p.cx, cy, p.cw, ui_.theme.bad, kBold) + 4;
            cy += ui_.label(t(Str::adminGameD), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 14;
            any = true;
        }
        if (loadNotice_ != LoadNotice::None) {
            bool restored = loadNotice_ == LoadNotice::Restored;
            cy += ui_.label(t(restored ? Str::setBack : Str::setReset), p.cx, cy, p.cw, restored ? ui_.theme.ink : ui_.theme.bad, kBold) + 4;
            cy += ui_.label(t(restored ? Str::setBackD : Str::setResetD), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 14;
            any = true;
        }
        if (!newVersion_.empty()) {
            std::string title = fill(t(Str::newVer), newVersion_);
            float hh = ui_.textHeight(title, p.cw, kBold) + ui_.textHeight(t(Str::newVerD), p.cw, kSmall) + 4;
            Id id = makeId("bell.update");
            if (ui_.area(id, {p.cx - 6, cy - 6, p.cw + 12, hh + 12})) later([this] { openUrl(L"https://github.com/" MINIFIX_REPO "/releases/latest"); });
            if (ui_.drawing && ui_.isHot(id)) gfx_.fill({p.cx - 6, cy - 6, p.cw + 12, hh + 12}, ui_.theme.hover, 8);
            float a = ui_.label(title, p.cx, cy, p.cw, ui_.theme.ink, kBold);
            ui_.label(t(Str::newVerD), p.cx, cy + a + 4, p.cw, ui_.theme.muted, kSmall);
            ui_.focusRing(id, {p.cx - 6, cy - 6, p.cw + 12, hh + 12});
            cy += hh + 14;
            any = true;
        }
        std::vector<std::string> notes;
        const Profile& pr = s_.profile();
        if (!pr.mouse.hotkey) notes.push_back(t(Str::mouse));
        for (const Macro& m : pr.keyboard.macros)
            if (!m.hotkey && notes.size() < 5) notes.push_back(m.name);
        if (!pr.afk.hotkey) notes.push_back(t(Str::afk));
        if (!pr.background.hotkey && !pr.background.exe.empty()) notes.push_back(t(Str::back));
        if (!s_.panicKey) notes.push_back(t(Str::panic));
        for (std::string& n : notes) n += " " + t(Str::nKey);
        if (!pr.lock.on) notes.push_back(t(Str::lockOff));
        for (const std::string& n : notes) cy += ui_.label(n, p.cx, cy, p.cw, ui_.theme.warn, kSmall) + 8;
        if (!any && notes.empty()) cy += ui_.label(t(Str::noNotif), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 8;
        ui_.endPanel(p, cy - 4, 14);
    });
}

// ---- Parts of the tool pages --------------------------------------------------------------

float App::toolHead(Tool tool, float x, float y, float w) {
    static const Str names[] = {Str::mouse, Str::kb, Str::afk, Str::back};
    ToolStatus st = engine_->status(tool);
    bool on = st.state != RunState::Off;
    std::string label = t(on ? Str::stop : Str::start);
    float bw = std::max(130.f, ui_.buttonWidth(label));
    if (ui_.button(makeId("start", static_cast<int>(tool)), {x + w - bw, y + 6, bw, 44}, label, on ? ButtonKind::Danger : ButtonKind::Primary))
        startOrStop(tool);
    // The window lock is why nothing happens: say so and offer to turn it off.
    bool back = tool == Tool::Background;
    bool locked = !back && profile().lock.on && (st.state == RunState::Waiting || (!on && refused_ == static_cast<int>(tool)));
    if (locked) {
        float lw = ui_.buttonWidth(t(Str::unlock));
        bw += lw + 10;
        Rect r{x + w - bw, y + 6, lw, 44};
        if (ui_.button(makeId("unlock"), r, t(Str::unlock))) unlock();
        if (ui_.drawing) gfx_.stroke(r, ui_.theme.warn, 1.5f, 8);
    }
    if (ui_.drawing) {
        gfx_.text(t(names[static_cast<int>(tool)]), {x, y, w - bw - 16, 34}, ui_.theme.ink, {28, true});
    }
    bool problem = back && (st.state == RunState::Waiting || st.hint == Hint::GameClosed || st.hint == Hint::GameBlocked || (!on && refused_ == static_cast<int>(tool)));
    Color c = locked || problem ? ui_.theme.warn : st.state != RunState::Running ? ui_.theme.muted : adminFront_ && !back ? ui_.theme.warn : ui_.theme.ok;
    float h = ui_.label(statusText(tool, st), x, y + 34, w - bw - 16, c);
    return y + 34 + std::max(h, 22.f) + kGap;
}

float App::hotkeyPanel(Tool tool, float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("hotkey", static_cast<int>(tool)), x, y, w, minH);
    Key* key = tool == Tool::Mouse ? &profile().mouse.hotkey : tool == Tool::AntiAfk ? &profile().afk.hotkey : tool == Tool::Background ? &profile().background.hotkey : &macro().hotkey;
    std::string title = t(Str::hk);
    if (tool == Tool::Keyboard) title += ": " + macro().name;
    float cy = p.cy + heading(title, p.cx, p.cy, p.cw) + 12;
    float kw = std::min(keyButtonWidth(*key, Str::none), p.cw - 52);
    keyButton(makeId("hk"), {p.cx, cy, kw, 44}, *key, Listen::Hotkey, Str::none);
    if (*key && listen_ != Listen::Hotkey && ui_.iconButton(makeId("hk.clear"), {p.cx + kw + 8, cy, 44, 44}, kCross, true, false, 14)) {
        *key = {};
        touched();
    }
    cy += 44 + 10;
    if (listen_ == Listen::Hotkey) cy += ui_.label(t(Str::listenD), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 10;
    else if (!*key) cy += ui_.label(t(Str::unassigned), p.cx, cy, p.cw, ui_.theme.warn, kSmall) + 10;

    float h = 0;
    if (tool == Tool::Mouse) {
        MouseConfig& m = profile().mouse;
        ui_.pushDisabled(m.holdButton);
        int i = ui_.segments(makeId("mouse.mode"), p.cx, cy, p.cw, {t(Str::mToggle), t(Str::mHeld)}, m.whileHeld, &h);
        ui_.popDisabled();
        if (i >= 0) { m.whileHeld = i == 1; touched(); }
    } else if (tool == Tool::Keyboard) {
        Macro& m = macro();
        std::vector<std::string> items{t(Str::once), t(Str::nTimes), t(Str::mHeld), t(Str::mToggle)};
        float sw = std::min(ui_.selectWidth(items), p.cw - 96);
        int i = ui_.select(makeId("kb.mode"), {p.cx, cy, sw, 44}, items, static_cast<int>(m.mode));
        if (i >= 0) { m.mode = static_cast<RunMode>(i); touched(); }
        if (m.mode == RunMode::Times) number(makeId("kb.times"), {p.cx + sw + 12, cy, 84, 44}, m.times, 1, 9999);
        h = 44;
    } else {
        h = ui_.label(t(Str::afkKey), p.cx, cy, p.cw, ui_.theme.muted, kSmall);
    }
    return ui_.endPanel(p, cy + h);
}

float App::lockPanel(float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("lock"), x, y, w, minH);
    WindowLock& l = profile().lock;
    if (ui_.checkbox(makeId("lock.on"), p.cx, p.cy - 4, p.cw, t(Str::lock), l.on, true, true, ui_.theme.accentText)) {
        if (l.on) unlock();
        else { l.on = true; touched(); }
    }
    float cy = p.cy + 40;
    if (!l.on) {
        cy += ui_.label(t(Str::lockOff), p.cx, cy, p.cw, ui_.theme.warn, kSmall) + 10;
        cy += ui_.label(t(Str::lockD), p.cx, cy, p.cw, ui_.theme.muted, kSmall);
        return ui_.endPanel(p, cy);
    }
    float bw = ui_.buttonWidth(t(Str::choose));
    if (ui_.button(makeId("lock.choose"), {p.cx + p.cw - bw, cy, bw, 44}, t(Str::choose))) {
        windows_ = listOpenWindows();
        pickGame_ = false;
        dialog_ = Dialog::Windows;
        listen_ = Listen::None;
    }
    float tw = p.cw - bw - 12;
    if (l.exe.empty()) {
        ui_.label(t(Str::lockNone), p.cx, cy + 2, tw, ui_.theme.warn, kSmall);
    } else if (ui_.drawing) {
        gfx_.text(l.title.empty() ? l.exe : l.title, {p.cx, cy, tw, 22}, ui_.theme.ink, kBold);
        gfx_.text(l.exe, {p.cx, cy + 22, tw, 20}, ui_.theme.muted, kSmall);
    }
    cy += 44 + 12;
    float lw = ui_.widthOf(t(Str::onReturn), kSmall) + 8;
    bool below = p.cw - lw < 190;
    if (below) {
        cy += ui_.label(t(Str::onReturn), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 6;
        lw = 0;
    } else if (ui_.drawing) {
        gfx_.text(t(Str::onReturn), {p.cx, cy, lw, 44}, ui_.theme.muted, kSmall);
    }
    int i = ui_.select(makeId("lock.return"), {p.cx + lw, cy, p.cw - lw, 44}, {t(Str::backStop), t(Str::backGo)}, l.resume);
    if (i >= 0) { l.resume = i == 1; touched(); }
    return ui_.endPanel(p, cy + 44);
}

// ---- Mouse macro ------------------------------------------------------------------------------

// A mouse with its three buttons. `selected` is 0 for none of them. Returns a newly chosen button or 0.
constexpr float kMousePickerH = 56 + 172;
uint16_t App::mousePicker(const char* id, uint16_t selected, float x, float y, float w) {
    uint16_t chosen = 0;
    const float mid = x + w / 2, bw = std::min(130.f, (w - 112 - 32) / 2);
    auto pick = [&](uint16_t b, Rect r) {
        bool on = selected == b;
        if (ui_.button(makeId(id, b), r, buttonName(b), on ? ButtonKind::Primary : ButtonKind::Choice) && !on) chosen = b;
    };
    pick(MouseMiddle, {mid - 65, y, 130, 44});
    y += 56;
    pick(MouseLeft, {mid - 56 - 16 - bw, y + 64, bw, 44});
    pick(MouseRight, {mid + 56 + 16, y + 64, bw, 44});
    if (ui_.drawing) {
        Rect r{mid - 56, y, 112, 172};
        auto part = [&](const char* d, Color c) { gfx_.path(d, r, 0, 0, 112, 172, c, 0, true); };
        part("M53 4C22 5 6 26 6 62V70H53Z", selected == MouseLeft ? ui_.theme.accent : ui_.theme.hover);
        part("M59 4C90 5 106 26 106 62V70H59Z", selected == MouseRight ? ui_.theme.accent : ui_.theme.hover);
        part("M6 76H106V112C106 146 86 168 56 168C26 168 6 146 6 112Z", ui_.theme.input);
        gfx_.fill({r.x + 48, r.y + 24, 16, 34}, ui_.theme.panel, 8);
        gfx_.fill({r.x + 52, r.y + 30, 8, 18}, selected == MouseMiddle ? ui_.theme.accent : ui_.theme.muted, 4);
    }
    return chosen;
}

float App::mousePage(float x, float y, float w) {
    MouseConfig& m = profile().mouse;
    y = toolHead(Tool::Mouse, x, y, w);
    float half = (w - kGap) / 2, right = x + half + kGap;
    float minH = std::max(ui_.naturalHeight(makeId("hotkey", 0)), ui_.naturalHeight(makeId("lock")));
    hotkeyPanel(Tool::Mouse, x, y, half, minH);
    y = lockPanel(right, y, half, minH) + kGap;

    minH = std::max(ui_.naturalHeight(makeId("which")), ui_.naturalHeight(makeId("speed")));
    {
        auto p = ui_.beginPanel(makeId("which"), x, y, half, minH);
        float cy = p.cy + heading(t(Str::which), p.cx, p.cy, p.cw) + 4;
        if (uint16_t b = mousePicker("which", m.button, p.cx, cy, p.cw)) { m.button = b; touched(); }
        ui_.endPanel(p, cy + kMousePickerH);
    }
    {
        auto p = ui_.beginPanel(makeId("speed"), right, y, half, minH);
        ui_.pushDisabled(m.holdButton);
        float cy = p.cy;
        if (ui_.drawing) gfx_.text(t(Str::speed), {p.cx, cy, p.cw - ui_.segmentsWidth({t(Str::auto_), t(Str::manual)}) - 8, 46}, ui_.theme.accentText, {16, true});
        int i = ui_.segments(makeId("speed.mode"), p.cx + p.cw, cy, p.cw, {t(Str::auto_), t(Str::manual)}, m.manual, nullptr, true, true);
        if (i >= 0) { m.manual = i == 1; touched(); }
        cy += 46 + 12;
        if (!m.manual) {
            std::string big = std::to_string(m.autoCps);
            float bw = ui_.widthOf(big, {52, true});
            if (ui_.drawing) {
                gfx_.text(big, {p.cx, cy - 4, bw + 4, 60}, ui_.theme.ink, {52, true});
                gfx_.text(t(Str::cps), {p.cx + bw + 8, cy + 24, p.cw - bw - 8, 24}, ui_.theme.muted, {15});
            }
            cy += 60;
            if (ui_.slider(makeId("speed.auto"), {p.cx, cy, p.cw, 44}, m.autoCps, static_cast<int>(kMinAutoCps), static_cast<int>(kMaxCps), {5, 30, 50, 100})) touched();
            cy += 44 + 20 + 12;
        } else {
            float c = (p.cw - 16) / 2, x2 = p.cx + c + 16;
            float lh = std::max(ui_.textHeight(t(Str::cps), c, {14}), ui_.textHeight(t(Str::duty), c, {14}));
            ui_.label(t(Str::cps), p.cx, cy, c, ui_.theme.muted, {14});
            ui_.label(t(Str::duty), x2, cy, c, ui_.theme.muted, {14});
            cy += lh + 6;
            number(makeId("speed.cps"), {p.cx, cy, c, 44}, m.manualCps, kMinCps, kMaxCps, 1);
            number(makeId("speed.duty"), {x2, cy, c, 44}, m.duty, 1, 99, 0);
            cy += 44 + 10;
            if (ui_.checkbox(makeId("speed.random"), p.cx, cy + 4, c, t(Str::random), m.random)) { m.random = !m.random; touched(); }
            float fw = std::min(84.f, c - 40);
            if (ui_.checkbox(makeId("speed.limited"), x2, cy + 4, c - fw - 6, t(Str::limit), m.limited)) { m.limited = !m.limited; touched(); }
            number(makeId("speed.limit"), {x2 + c - fw, cy, fw, 44}, m.limit, 1, 1000000000, m.limited);
            cy += 44 + 10;
            std::string wait = t(Str::wait);
            std::string timing = t(Str::held) + ": " + num(m.heldMs()) + " ms, " + wait + ": " + num(m.periodMs() - m.heldMs()) + " ms";
            cy += ui_.label(timing, p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 10;
        }
        SpeedWarning sw = speedWarning(m);
        if (sw == SpeedWarning::Fast) ui_.label(t(Str::fast), p.cx, cy, p.cw, ui_.theme.warn, kSmall);
        if (sw == SpeedWarning::Danger) ui_.label(t(Str::danger), p.cx, cy, p.cw, ui_.theme.bad);
        cy += std::max(42.f, ui_.textHeight(t(Str::danger), p.cw, {15}));  // reserved, so nothing jumps while dragging
        ui_.popDisabled();
        y = ui_.endPanel(p, cy) + kGap;
    }

    auto p = ui_.beginPanel(makeId("hold"), x, y, w);
    if (ui_.checkbox(makeId("hold.on"), p.cx, p.cy, p.cw, t(Str::hold), m.holdButton, true, true)) { m.holdButton = !m.holdButton; touched(); }
    float cy = p.cy + 44;
    cy += ui_.label(t(Str::holdD), p.cx, cy, p.cw, ui_.theme.muted, kSmall);
    y = ui_.endPanel(p, cy) + 12;
    return y + ui_.label(t(Str::ownWin), x + 2, y, w - 4, ui_.theme.muted, kSmall);
}

// ---- Keyboard macro ------------------------------------------------------------------------------

float App::macroListPanel(float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("macros"), x, y, w, minH);
    KeyboardConfig& k = profile().keyboard;
    if (ui_.drawing) gfx_.text(t(Str::macros), {p.cx, p.cy, p.cw - 108, 44}, ui_.theme.accentText, {16, true});
    float bx = p.cx + p.cw - 36;
    if (ui_.iconButton(makeId("macro.new"), {bx, p.cy, 36, 44}, kPlus)) ask(Job::NewMacro, 0, "");
    if (ui_.iconButton(makeId("macro.export"), {bx - 36, p.cy, 36, 44}, kExport, !macro().actions.empty())) later([this] { exportMacro(); });
    if (ui_.iconButton(makeId("macro.import"), {bx - 72, p.cy, 36, 44}, kImport)) later([this] { importMacro(); });

    float cy = p.cy + 56, buttons = 44 + 12;
    float listH = std::max(152.f, p.y + minH - 16 - buttons - cy);
    Rect list{p.cx, cy, p.cw, listH};
    if (ui_.drawing) gfx_.fill(list, ui_.theme.input, 8);
    float ly = ui_.beginScroll(makeId("macro.list"), list.inset(0, 2)) + 4;
    int pick = 0;
    for (size_t i = 0; i < k.macros.size(); ++i) {
        const Macro& m = k.macros[i];
        Rect r{p.cx + 6, ly, p.cw - 12, 44};
        Id id = makeId("macro", static_cast<int>(i));
        if (ui_.area(id, r)) pick = m.id;
        if (ui_.drawing) {
            bool on = m.id == k.current().id;
            if (on || ui_.isHot(id)) gfx_.fill(r, ui_.theme.hover, 6);
            if (on) gfx_.stroke(r, ui_.theme.accent, 1.5f, 6);
            std::string key = m.hotkey ? keyName(m.hotkey) : t(Str::none);
            float kw = std::min(ui_.widthOf(key, kSmall), r.w * 0.5f);
            gfx_.text(m.name, {r.x + 10, r.y, r.w - kw - 28, 44}, ui_.theme.ink, {15});
            gfx_.text(key, {r.right() - kw - 10, r.y, kw, 44}, ui_.theme.muted, kSmall, Align::Right);
        }
        ui_.focusRing(id, r.inset(3, 3), 4);
        ly += 46;
    }
    ui_.endScroll(ly + 2);
    if (pick) {
        stopRecording();
        listen_ = Listen::None;
        k.selected = pick;
        selectAction(0);
        touched();
    }
    cy += listH + 12;
    float bw = (p.cw - 8) / 2;
    if (ui_.button(makeId("macro.rename"), {p.cx, cy, bw, 44}, t(Str::rename))) ask(Job::RenameMacro, 0, macro().name);
    if (ui_.button(makeId("macro.delete"), {p.cx + bw + 8, cy, bw, 44}, t(Str::delete_), ButtonKind::Normal, k.macros.size() > 1)) ask(Job::DeleteMacro, 0, macro().name);
    // The list grows with the panel, so its natural height is the smallest one.
    ui_.endPanel(p, p.cy + 56 + 152 + 12 + 44);
    return cy + 44 + 16;
}

float App::delayPanel(float x, float y, float w) {
    auto p = ui_.beginPanel(makeId("delays"), x, y, w);
    Macro& m = macro();
    float cy = p.cy + heading(t(Str::delays), p.cx, p.cy, p.cw) + 6;
    auto option = [&](DelayMode mode, Str s, float width) {
        if (ui_.radio(makeId("delay", static_cast<int>(mode)), p.cx, cy, width, t(s), m.delayMode == mode) && m.delayMode != mode) {
            m.delayMode = mode;
            touched();
        }
    };
    option(DelayMode::Recorded, Str::dRec, p.cw);
    cy += 40;
    option(DelayMode::None, Str::dNone, p.cw);
    cy += 44;
    float lw = std::min(30 + ui_.widthOf(t(Str::dFix)), p.cw - 120);
    option(DelayMode::Fixed, Str::dFix, lw);
    float fw = std::min(84.f, p.cw - lw - 40);
    number(makeId("delay.fixed"), {p.cx + lw + 10, cy - 4, fw, 44}, m.fixedDelay, 0, 60000);
    if (ui_.drawing) gfx_.text("ms", {p.cx + lw + fw + 18, cy - 4, 30, 44}, ui_.theme.muted, {15});
    return ui_.endPanel(p, cy + 40);
}

float App::actionPanel(float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("action.panel"), x, y, w, minH);
    Macro& m = macro();
    int n = static_cast<int>(m.actions.size());
    bool can = n > 0 && !recording_;
    if (ui_.drawing) gfx_.text(t(Str::actions), {p.cx, p.cy, p.cw - 112, 44}, ui_.theme.accentText, {16, true});
    float bx = p.cx + p.cw - 36;
    int swap = 0;
    if (ui_.iconButton(makeId("action.down"), {bx, p.cy, 36, 44}, kDown, can && action_ + 1 < n)) swap = 1;
    if (ui_.iconButton(makeId("action.up"), {bx - 36, p.cy, 36, 44}, kUp, can && action_ > 0)) swap = -1;
    if (ui_.iconButton(makeId("action.delete"), {bx - 72, p.cy, 36, 44}, kTrash, can)) {
        m.actions.erase(m.actions.begin() + action_);
        selectAction(action_);
        n = static_cast<int>(m.actions.size());
        touched();
    }
    if (swap) {
        std::swap(m.actions[static_cast<size_t>(action_)], m.actions[static_cast<size_t>(action_ + swap)]);
        selectAction(action_ + swap);
        touched();
    }
    float cy = p.cy + 56;
    if (recording_) cy += ui_.label(t(Str::recD), p.cx, cy, p.cw, ui_.theme.bad, kSmall) + 10;

    float listH = std::max(320.f, p.y + minH - 16 - 34 - cy);
    Rect list{p.cx, cy, p.cw, listH};
    recordArea_ = {p.x, cy, p.w, listH + 40};
    if (ui_.drawing) {
        gfx_.fill(list, ui_.theme.input, 8);
        if (recording_) gfx_.stroke(list, ui_.theme.bad, 1.5f, 8);
        if (n == 0) gfx_.text(t(Str::noActs), list, ui_.theme.accentText, {20, true}, Align::Center);
    }
    // Only the visible part of a long recording is laid out.
    float ly = ui_.beginScroll(makeId("actions"), list.inset(0, 2)) + 4;
    int first = clampTo(static_cast<int>((list.y - ly) / 46) - 1, 0, n), last = clampTo(static_cast<int>((list.bottom() - ly) / 46) + 2, 0, n);
    for (int i = first; i < last; ++i) {
        const Action& a = m.actions[static_cast<size_t>(i)];
        Rect r{p.cx + 6, ly + 46 * static_cast<float>(i), p.cw - 12, 44};
        Id id = makeId("action", i);
        if (ui_.area(id, r, !recording_)) selectAction(i);
        if (ui_.drawing) {
            bool on = i == action_;
            if (on || ui_.isHot(id)) gfx_.fill(r, ui_.theme.hover, 6);
            if (on) gfx_.stroke(r, ui_.theme.accent, 1.5f, 6);
            std::string name = actionName(a.key), delay = std::to_string(m.delayOf(a)) + " ms";
            float nw = std::min(ui_.widthOf(name, kBold), r.w - 90), dw = ui_.widthOf(delay, kSmall);
            gfx_.text(name, {r.x + 10, r.y, nw, 44}, ui_.theme.ink, kBold);
            gfx_.text(t(a.up ? Str::re : Str::pr), {r.x + 14 + nw, r.y, r.w - nw - dw - 34, 44}, ui_.theme.ink, {15});
            gfx_.text(delay, {r.right() - dw - 10, r.y, dw, 44}, ui_.theme.muted, kSmall);
        }
        ui_.focusRing(id, r.inset(3, 3), 4);
    }
    ui_.endScroll(ly + 46 * static_cast<float>(n) + 2);
    cy += listH + 12;
    if (ui_.drawing) gfx_.text(t(Str::total) + ": " + std::to_string(m.totalMs()) + " ms", {p.cx, cy, p.cw, 22}, ui_.theme.muted, {15}, Align::Right);
    ui_.endPanel(p, p.cy + 56 + 320 + 34);
    return cy + 22 + 16;
}

static const std::vector<uint16_t> kButtons = {MouseLeft, MouseRight, MouseMiddle, MouseX1, MouseX2};

float App::insertPanel(float x, float y, float w) {
    auto p = ui_.beginPanel(makeId("insert"), x, y, w);
    float h, cy = p.cy + heading(t(Str::insert), p.cx, p.cy, p.cw) + 12;
    int i = ui_.segments(makeId("insert.pos"), p.cx, cy, p.cw, {t(Str::after), t(Str::before)}, insert_.before, &h);
    if (i >= 0) insert_.before = i == 1;
    cy += h + 12;
    i = ui_.segments(makeId("insert.kind"), p.cx, cy, p.cw, {t(Str::kKey), t(Str::kMouse)}, insert_.mouse, &h);
    if (i >= 0) insert_.mouse = i == 1;
    cy += h + 12;
    if (insert_.mouse) {
        std::vector<std::string> names;
        for (uint16_t b : kButtons) names.push_back(buttonName(b));
        i = ui_.select(makeId("insert.button"), {p.cx, cy, p.cw, 44}, names, insert_.button - 1);
        if (i >= 0) insert_.button = kButtons[static_cast<size_t>(i)];
    } else {
        keyButton(makeId("insert.key"), {p.cx, cy, p.cw, 44}, insert_.key, Listen::Insert, Str::setKey);
    }
    cy += 56;
    if (ui_.button(makeId("insert.do"), {p.cx, cy, p.cw, 44}, t(Str::insertB), ButtonKind::Normal, (insert_.mouse || insert_.key) && !recording_)) {
        auto& list = macro().actions;
        Key key = insert_.mouse ? mouseKey(insert_.button) : insert_.key;
        int at = list.empty() ? 0 : action_ + (insert_.before ? 0 : 1);
        if (list.size() < 4999) {
            list.insert(list.begin() + at, {Action{key, false, 50}, Action{key, true, 50}});
            selectAction(insert_.before ? at : at + 1);  // the next one goes after this pair
            touched();
        }
    }
    return ui_.endPanel(p, cy + 44);
}

float App::editPanel(float x, float y, float w) {
    auto p = ui_.beginPanel(makeId("edit"), x, y, w);
    auto& list = macro().actions;
    float h, cy = p.cy + heading(t(Str::edit), p.cx, p.cy, p.cw) + 12;
    if (list.empty() || recording_) return ui_.endPanel(p, cy + ui_.label(t(Str::editNone), p.cx, cy, p.cw, ui_.theme.muted, kSmall));
    cy += ui_.label(t(Str::delayMs), p.cx, cy, p.cw, ui_.theme.muted, {14}) + 6;
    number(makeId("edit.delay"), {p.cx, cy, p.cw, 44}, edit_.delay, 0, 600000, macro().delayMode == DelayMode::Recorded);
    cy += 56;
    int i = ui_.segments(makeId("edit.kind"), p.cx, cy, p.cw, {t(Str::kKey), t(Str::kMouse)}, edit_.mouse, &h);
    if (i >= 0) edit_.mouse = i == 1;
    cy += h + 12;
    if (edit_.mouse) {
        std::vector<std::string> names;
        for (uint16_t b : kButtons) names.push_back(buttonName(b));
        i = ui_.select(makeId("edit.button"), {p.cx, cy, p.cw, 44}, names, edit_.button - 1);
        if (i >= 0) edit_.button = kButtons[static_cast<size_t>(i)];
    } else {
        keyButton(makeId("edit.key"), {p.cx, cy, p.cw, 44}, edit_.key, Listen::Edit, Str::setKey);
    }
    cy += 56;
    if (ui_.button(makeId("edit.do"), {p.cx, cy, p.cw, 44}, t(Str::change), ButtonKind::Normal, edit_.mouse || edit_.key)) {
        Action& a = list[static_cast<size_t>(action_)];
        a.key = edit_.mouse ? mouseKey(edit_.button) : edit_.key;
        a.delay = edit_.delay;
        touched();
    }
    return ui_.endPanel(p, cy + 44);
}

float App::keyboardPage(float x, float y, float w) {
    y = toolHead(Tool::Keyboard, x, y, w);
    float half = (w - kGap) / 2;
    float minH = std::max(ui_.naturalHeight(makeId("hotkey", 1)), ui_.naturalHeight(makeId("lock")));
    hotkeyPanel(Tool::Keyboard, x, y, half, minH);
    y = lockPanel(x + half + kGap, y, half, minH) + kGap;

    // Three columns, or two when the window is narrow.
    bool three = w >= 800;
    float c1 = three ? (w - 2 * kGap) * 0.306f : half, c2 = three ? (w - 2 * kGap) * 0.371f : half, c3 = three ? w - 2 * kGap - c1 - c2 : 0;
    auto nat = [&](const char* id) { return ui_.naturalHeight(makeId(id)); };
    float left = nat("macros") + kGap + nat("delays") + kGap + 60;
    float side = nat("insert") + kGap + nat("edit");
    float total = three ? std::max({left, side, nat("action.panel")}) : std::max(left, nat("action.panel"));

    float cy = macroListPanel(x, y, c1, total - (left - nat("macros"))) + kGap;
    cy = delayPanel(x, cy, c1) + kGap;
    std::string rec = t(recording_ ? Str::recStop : Str::record);
    Rect rb{x, cy, c1, 60};
    if (ui_.button(makeId("record"), rb, recording_ ? rec : "", recording_ ? ButtonKind::Danger : ButtonKind::Normal, true, 17)) {
        if (recording_) stopRecording();
        else startRecording();
    } else if (ui_.drawing && !recording_) {
        float tw = std::min(ui_.widthOf(rec, {17, true}), c1 - 48), sx = x + (c1 - tw - 24) / 2;
        gfx_.circle(sx + 7, cy + 30, 7, rgb(0xFF5A4F));
        gfx_.text(rec, {sx + 24, cy, tw, 60}, ui_.theme.ink, {17, true});
    }
    actionPanel(x + c1 + kGap, y, c2, total);
    if (three) {
        float x3 = x + c1 + c2 + 2 * kGap;
        editPanel(x3, insertPanel(x3, y, c3) + kGap, c3);
        return y + total;
    }
    y += total + kGap;
    float a = insertPanel(x, y, half), b = editPanel(x + half + kGap, y, half);
    return std::max(a, b);
}

// ---- Steps and loop, for Anti-AFK and the background macro ----------------------------------------------

float App::stepsPanel(AfkConfig& f, bool background, float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("steps"), x, y, w, minH);
    float cy = p.cy + heading(t(Str::steps), p.cx, p.cy, p.cw) + 12;
    int n = static_cast<int>(f.steps.size());
    float listH = clampTo(12 + 46 * static_cast<float>(n), 180.f, 400.f);
    Rect list{p.cx, cy, p.cw, listH};
    if (ui_.drawing) {
        gfx_.fill(list, ui_.theme.input, 8);
        if (n == 0) gfx_.text(t(Str::noSteps), list, ui_.theme.accentText, {20, true}, Align::Center);
    }
    float ly = ui_.beginScroll(makeId("step.list"), list.inset(0, 2)) + 4;
    int up = -1, remove = -1;
    for (int i = 0; i < n; ++i, ly += 46) {
        Rect r{p.cx + 6, ly, p.cw - 12, 44};
        const Step& step = f.steps[static_cast<size_t>(i)];
        bool timing = background && (step.type == StepType::Click || step.type == StepType::HoldKey);
        if (ui_.drawing) gfx_.text(stepText(step, background), {r.x + 10, r.y, r.w - 104, timing ? 24.f : 44.f}, ui_.theme.ink, {15});
        if (ui_.drawing && timing) gfx_.text(stepTiming(step), {r.x + 10, r.y + 23, r.w - 104, 20}, ui_.theme.muted, kSmall);
        if (ui_.iconButton(makeId("step.up", i), {r.right() - 88, r.y, 44, 44}, kUp, i > 0, false, 16)) up = i;
        if (ui_.iconButton(makeId("step.delete", i), {r.right() - 44, r.y, 44, 44}, kCross, true, false, 14)) remove = i;
    }
    ui_.endScroll(ly + 2);
    if (up > 0) { std::swap(f.steps[static_cast<size_t>(up)], f.steps[static_cast<size_t>(up - 1)]); touched(); }
    if (remove >= 0) { f.steps.erase(f.steps.begin() + remove); touched(); }
    cy += listH + 12;

    // New step: kind and value in the first row, duration and button in the second.
    Step& s = background ? newBackStep_ : newStep_;
    std::vector<StepType> types{StepType::HoldKey, StepType::Click, StepType::Move, StepType::Wait};
    std::vector<std::string> kinds{t(background ? Str::sPress : Str::sKey), t(Str::sClick), t(Str::sMove), t(Str::sWait)};
    int type = static_cast<int>(std::find(types.begin(), types.end(), s.type) - types.begin());
    cy += ui_.label(t(Str::stepType), p.cx, cy, p.cw, ui_.theme.muted, {14}) + 6;
    float c = (p.cw - 8) / 2;
    int k = ui_.select(makeId("new.kind"), {p.cx, cy, s.type == StepType::Wait ? p.cw : c, 44}, kinds, type);
    if (k >= 0) { s.type = types[static_cast<size_t>(k)]; if (listen_ == Listen::Step) listen_ = Listen::None; }
    Rect value{p.cx + c + 8, cy, c, 44};
    if (s.type == StepType::HoldKey) {
        keyButton(makeId("new.key"), value, s.key, Listen::Step, Str::setKey);
    } else if (s.type == StepType::Click) {
        int b = ui_.select(makeId("new.button"), value, {t(Str::left), t(Str::right), t(Str::middle)}, stepButton_ - 1);
        if (b >= 0) stepButton_ = static_cast<uint16_t>(b + 1);
    } else if (s.type == StepType::Move) {
        int d = ui_.select(makeId("new.dir"), value, {t(Str::mL), t(Str::mR), t(Str::mU), t(Str::mD)}, static_cast<int>(s.dir));
        if (d >= 0) s.dir = static_cast<Direction>(d);
    }
    cy += 52;
    bool place = background && s.type == StepType::Click;
    if (place) {
        std::string label = spotLeft_ ? std::to_string(spotLeft_) : t(s.x < 0 ? Str::spot : Str::spotAgain);
        if (ui_.button(makeId("new.spot"), {p.cx, cy, c, 44}, label)) later([this] { pickSpot(); });
        std::string where = s.x < 0 ? t(Str::spotNone) : spotText(s);
        if (ui_.drawing) gfx_.text(where, {p.cx + c + 8, cy, c, 44}, s.x < 0 ? ui_.theme.muted : ui_.theme.ink, {15});
        cy += 52;
    }
    if (background && s.type == StepType::Move)
        cy += ui_.label(t(Str::moveTip), p.cx, cy, p.cw, isJava(profile().background.exe) ? ui_.theme.warn : ui_.theme.muted, kSmall) + 10;
    bool press = background && (s.type == StepType::Click || s.type == StepType::HoldKey);
    Rect addButton{p.cx + c + 8, cy, c, 44};
    if (press) {
        // Hold for a while, then wait: the two belong together, such as breaking a block and waiting for the next.
        if (ui_.checkbox(makeId("new.hold"), p.cx, cy + 4, p.cw, t(Str::hold), newBackHold_, true, true)) newBackHold_ = !newBackHold_;
        cy += 48;
        float x2 = p.cx + c + 8;
        float lh = std::max(ui_.textHeight(t(Str::holdFor), c, {14}), ui_.textHeight(t(Str::thenWait), c, {14}));
        ui_.label(t(Str::holdFor), p.cx, cy, c, ui_.theme.muted, {14});
        ui_.label(t(Str::thenWait), x2, cy, c, ui_.theme.muted, {14});
        cy += lh + 6;
        double tap = kTapSeconds;
        ui_.pushDisabled(!newBackHold_);
        number(makeId("new.hold.seconds"), {p.cx, cy, 84, 44}, newBackHold_ ? s.seconds : tap, kTapSeconds, 3600, 2);
        if (ui_.drawing) gfx_.text(t(Str::s), {p.cx + 94, cy, c - 94, 44}, ui_.theme.muted, {15});
        ui_.popDisabled();
        number(makeId("new.after"), {x2, cy, 84, 44}, s.after, 0, 3600, 2);
        if (ui_.drawing) gfx_.text(t(Str::s), {x2 + 94, cy, c - 94, 44}, ui_.theme.muted, {15});
        cy += 52;
        if (newBackHold_) cy += ui_.label(t(Str::holdTip), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 10;
        addButton = {p.cx, cy, p.cw, 44};
    } else {
        number(makeId("new.seconds"), {p.cx, cy, 84, 44}, s.seconds, 0.1, 3600, 1);
        if (ui_.drawing) gfx_.text(t(Str::secs), {p.cx + 94, cy, c - 94, 44}, ui_.theme.muted, {15});
    }
    if (ui_.button(makeId("new.add"), addButton, t(Str::add), ButtonKind::Normal, s.type != StepType::HoldKey || s.key) && f.steps.size() < 200) {
        Step add = s;
        if (s.type == StepType::Click) add.key = mouseKey(stepButton_);
        else if (s.type != StepType::HoldKey) add.key = {};
        if (!place) add.x = add.y = -1;
        else if (add.x < 0) add.x = add.y = 0.5;
        if (press && !newBackHold_) add.seconds = kTapSeconds;
        if (!press) add.after = 0;
        s.x = s.y = -1;  // every click gets a place of its own
        f.steps.push_back(add);
        ui_.scrollTo(makeId("step.list"), 1e6f);
        touched();
    }
    return ui_.endPanel(p, cy + 44);
}

float App::loopPanel(AfkConfig& f, float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("loop"), x, y, w, minH);
    float cy = p.cy + heading(t(Str::loop), p.cx, p.cy, p.cw) + 12;
    auto option = [&](LoopMode mode, Str s) {
        if (ui_.radio(makeId("loop", static_cast<int>(mode)), p.cx, cy, p.cw, t(s), f.loop == mode) && f.loop != mode) { f.loop = mode; touched(); }
        cy += 42;
    };
    auto amount = [&](const char* id, int& v, Str unit) {
        number(makeId(id), {p.cx + 30, cy, 84, 44}, v, 1, 99999);
        if (ui_.drawing) gfx_.text(t(unit), {p.cx + 126, cy, p.cw - 126, 44}, ui_.theme.muted, {15});
        cy += 52;
    };
    option(LoopMode::Count, Str::lCount);
    if (f.loop == LoopMode::Count) amount("loop.count", f.count, Str::times);
    option(LoopMode::Duration, Str::lTime);
    if (f.loop == LoopMode::Duration) amount("loop.minutes", f.minutes, Str::mins);
    option(LoopMode::Unlimited, Str::lInf);
    cy += 6;
    float lw = std::min(ui_.widthOf(t(Str::gap)), p.cw - 100);
    if (ui_.drawing) gfx_.text(t(Str::gap), {p.cx, cy, lw, 44}, ui_.theme.ink, {15});
    number(makeId("loop.gap"), {p.cx + lw + 12, cy, 84, 44}, f.gap, 0, 3600, 1);
    if (ui_.drawing) gfx_.text(t(Str::secs), {p.cx + lw + 108, cy, p.cw - lw - 108, 44}, ui_.theme.muted, {15});
    cy += 56;
    double turn = f.loopSeconds();
    std::string info = t(Str::one) + " " + num(turn, 2) + " " + t(Str::s) + ". ";
    if (f.loop == LoopMode::Unlimited) info += t(Str::never);
    else info += t(Str::ends) + " " + formatClock(f.loop == LoopMode::Count ? turn * f.count - f.gap : f.minutes * 60.0) + ".";
    cy += ui_.label(info, p.cx, cy, p.cw, ui_.theme.muted, kSmall);
    return ui_.endPanel(p, cy);
}

// ---- Anti-AFK ---------------------------------------------------------------------------------------

float App::antiAfkPage(float x, float y, float w) {
    AfkConfig& f = profile().afk;
    y = toolHead(Tool::AntiAfk, x, y, w);
    {
        auto p = ui_.beginPanel(makeId("afk.warn"), x, y, w);
        float cy = p.cy + ui_.label(t(Str::afkW), p.cx, p.cy, p.cw, ui_.theme.warn) + 4;
        cy += ui_.label(t(Str::afkR), p.cx, cy, p.cw, ui_.theme.bad);
        y = ui_.endPanel(p, cy) + kGap;
    }
    float half = (w - kGap) / 2, right = x + half + kGap;
    float minH = std::max(ui_.naturalHeight(makeId("hotkey", 2)), ui_.naturalHeight(makeId("lock")));
    hotkeyPanel(Tool::AntiAfk, x, y, half, minH);
    y = lockPanel(right, y, half, minH) + kGap;

    minH = std::max(ui_.naturalHeight(makeId("steps")), ui_.naturalHeight(makeId("loop")));
    float a = stepsPanel(f, false, x, y, half, minH), b = loopPanel(f, right, y, half, minH);
    return std::max(a, b);
}

// ---- Auto-Farm (the background macro) ----------------------------------------------------------------------------------

float App::gamePanel(float x, float y, float w, float minH) {
    auto p = ui_.beginPanel(makeId("game"), x, y, w, minH);
    BackgroundConfig& b = profile().background;
    float cy = p.cy + heading(t(Str::backGame), p.cx, p.cy, p.cw) + 12;
    float bw = ui_.buttonWidth(t(Str::choose));
    if (ui_.button(makeId("game.choose"), {p.cx + p.cw - bw, cy, bw, 44}, t(Str::choose))) {
        windows_ = listOpenWindows();
        pickGame_ = true;
        dialog_ = Dialog::Windows;
        listen_ = Listen::None;
    }
    float tw = p.cw - bw - 12;
    if (b.exe.empty()) {
        if (ui_.drawing) gfx_.text(t(Str::noWin), {p.cx, cy, tw, 44}, ui_.theme.warn, kSmall);
    } else if (ui_.drawing) {
        gfx_.text(b.title.empty() ? b.exe : b.title, {p.cx, cy, tw, 22}, ui_.theme.ink, kBold);
        gfx_.text(b.exe, {p.cx, cy + 22, tw, 20}, ui_.theme.muted, kSmall);
    }
    cy += 44 + 12;
    cy += ui_.label(t(Str::backGameD), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 8;
    if (ui_.checkbox(makeId("game.wait"), p.cx, cy, p.cw, t(Str::backWait), b.waitInFront)) { b.waitInFront = !b.waitInFront; touched(); }
    cy += 44;
    cy += ui_.label(t(b.waitInFront ? Str::backWaitOn : Str::backWaitOff), p.cx, cy, p.cw, ui_.theme.muted, kSmall);
    return ui_.endPanel(p, cy);
}

// The size of the field on a grid with the way of the player, and what to do in the game.
float App::fieldPanel(float x, float y, float w) {
    BackgroundConfig& b = profile().background;
    const int most = BackgroundConfig::kMaxField;
    {
        auto p = ui_.beginPanel(makeId("field.work"), x, y, w);
        float cy = p.cy + heading(t(Str::fieldWork), p.cx, p.cy, p.cw) + 12, sh = 0;
        int work = ui_.segments(makeId("field.mode"), p.cx, cy, p.cw, {t(Str::fieldBoth), t(Str::fieldBreak), t(Str::fieldCollect)}, static_cast<int>(b.work), &sh);
        if (work >= 0) { b.work = static_cast<FieldWork>(work); touched(); }
        cy += sh + 10;
        const Str about[] = {Str::fieldBothD, Str::fieldBreakD, Str::fieldCollectD};
        cy += ui_.label(t(about[static_cast<int>(b.work)]), p.cx, cy, p.cw, ui_.theme.ink);
        if (b.work != FieldWork::Both) cy += 8 + ui_.label(t(Str::fieldWarn), p.cx, cy + 8, p.cw, ui_.theme.warn);
        if (b.work == FieldWork::Both) {
            cy += 12;
            const float lw = ui_.widthOf(t(Str::seedSlots));
            if (ui_.drawing) gfx_.text(t(Str::seedSlots), {p.cx, cy, lw + 2, 44}, ui_.theme.ink, {15});
            number(makeId("field.slots"), {p.cx + lw + 10, cy, 64, 44}, b.seedSlots, 1, BackgroundConfig::kMaxSeedSlots);
            cy += 44 + 8;
            cy += ui_.label(fill(t(Str::seedSlotsD), std::to_string(b.seedSlots * kSeedsPerSlot)), p.cx, cy, p.cw, ui_.theme.muted, kSmall);
        }
        y = ui_.endPanel(p, cy) + kGap;
    }
    float half = (w - kGap) / 2, right = x + half + kGap;
    float minH = std::max(ui_.naturalHeight(makeId("field")), ui_.naturalHeight(makeId("field.how")));
    float bottom;
    {
        auto p = ui_.beginPanel(makeId("field"), x, y, half, minH);
        float cy = p.cy + heading(t(Str::fieldSize), p.cx, p.cy, p.cw) + 12;
        float c = std::floor(std::min(p.cw / static_cast<float>(most), 26.f)), side = c * static_cast<float>(most);
        Rect grid{p.cx + std::floor((p.cw - side) / 2), cy, side, side};
        Id id = makeId("field.grid");
        ui_.area(id, grid, true, false);
        if (ui_.activeId() == id && (ui_.ev.type == InputEvent::Press || ui_.ev.type == InputEvent::Drag)) {
            int columns = clampTo(static_cast<int>(std::ceil((ui_.ev.x - grid.x) / c)), 1, most);
            int rows = clampTo(static_cast<int>(std::ceil((grid.bottom() - ui_.ev.y) / c)), 1, most);
            if (columns != b.columns || rows != b.rows) {
                b.columns = columns;
                b.rows = rows;
                touched();
            }
        }
        if (ui_.drawing) {
            auto at = [&](int column, int row) { return Rect{grid.x + c * static_cast<float>(column), grid.bottom() - c * static_cast<float>(row + 1), c, c}; };
            for (int i = 0; i < most; ++i)
                for (int k = 0; k < most; ++k) gfx_.fill(at(i, k).inset(0.5f, 0.5f), i < b.columns && k < b.rows ? ui_.theme.accent : ui_.theme.input, 2);
            const float line = 2, m = (c - line) / 2;
            const int lanes = fieldLanes(b.columns, b.rows, b.work);
            auto left = [&](int lane) { return grid.x + c * static_cast<float>(fieldLane(lane, b.columns, b.rows, b.work)); };
            const float up = at(0, b.rows - 1).y, down = at(0, 0).y;
            for (int i = 0; i < lanes; ++i) {
                gfx_.fill({left(i) + m, up + m, line, down - up + line}, ui_.theme.onAccent);
                if (i + 1 < lanes) gfx_.fill({left(i) + m, (i % 2 ? down : up) + m, left(i + 1) - left(i) + line, line}, ui_.theme.onAccent);
            }
            Rect start = at(0, 0), end{left(lanes - 1), lanes % 2 ? up : down, c, c};
            gfx_.circle(end.x + c / 2, end.y + c / 2, 3.5f, ui_.theme.onAccent);
            gfx_.circle(start.x + c / 2, start.y + c / 2, c / 2, ui_.theme.onAccent);
            gfx_.circle(start.x + c / 2, start.y + c / 2, c / 2 - 2, ui_.theme.ok);
        }
        cy += side + 8;
        cy += ui_.label(t(Str::fieldStart), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 12;
        float fw = 64, ww = ui_.widthOf(t(Str::fieldW)), hw = ui_.widthOf(t(Str::fieldH)), fx = p.cx;
        if (ui_.drawing) gfx_.text(t(Str::fieldW), {fx, cy, ww + 2, 44}, ui_.theme.ink, {15});
        fx += ww + 10;
        number(makeId("field.columns"), {fx, cy, fw, 44}, b.columns, 1, most);
        fx += fw + 20;
        if (ui_.drawing) gfx_.text(t(Str::fieldH), {fx, cy, hw + 2, 44}, ui_.theme.ink, {15});
        fx += hw + 10;
        number(makeId("field.rows"), {fx, cy, fw, 44}, b.rows, 1, most);
        cy += 44 + 10;
        std::string info = std::to_string(b.columns * b.rows) + " " + t(Str::blockN) + ", " + t(Str::roughly) + " " + formatClock(fieldSeconds(b.columns, b.rows, b.work));
        cy += ui_.label(info, p.cx, cy, p.cw, ui_.theme.muted, kSmall);
        bottom = ui_.endPanel(p, cy);
    }
    auto p = ui_.beginPanel(makeId("field.how"), right, y, half, minH);
    float cy = p.cy + heading(t(Str::fieldHow), p.cx, p.cy, p.cw) + 12;
    std::vector<std::string> how = {t(Str::field1), t(Str::field2), t(Str::field3), t(Str::field4)};
    if (b.work == FieldWork::Both) how.push_back(fill(t(Str::field5), std::to_string(fieldSlots(b.columns, b.rows, b.seedSlots))));
    how.push_back(t(Str::field6));
    int n = 0;
    for (const std::string& s : how) {
        if (ui_.drawing) gfx_.text(std::to_string(++n) + ".", {p.cx, cy, 22, 21}, ui_.theme.accentText, kBold);
        cy += ui_.label(s, p.cx + 24, cy, p.cw - 24, ui_.theme.ink) + 10;
    }
    cy += 2 + ui_.label(t(Str::fieldNote) + (b.work == FieldWork::Collect ? "" : " " + t(Str::fieldRipe)), p.cx, cy + 2, p.cw, ui_.theme.muted, kSmall);
    return std::max(bottom, ui_.endPanel(p, cy));
}

// One button or key that stays down until the user stops it, and next to it what that is good for.
float App::holdPanel(float x, float y, float w) {
    BackgroundConfig& b = profile().background;
    const float half = (w - kGap) / 2, right = x + half + kGap;
    const float minH = std::max(ui_.naturalHeight(makeId("keep")), ui_.naturalHeight(makeId("keep.about")));
    float bottom;
    {
        auto p = ui_.beginPanel(makeId("keep"), x, y, half, minH);
        float cy = p.cy + heading(t(Str::keepWhat), p.cx, p.cy, p.cw) + 4;
        const bool button = b.holdKey.type == Key::Mouse && b.holdKey.code >= MouseLeft && b.holdKey.code <= MouseMiddle;
        if (uint16_t chosen = mousePicker("keep.button", button ? b.holdKey.code : 0, p.cx, cy, p.cw)) {
            b.holdKey = mouseKey(chosen);
            listen_ = Listen::None;
            touched();
        }
        cy += kMousePickerH + 12;
        const Rect key{p.cx, cy, p.cw, 44};
        if (!button || listen_ == Listen::Hold) keyButton(makeId("keep.key"), key, button ? Key{} : b.holdKey, Listen::Hold, Str::setKey);
        else if (ui_.button(makeId("keep.key"), key, t(Str::keepKey), ButtonKind::Choice)) listen(Listen::Hold);
        bottom = ui_.endPanel(p, cy + 44);
    }
    auto p = ui_.beginPanel(makeId("keep.about"), right, y, half, minH);
    float cy = p.cy + heading(t(Str::keepAbout), p.cx, p.cy, p.cw) + 12;
    cy += ui_.label(t(Str::keepAboutD), p.cx, cy, p.cw, ui_.theme.ink) + 18;
    int n = 0;
    for (Str s : {Str::keep1, Str::keep2, Str::keep3}) {
        if (ui_.drawing) gfx_.text(std::to_string(++n) + ".", {p.cx, cy, 22, 21}, ui_.theme.accentText, kBold);
        cy += ui_.label(t(s), p.cx + 24, cy, p.cw - 24, ui_.theme.ink) + 10;
    }
    return std::max(bottom, ui_.endPanel(p, cy - 10));
}

float App::tryPanel(float x, float y, float w) {
    auto p = ui_.beginPanel(makeId("try"), x, y, w);
    BackgroundConfig& b = profile().background;
    ToolStatus st = engine_->status(Tool::Background);
    bool trying = st.state != RunState::Off && st.macroId == kTryRun;
    float bw = std::max(130.f, ui_.buttonWidth(t(trying ? Str::stop : Str::tryB))), tw = p.cw - bw - 16;
    float cy = p.cy + heading(t(Str::tryB), p.cx, p.cy, tw) + 8;
    if (ui_.button(makeId("try.start"), {p.cx + p.cw - bw, p.cy, bw, 44}, t(trying ? Str::stop : Str::tryB), trying ? ButtonKind::Danger : ButtonKind::Normal, trying || st.state == RunState::Off)) {
        if (trying) engine_->stop(Tool::Background);
        else startTrial();
    }
    cy += ui_.label(t(Str::tryD), p.cx, cy, tw, ui_.theme.muted, kSmall);
    cy = std::max(cy, p.cy + 44);
    if (tryAsk_) {
        cy += 14 + ui_.label(t(Str::tryAsk), p.cx, cy + 14, p.cw, ui_.theme.ink, kBold) + 10;
        const Str answers[] = {Str::tryYes, Str::tryBroke, Str::tryNo};
        float bx = p.cx;
        for (int i = 0; i < 3; ++i) {
            float aw = std::min(ui_.buttonWidth(t(answers[i])), p.cw);
            if (bx > p.cx && bx + aw > p.cx + p.cw) {
                bx = p.cx;
                cy += 52;
            }
            if (ui_.button(makeId("try.answer", i), {bx, cy, aw, 44}, t(answers[i]))) {
                b.tried = static_cast<BackgroundConfig::Tried>(i + 1);
                tryAsk_ = false;
                touched();
            }
            bx += aw + 10;
        }
        cy += 44;
    } else if (b.tried != BackgroundConfig::Untried && !trying) {
        bool good = b.tried == BackgroundConfig::Worked;
        Str result = good ? Str::tryGood : b.tried == BackgroundConfig::Disturbed ? Str::tryMixed : Str::tryBad;
        cy += 12 + ui_.label(t(result), p.cx, cy + 12, p.cw, good ? ui_.theme.ok : ui_.theme.warn);
    }
    return ui_.endPanel(p, cy);
}

float App::backgroundPage(float x, float y, float w) {
    BackgroundConfig& b = profile().background;
    y = toolHead(Tool::Background, x, y, w);
    {
        auto p = ui_.beginPanel(makeId("back.warn"), x, y, w);
        float cy = p.cy + ui_.label(t(Str::backR), p.cx, p.cy, p.cw, ui_.theme.bad);
        if (sameExe(b.exe.substr(0, 6), "Roblox")) cy += 6 + ui_.label(t(Str::backRoblox), p.cx, cy + 6, p.cw, ui_.theme.bad, kBold);
        y = ui_.endPanel(p, cy) + kGap;
    }
    float half = (w - kGap) / 2, right = x + half + kGap;
    float minH = std::max(ui_.naturalHeight(makeId("hotkey", 3)), ui_.naturalHeight(makeId("game")));
    hotkeyPanel(Tool::Background, x, y, half, minH);
    y = gamePanel(right, y, half, minH) + kGap;

    if (isJava(b.exe) && b.title.find("Minecraft") != std::string::npos) {
        auto p = ui_.beginPanel(makeId("back.minecraft"), x, y, w);
        float cy = p.cy + heading("Minecraft", p.cx, p.cy, p.cw) + 8;
        cy += ui_.label(t(Str::backMc), p.cx, cy, p.cw, ui_.theme.ink) + 12;
        const float bw = std::min(ui_.buttonWidth(t(Str::backMcMod)), p.cw);
        if (ui_.button(makeId("back.mod"), {p.cx, cy, bw, 44}, t(Str::backMcMod))) later([this] { openUrl(L"https://www.curseforge.com/minecraft/mc-mods/no-pause-menu"); });
        y = ui_.endPanel(p, cy + 44) + kGap;
    }

    float sh = 0;
    int mode = ui_.segments(makeId("back.mode"), x, y, w, {t(Str::steps), t(Str::keep), t(Str::field)}, b.hold ? 1 : b.field ? 2 : 0, &sh);
    if (mode >= 0) { b.hold = mode == 1; if (!b.hold) b.field = mode == 2; listen_ = Listen::None; touched(); }
    y += sh + kGap;
    if (b.hold) return holdPanel(x, y, w);
    if (b.field) return fieldPanel(x, y, w);

    minH = std::max(ui_.naturalHeight(makeId("steps")), ui_.naturalHeight(makeId("loop")));
    float c = stepsPanel(b, true, x, y, half, minH), d = loopPanel(b, right, y, half, minH);
    return tryPanel(x, std::max(c, d) + kGap, w);
}

// ---- Profiles, settings, devices -----------------------------------------------------------------------

float App::profilesPage(float x, float y, float w) {
    float nw = ui_.buttonWidth(t(Str::newProfile)), iw = ui_.buttonWidth(t(Str::import_));
    if (ui_.drawing) gfx_.text(t(Str::profiles), {x, y, w - nw - iw - 24, 44}, ui_.theme.ink, {28, true});
    if (ui_.button(makeId("profile.new"), {x + w - nw, y, nw, 44}, t(Str::newProfile), ButtonKind::Primary)) ask(Job::NewProfile, 0, "");
    if (ui_.button(makeId("profile.import"), {x + w - nw - 12 - iw, y, iw, 44}, t(Str::import_))) later([this] { importProfile(); });
    y += 44 + kGap;
    y += ui_.label(t(Str::profD), x, y, std::min(w, 620.f), ui_.theme.muted) + kGap;

    float useW = std::max(ui_.buttonWidth(t(Str::use)), ui_.widthOf(t(Str::active), kBold) + 12);
    const Str actions[] = {Str::rename, Str::copy, Str::export_, Str::delete_};
    float row = useW;
    for (Str s : actions) row += 10 + ui_.buttonWidth(t(s), 16);
    for (int i = 0; i < static_cast<int>(s_.profiles.size()); ++i) {
        const Profile& q = s_.profiles[static_cast<size_t>(i)];
        bool active = i == s_.active;
        auto p = ui_.beginPanel(makeId("profile", i), x, y, w, 0, active ? ui_.theme.accent : 0);
        bool below = p.cw - row < 200;
        float tw = below ? p.cw : p.cw - row - 16;
        if (ui_.drawing) {
            gfx_.text(q.name, {p.cx, p.cy, tw, 24}, ui_.theme.ink, {18, true});
            std::string sum = t(Str::mouse) + ": " + (q.mouse.hotkey ? keyName(q.mouse.hotkey) : t(Str::none)) + " · " + t(Str::lock) + ": " +
                              (q.lock.on && !q.lock.exe.empty() ? q.lock.exe : t(Str::off));
            gfx_.text(sum, {p.cx, p.cy + 24, tw, 20}, ui_.theme.muted, kSmall);
        }
        float by = below ? p.cy + 54 : p.cy, bx = below ? p.cx : p.cx + p.cw - row;
        if (active) {
            if (ui_.drawing) gfx_.text(t(Str::active), {bx, by, useW, 44}, ui_.theme.accentText, kBold, below ? Align::Left : Align::Center);
        } else if (ui_.button(makeId("profile.use", i), {bx, by, useW, 44}, t(Str::use), ButtonKind::Primary)) {
            later([this, i] { useProfile(i); });
        }
        bx += useW + 10;
        for (int a = 0; a < 4; ++a) {
            float bw = ui_.buttonWidth(t(actions[a]), 16);
            bool ok = a != 3 || s_.profiles.size() > 1;
            if (ui_.button(makeId("profile.action", i * 4 + a), {bx, by, bw, 44}, t(actions[a]), ButtonKind::Normal, ok)) {
                if (a == 0) ask(Job::RenameProfile, i, q.name);
                if (a == 1) later([this, i] {
                    Profile c = s_.profiles[static_cast<size_t>(i)];
                    c.name += " (" + t(Str::copyS) + ")";
                    s_.profiles.push_back(std::move(c));
                    touched();
                });
                if (a == 2) later([this, i] { exportProfile(s_.profiles[static_cast<size_t>(i)]); });
                if (a == 3) ask(Job::DeleteProfile, i, q.name);
            }
            bx += bw + 10;
        }
        y = ui_.endPanel(p, by + 44) + kGap;
    }
    return y - kGap;
}

float App::settingsPage(float x, float y, float w) {
    if (ui_.drawing) gfx_.text(t(Str::settings), {x, y, w, 34}, ui_.theme.ink, {28, true});
    y += 34 + kGap;
    auto line = [&](const Ui::Panel& p, float at) { if (ui_.drawing) gfx_.fill({p.cx, at, p.cw, 1}, ui_.theme.line); };
    {
        auto p = ui_.beginPanel(makeId("set.look"), x, y, w);
        float cy = p.cy + heading(t(Str::look), p.cx, p.cy, p.cw);
        auto row = [&](Str s) { if (ui_.drawing) gfx_.text(t(s), {p.cx, cy, p.cw / 2, 58}, ui_.theme.ink, {15}); };
        row(Str::lang);
        std::vector<std::string> names{kLanguages, kLanguages + 4};
        float sw = ui_.selectWidth(names);
        int i = ui_.select(makeId("set.lang"), {p.cx + p.cw - sw, cy + 7, sw, 44}, names, static_cast<int>(s_.lang));
        if (i >= 0) { s_.lang = static_cast<Lang>(i); touched(); }
        cy += 58;
        line(p, cy);
        row(Str::theme);
        i = ui_.segments(makeId("set.theme"), p.cx + p.cw, cy + 6, p.cw / 2, {t(Str::dark), t(Str::light)}, s_.lightTheme, nullptr, true, true);
        if (i >= 0) { s_.lightTheme = i == 1; touched(); }
        cy += 58;
        line(p, cy);
        row(Str::accent);
        float ax = p.cx + p.cw - 6 * 48 + 4;
        for (int a = 0; a < 6; ++a, ax += 48) {
            Id id = makeId("accent", a);
            Rect r{ax, cy + 7, 44, 44};
            if (ui_.area(id, r)) { s_.accent = static_cast<Accent>(a); touched(); }
            if (ui_.drawing) {
                gfx_.circle(ax + 22, cy + 29, 15, rgb(kAccents[a]));
                if (static_cast<int>(s_.accent) == a) gfx_.ring(ax + 22, cy + 29, 20.5f, ui_.theme.ink, 2);
                else if (ui_.isHot(id)) gfx_.ring(ax + 22, cy + 29, 20.5f, ui_.theme.line, 2);
            }
            ui_.focusRing(id, r, 22);
        }
        y = ui_.endPanel(p, cy + 54) + kGap;
    }
    {
        auto p = ui_.beginPanel(makeId("set.panic"), x, y, w);
        float cy = p.cy + heading(t(Str::panic), p.cx, p.cy, p.cw) + 10;
        float kw = keyButtonWidth(s_.panicKey, Str::none), extra = s_.panicKey && listen_ != Listen::Panic ? 52.f : 0.f;
        float tw = p.cw - kw - 52 - 16, th = ui_.label(t(Str::panicD), p.cx, cy, tw, ui_.theme.ink);
        keyButton(makeId("panic.key"), {p.cx + p.cw - kw - extra, cy, kw, 44}, s_.panicKey, Listen::Panic, Str::none);
        if (extra > 0 && ui_.iconButton(makeId("panic.clear"), {p.cx + p.cw - 44, cy, 44, 44}, kCross, true, false, 14)) { s_.panicKey = {}; touched(); }
        if (listen_ == Listen::Panic) th += 4 + ui_.label(t(Str::listenD), p.cx, cy + th + 4, tw, ui_.theme.muted, kSmall);
        else if (!s_.panicKey) th += 4 + ui_.label(t(Str::unassigned), p.cx, cy + th + 4, tw, ui_.theme.warn, kSmall);
        y = ui_.endPanel(p, cy + std::max(th, 44.f)) + kGap;
    }
    {
        auto p = ui_.beginPanel(makeId("set.sound"), x, y, w);
        float cy = p.cy + heading(t(Str::sound), p.cx, p.cy, p.cw) + 4;
        if (ui_.checkbox(makeId("snd.use"), p.cx, cy + 10, p.cw, t(Str::sndUse), s_.sounds)) { s_.sounds = !s_.sounds; touched(); }
        cy += 56;
        for (bool on : {true, false}) {
            std::string& own = on ? s_.soundOn : s_.soundOff;
            line(p, cy);
            float bx = p.cx + p.cw, bw = ui_.buttonWidth(t(Str::sndPick));
            if (!own.empty()) {
                bx -= 44;
                if (ui_.iconButton(makeId("snd.clear", on), {bx, cy + 7, 44, 44}, kCross, true, false, 14)) { own.clear(); touched(); }
                bx -= 8;
            }
            bx -= bw;
            if (ui_.button(makeId("snd.pick", on), {bx, cy + 7, bw, 44}, t(Str::sndPick))) later([this, on] { chooseSound(on); });
            bw = ui_.buttonWidth(t(Str::sndPlay));
            bx -= bw + 8;
            if (ui_.button(makeId("snd.play", on), {bx, cy + 7, bw, 44}, t(Str::sndPlay))) testSound(on);
            if (ui_.drawing) {
                gfx_.text(t(on ? Str::sndOn : Str::sndOff), {p.cx, cy + 8, bx - p.cx - 12, 22}, ui_.theme.ink, {15});
                gfx_.text(own.empty() ? t(Str::sndOurs) : own, {p.cx, cy + 30, bx - p.cx - 12, 20}, ui_.theme.muted, kSmall);
            }
            cy += 58;
        }
        line(p, cy);
        cy += 12 + ui_.label(t(Str::sndD), p.cx, cy + 12, p.cw, ui_.theme.muted, kSmall);
        y = ui_.endPanel(p, cy) + kGap;
    }
    {
        auto p = ui_.beginPanel(makeId("set.app"), x, y, w);
        float cy = p.cy + heading(t(Str::app), p.cx, p.cy, p.cw) + 4;
        if (ui_.checkbox(makeId("set.boot"), p.cx, cy + 10, p.cw, t(Str::boot), startsWithWindows_)) {
            if (setStartWithWindows(!startsWithWindows_)) startsWithWindows_ = !startsWithWindows_;
            else say(t(Str::bootBad));
        }
        cy += 56;
        for (Str s : {Str::trayD, Str::updD, Str::backupD}) {
            line(p, cy);
            cy += 17 + ui_.label(t(s), p.cx, cy + 17, p.cw, ui_.theme.ink) + 16;
        }
        line(p, cy);
        float bw = ui_.buttonWidth(t(Str::showB));
        if (ui_.drawing) gfx_.text(t(Str::riskAgain), {p.cx, cy, p.cw - bw, 58}, ui_.theme.ink, {15});
        if (ui_.button(makeId("set.risk"), {p.cx + p.cw - bw, cy + 7, bw, 44}, t(Str::showB))) dialog_ = Dialog::Risk;
        y = ui_.endPanel(p, cy + 54) + kGap;
    }
    auto p = ui_.beginPanel(makeId("set.about"), x, y, w);
    float cy = p.cy + heading(t(Str::about), p.cx, p.cy, p.cw) + 12;
    logo({p.cx, cy, 120, 88}, 28);
    if (ui_.drawing) gfx_.text("MiniFix v" MINIFIX_VERSION, {p.cx + 134, cy, p.cw - 134, 88}, ui_.theme.ink, {18, true});
    cy += 100;
    cy += ui_.label(t(Str::lic), p.cx, cy, std::min(p.cw, 620.f), ui_.theme.muted, kSmall);
    return ui_.endPanel(p, cy);
}

float App::devicesPage(float x, float y, float w) {
    if (ui_.drawing) gfx_.text(t(Str::devices), {x, y, w, 34}, ui_.theme.ink, {28, true});
    y += 34 + kGap;
    float half = (w - kGap) / 2, right = x + half + kGap;
    float minH = std::max(ui_.naturalHeight(makeId("dev.pick")), ui_.naturalHeight(makeId("dev.how")));
    float bottom;
    {
        auto p = ui_.beginPanel(makeId("dev.pick"), x, y, half, minH);
        float cy = p.cy + heading(t(Str::devPick), p.cx, p.cy, p.cw) + 12;
        struct Row { std::string id, name, kind; };
        std::vector<Row> rows{{"", t(Str::devices), t(Str::devAll)}};
        bool found = s_.deviceId.empty();
        for (const Device& d : devices_) {
            rows.push_back({d.id, d.name.empty() ? t(Str::unkDev) : d.name, t(d.mouse && d.keyboard ? Str::dMK : d.mouse ? Str::dM : Str::dK)});
            found |= d.id == s_.deviceId;
        }
        if (!found) rows.push_back({s_.deviceId, s_.deviceName.empty() ? t(Str::unkDev) : s_.deviceName, t(Str::devGone)});
        float h = 12 + 62 * static_cast<float>(rows.size()) - 2;
        if (ui_.drawing) gfx_.fill({p.cx, cy, p.cw, h}, ui_.theme.input, 8);
        cy += 6;
        int i = 0;
        for (const Row& q : rows) {
            Id id = makeId("device", i++);
            Rect r{p.cx + 6, cy, p.cw - 12, 60};
            bool on = q.id == s_.deviceId;
            if (ui_.area(id, r) && !on) {
                s_.deviceId = q.id;
                s_.deviceName = q.id.empty() ? "" : q.name;
                touched();
            }
            if (ui_.drawing) {
                if (on || ui_.isHot(id)) gfx_.fill(r, ui_.theme.hover, 6);
                if (on) gfx_.stroke(r, ui_.theme.accent, 1.5f, 6);
                gfx_.ring(r.x + 21, r.y + 30, 9.5f, on ? ui_.theme.accent : ui_.theme.muted, on ? 2.f : 1.f);
                if (on) gfx_.circle(r.x + 21, r.y + 30, 5.5f, ui_.theme.accent);
                gfx_.text(q.name, {r.x + 42, r.y + 9, r.w - 50, 22}, ui_.theme.ink, kBold);
                gfx_.text(q.kind, {r.x + 42, r.y + 31, r.w - 50, 20}, ui_.theme.muted, kSmall);
            }
            ui_.focusRing(id, r.inset(3, 3), 4);
            cy += 62;
        }
        bottom = ui_.endPanel(p, cy + 4);
    }
    auto p = ui_.beginPanel(makeId("dev.how"), right, y, half, minH);
    float cy = p.cy + heading(t(Str::devHow), p.cx, p.cy, p.cw) + 12;
    for (Str s : {Str::dev1, Str::dev2, Str::dev3, Str::dev5}) cy += ui_.label(t(s), p.cx, cy, p.cw, ui_.theme.ink) + 12;
    cy += ui_.label(t(Str::dev4), p.cx, cy, p.cw, ui_.theme.warn);
    return std::max(bottom, ui_.endPanel(p, cy));
}

// ---- Dialogs ----------------------------------------------------------------------------------------------

void App::dialogs(float w, float h) {
    ui_.modal();
    if (ui_.drawing) gfx_.fill({0, 0, w, h}, 0xAA000000);
    Id panel = makeId("dialog", static_cast<int>(dialog_));
    float dw = 560, dh = ui_.naturalHeight(panel), x = (w - dw) / 2, y = std::max(kHeader + 8, (h - dh) / 2);
    if (ui_.drawing) gfx_.fill({x - 1, y - 1, dw + 2, dh + 2}, ui_.theme.line, 13);
    auto p = ui_.beginPanel(panel, x, y, dw, 0, 0, 24, 22);
    float cy = p.cy;
    auto title = [&](const std::string& s) { cy += ui_.label(s, p.cx, cy, p.cw, ui_.theme.ink, {28, true}) + 16; };
    std::string cancel = t(Str::cancel);

    switch (dialog_) {
        case Dialog::Risk: {
            float sh;
            int i = ui_.segments(makeId("risk.lang"), p.cx, cy, p.cw, {kLanguages, kLanguages + 4}, static_cast<int>(s_.lang), &sh);
            if (i >= 0) { s_.lang = static_cast<Lang>(i); touched(); }
            cy += sh + 16;
            title(t(Str::welcome));
            cy += ui_.label(t(Str::risk1), p.cx, cy, p.cw, ui_.theme.ink) + 16;
            cy += ui_.label(t(Str::risk2), p.cx, cy, p.cw, ui_.theme.bad) + 16;
            if (ui_.button(makeId("risk.ok"), {p.cx, cy, p.cw, 44}, t(Str::gotIt), ButtonKind::Primary)) {
                dialog_ = Dialog::None;
                s_.riskAccepted = true;
                touched();
            }
            break;
        }
        case Dialog::Windows: {
            title(t(Str::winPick));
            cy += ui_.label(t(Str::winD), p.cx, cy, p.cw, ui_.theme.muted, kSmall) + 16;
            float n = static_cast<float>(windows_.size());
            float lh = clampTo(12 + 46 * n, 80.f, std::max(120.f, std::min(400.f, h - 330)));
            if (ui_.drawing) {
                gfx_.fill({p.cx, cy, p.cw, lh}, ui_.theme.input, 8);
                if (windows_.empty()) gfx_.text(t(Str::winNone), {p.cx, cy, p.cw, lh}, ui_.theme.muted, {15}, Align::Center);
            }
            float ly = ui_.beginScroll(makeId("window.list"), {p.cx, cy + 2, p.cw, lh - 4}) + 4;
            const std::string& chosen = pickGame_ ? background().exe : profile().lock.exe;
            // The lock takes every window of the program, Auto-Farm works in one.
            const HWND game = pickGame_ && ui_.drawing ? findGame(windows_, chosen, background().title, chosenGame()).window : nullptr;
            for (size_t i = 0; i < windows_.size(); ++i, ly += 46) {
                const OpenWindow& o = windows_[i];
                Id id = makeId("window", static_cast<int>(i));
                Rect r{p.cx + 6, ly, p.cw - 12, 44};
                if (ui_.area(id, r)) later([this, o] { chooseWindow(o); });
                if (ui_.drawing) {
                    bool on = pickGame_ ? o.window == game : sameExe(o.exe, chosen);
                    if (on || ui_.isHot(id)) gfx_.fill(r, ui_.theme.hover, 6);
                    if (on) gfx_.stroke(r, ui_.theme.accent, 1.5f, 6);
                    float ew = std::min(ui_.widthOf(o.exe, kSmall), 200.f);
                    gfx_.text(o.title, {r.x + 10, r.y, r.w - ew - 30, 44}, ui_.theme.ink, {15});
                    gfx_.text(o.exe, {r.right() - ew - 10, r.y, ew, 44}, ui_.theme.muted, kSmall, Align::Right);
                }
                ui_.focusRing(id, r.inset(3, 3), 4);
            }
            ui_.endScroll(ly + 2);
            cy += lh + 16;
            float half = (p.cw - 12) / 2;
            if (ui_.button(makeId("window.refresh"), {p.cx, cy, half, 44}, t(Str::refresh))) windows_ = listOpenWindows();
            if (ui_.button(makeId("window.cancel"), {p.cx + half + 12, cy, half, 44}, cancel)) dialog_ = Dialog::None;
            break;
        }
        case Dialog::Name: {
            title(t(job_ == Job::NewProfile ? Str::newProfile : job_ == Job::NewMacro ? Str::newMacro : Str::rename));
            cy += ui_.label(t(Str::name), p.cx, cy, p.cw, ui_.theme.muted, {14}) + 6;
            bool enter = ui_.ev.type == InputEvent::KeyDown && ui_.ev.vk == VK_RETURN, committed = false;
            ui_.textField(makeId("name"), {p.cx, cy, p.cw, 44}, name_, true, &committed, 40);
            cy += 60;
            bool ok = name_.find_first_not_of(' ') != std::string::npos;
            float sw = ui_.buttonWidth(t(Str::save));
            if (ui_.button(makeId("name.save"), {p.cx, cy, sw, 44}, t(Str::save), ButtonKind::Primary, ok) || (committed && enter && ok)) finishName();
            if (ui_.button(makeId("name.cancel"), {p.cx + sw + 12, cy, ui_.buttonWidth(cancel), 44}, cancel)) dialog_ = Dialog::None;
            break;
        }
        case Dialog::Delete: {
            title(t(Str::delete_) + ": " + name_);
            cy += ui_.label(t(Str::delD), p.cx, cy, p.cw, ui_.theme.ink) + 16;
            float sw = ui_.buttonWidth(t(Str::delete_));
            if (ui_.button(makeId("delete.ok"), {p.cx, cy, sw, 44}, t(Str::delete_), ButtonKind::Danger)) finishDelete();
            if (ui_.button(makeId("delete.cancel"), {p.cx + sw + 12, cy, ui_.buttonWidth(cancel), 44}, cancel)) dialog_ = Dialog::None;
            break;
        }
        case Dialog::None: break;
    }
    ui_.endPanel(p, cy + 44, 22);
}

}  // namespace mf
