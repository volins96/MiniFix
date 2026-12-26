// SPDX-License-Identifier: GPL-3.0-only
#include "gfx.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace mf {

Rect Rect::clippedTo(const Rect& o) const {
    float l = std::max(x, o.x), t = std::max(y, o.y);
    float r = std::min(right(), o.right()), b = std::min(bottom(), o.bottom());
    return {l, t, std::max(0.f, r - l), std::max(0.f, b - t)};
}

static D2D1_RECT_F d2(Rect r) { return {r.x, r.y, r.right(), r.bottom()}; }

bool Gfx::init() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.put()))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite_.put())))) return false;

    Com<IDWriteFontCollection> fonts;
    if (FAILED(dwrite_->GetSystemFontCollection(fonts.put(), FALSE))) return false;
    for (const wchar_t* name : {L"Segoe UI Variable Text", L"Segoe UI", L"Noto Sans", L"Arial", L"Tahoma"}) {
        UINT32 index;
        BOOL exists = FALSE;
        if (SUCCEEDED(fonts->FindFamilyName(name, &index, &exists)) && exists) {
            family_ = name;
            break;
        }
    }
    if (family_.empty()) family_ = L"Segoe UI";

    D2D1_STROKE_STYLE_PROPERTIES p{};
    p.dashStyle = D2D1_DASH_STYLE_CUSTOM;
    p.miterLimit = 10;
    float dashes[] = {3, 2};
    d2d_->CreateStrokeStyle(p, dashes, 2, dash_.put());
    p.dashStyle = D2D1_DASH_STYLE_SOLID;
    d2d_->CreateStrokeStyle(p, nullptr, 0, miter_.put());
    return true;
}

bool Gfx::begin(HWND window, Color background) {
    if (!target_) {
        RECT rc;
        GetClientRect(window, &rc);
        D2D1_SIZE_U size{static_cast<UINT32>(std::max(1L, rc.right)), static_cast<UINT32>(std::max(1L, rc.bottom))};
        // Drawn by the processor on purpose: the window only changes when the user
        // does something, and this way no graphics driver is loaded next to a game.
        D2D1_RENDER_TARGET_PROPERTIES rp{};
        rp.type = D2D1_RENDER_TARGET_TYPE_SOFTWARE;
        rp.dpiX = rp.dpiY = 96;
        D2D1_HWND_RENDER_TARGET_PROPERTIES hp{window, size, D2D1_PRESENT_OPTIONS_NONE};
        if (FAILED(d2d_->CreateHwndRenderTarget(rp, hp, target_.put()))) return false;
        if (FAILED(target_->CreateSolidColorBrush(D2D1_COLOR_F{0, 0, 0, 1}, brush_.put()))) return false;
    }
    if (target_->CheckWindowState() & D2D1_WINDOW_STATE_OCCLUDED) return false;
    opacity_ = 1;
    target_->BeginDraw();
    target_->SetTransform(D2D1_MATRIX_3X2_F{{{1, 0, 0, 1, 0, 0}}});
    target_->SetDpi(dpi_, dpi_);
    target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    D2D1_COLOR_F c{(background >> 16 & 255) / 255.f, (background >> 8 & 255) / 255.f, (background & 255) / 255.f, 1};
    target_->Clear(&c);
    return true;
}

void Gfx::end() {
    if (target_->EndDraw() == static_cast<HRESULT>(D2DERR_RECREATE_TARGET)) releaseTarget();
}

void Gfx::releaseTarget() {
    brush_.reset();
    target_.reset();
    layouts_.clear();
}

void Gfx::resize(UINT w, UINT h) {
    D2D1_SIZE_U size{std::max(1u, w), std::max(1u, h)};
    if (target_ && FAILED(target_->Resize(&size))) releaseTarget();
}

ID2D1SolidColorBrush* Gfx::brush(Color c) {
    brush_->SetColor(D2D1_COLOR_F{(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, (c >> 24) / 255.f * opacity_});
    return brush_.get();
}

IDWriteTextFormat* Gfx::format(TextStyle s) {
    int key = static_cast<int>(s.size * 10) * 4 + s.bold * 2 + s.wrap;
    auto& f = formats_[key];
    if (!f) {
        dwrite_->CreateTextFormat(family_.c_str(), nullptr, s.bold ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
                                  DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, s.size, L"", f.put());
        if (f) {
            f->SetWordWrapping(s.wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
            if (!s.wrap) {
                DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
                Com<IDWriteInlineObject> dots;
                dwrite_->CreateEllipsisTrimmingSign(f.get(), dots.put());
                f->SetTrimming(&t, dots.get());
            }
        }
    }
    return f.get();
}

IDWriteTextLayout* Gfx::layout(const std::string& text, TextStyle s, float maxWidth) {
    std::string key = std::to_string(static_cast<int>(s.size * 10) * 4 + s.bold * 2 + s.wrap) + ',' + std::to_string(static_cast<int>(maxWidth * 4)) + ',' + text;
    auto it = layouts_.find(key);
    if (it != layouts_.end()) return it->second.get();
    if (layouts_.size() > 600) layouts_.clear();
    std::wstring w = wide(text);
    Com<IDWriteTextLayout> l;
    IDWriteTextFormat* f = format(s);
    if (!f) return nullptr;
    dwrite_->CreateTextLayout(w.c_str(), static_cast<UINT32>(w.size()), f, std::max(0.f, maxWidth), 10000, l.put());
    return layouts_.emplace(std::move(key), std::move(l)).first->second.get();
}

D2D1_SIZE_F Gfx::measure(const std::string& text, TextStyle s, float maxWidth) {
    IDWriteTextLayout* l = layout(text, s, maxWidth);
    if (!l) return {0, 0};
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    // Whole pixels, so that the measured text is never trimmed by rounding.
    return {std::ceil(m.widthIncludingTrailingWhitespace) + 1, std::ceil(m.height)};
}

void Gfx::text(const std::string& text, Rect r, Color c, TextStyle s, Align align) {
    if (text.empty() || r.w <= 0) return;
    IDWriteTextLayout* l = layout(text, s, r.w);
    if (!l) return;
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    float x = r.x, y = r.y;
    if (align == Align::Center) x += (r.w - m.width) / 2;
    if (align == Align::Right) x += r.w - m.width;
    if (!s.wrap) y += (r.h - m.height) / 2;
    float px = 96 / dpi_;
    target_->DrawTextLayout({std::round(x / px) * px, std::round(y / px) * px}, l, brush(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
}

float Gfx::caretX(const std::string& text, TextStyle s, UINT32 index) {
    IDWriteTextLayout* l = layout(text, s, 5000);
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m;
    if (l) l->HitTestTextPosition(index, FALSE, &x, &y, &m);
    return x;
}

UINT32 Gfx::caretIndex(const std::string& text, TextStyle s, float x) {
    IDWriteTextLayout* l = layout(text, s, 5000);
    BOOL trailing = FALSE, inside = FALSE;
    DWRITE_HIT_TEST_METRICS m{};
    if (!l || FAILED(l->HitTestPoint(x, 5, &trailing, &inside, &m))) return 0;
    return m.textPosition + (trailing ? m.length : 0);
}

void Gfx::fill(Rect r, Color c, float radius) {
    if (radius > 0) {
        D2D1_ROUNDED_RECT rr{d2(r), radius, radius};
        target_->FillRoundedRectangle(&rr, brush(c));
    } else {
        D2D1_RECT_F q = d2(r);
        target_->FillRectangle(&q, brush(c));
    }
}

void Gfx::stroke(Rect r, Color c, float width, float radius, bool dashed) {
    r = r.inset(width / 2, width / 2);
    D2D1_ROUNDED_RECT rr{d2(r), radius, radius};
    target_->DrawRoundedRectangle(&rr, brush(c), width, dashed ? dash_.get() : nullptr);
}

void Gfx::circle(float cx, float cy, float radius, Color c) {
    D2D1_ELLIPSE e{{cx, cy}, radius, radius};
    target_->FillEllipse(&e, brush(c));
}

void Gfx::ring(float cx, float cy, float radius, Color c, float width) {
    D2D1_ELLIPSE e{{cx, cy}, radius, radius};
    target_->DrawEllipse(&e, brush(c), width, nullptr);
}

void Gfx::gradient(Rect r) {
    if (r.w <= 0) return;
    auto color = [this](uint32_t c) { return D2D1_COLOR_F{(c >> 16 & 255) / 255.f, (c >> 8 & 255) / 255.f, (c & 255) / 255.f, opacity_}; };
    D2D1_GRADIENT_STOP stops[] = {{0, color(0x7A2FB0)}, {0.45f, color(0xFF4D97)}, {1, color(0xFFB066)}};
    Com<ID2D1GradientStopCollection> list;
    Com<ID2D1LinearGradientBrush> b;
    if (FAILED(target_->CreateGradientStopCollection(stops, 3, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, list.put()))) return;
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES p{{r.x, 0}, {r.right(), 0}};
    if (FAILED(target_->CreateLinearGradientBrush(&p, nullptr, list.get(), b.put()))) return;
    D2D1_RECT_F q = d2(r);
    target_->FillRectangle(&q, b.get());
}

// Supports the commands used by the icons: M L H V C Q A(as circle arcs) Z and lower case.
ID2D1PathGeometry* Gfx::geometry(const char* data, bool filled) {
    auto& g = paths_[data];
    if (g) return g.get();
    Com<ID2D1GeometrySink> sink;
    if (FAILED(d2d_->CreatePathGeometry(g.put())) || FAILED(g->Open(sink.put()))) return nullptr;
    const char* p = data;
    auto num = [&p] {
        while (*p == ' ' || *p == ',') ++p;
        float sign = 1, v = 0, scale = 1;
        if (*p == '-') { sign = -1; ++p; }
        for (; *p >= '0' && *p <= '9'; ++p) v = v * 10 + static_cast<float>(*p - '0');
        if (*p == '.')
            for (++p; *p >= '0' && *p <= '9'; ++p) v += static_cast<float>(*p - '0') * (scale /= 10);
        return sign * v;
    };
    D2D1_POINT_2F at{0, 0}, first{0, 0};
    bool open = false;
    auto close = [&](D2D1_FIGURE_END e) { if (open) sink->EndFigure(e); open = false; };
    auto ensure = [&] { if (!open) sink->BeginFigure(at, filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); open = true; };
    char cmd = 0;
    for (;;) {
        while (*p == ' ' || *p == ',') ++p;
        if (!*p) break;
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z')) cmd = *p++;
        bool rel = cmd >= 'a';
        float ox = rel ? at.x : 0, oy = rel ? at.y : 0;
        switch (rel ? cmd - 32 : cmd) {
            case 'M':
                close(D2D1_FIGURE_END_OPEN);
                at.x = ox + num(); at.y = oy + num();
                first = at;
                cmd = rel ? 'l' : 'L';
                break;
            case 'L': ensure(); at.x = ox + num(); at.y = oy + num(); sink->AddLine(at); break;
            case 'H': ensure(); at.x = ox + num(); sink->AddLine(at); break;
            case 'V': ensure(); at.y = oy + num(); sink->AddLine(at); break;
            case 'C': {
                ensure();
                D2D1_BEZIER_SEGMENT b;
                b.point1.x = ox + num(); b.point1.y = oy + num();
                b.point2.x = ox + num(); b.point2.y = oy + num();
                b.point3.x = ox + num(); b.point3.y = oy + num();
                sink->AddBezier(&b);
                at = b.point3;
                break;
            }
            case 'A': {
                ensure();
                D2D1_ARC_SEGMENT a{};
                a.size.width = num(); a.size.height = num();
                a.rotationAngle = num();
                a.arcSize = num() != 0 ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;
                a.sweepDirection = num() != 0 ? D2D1_SWEEP_DIRECTION_CLOCKWISE : D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE;
                a.point.x = ox + num(); a.point.y = oy + num();
                sink->AddArc(&a);
                at = a.point;
                break;
            }
            case 'Z': close(D2D1_FIGURE_END_CLOSED); at = first; break;
            default: close(D2D1_FIGURE_END_OPEN); sink->Close(); return g.get();
        }
    }
    close(D2D1_FIGURE_END_OPEN);
    sink->Close();
    return g.get();
}

void Gfx::path(const char* data, Rect t, float bx, float by, float bw, float bh, Color c, float strokeWidth, bool filled) {
    ID2D1PathGeometry* g = geometry(data, filled);
    if (!g) return;
    float s = std::min(t.w / bw, t.h / bh);
    float dx = t.x + (t.w - bw * s) / 2 - bx * s, dy = t.y + (t.h - bh * s) / 2 - by * s;
    D2D1_MATRIX_3X2_F m{{{s, 0, 0, s, dx, dy}}};
    target_->SetTransform(&m);
    if (filled) target_->FillGeometry(g, brush(c), nullptr);
    else target_->DrawGeometry(g, brush(c), strokeWidth, miter_.get());
    D2D1_MATRIX_3X2_F id{{{1, 0, 0, 1, 0, 0}}};
    target_->SetTransform(&id);
}

void Gfx::pushClip(Rect r) {
    D2D1_RECT_F q = d2(r);
    target_->PushAxisAlignedClip(&q, D2D1_ANTIALIAS_MODE_ALIASED);
}
void Gfx::popClip() { target_->PopAxisAlignedClip(); }

}  // namespace mf
