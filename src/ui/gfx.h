// SPDX-License-Identifier: GPL-3.0-only
// Thin drawing layer over Direct2D and DirectWrite. Sizes are in
// device-independent pixels.
#pragma once
#include "../platform/win.h"

#include <d2d1.h>
#include <dwrite.h>

#include <cstdint>
#include <string>
#include <unordered_map>

namespace mf {

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect inset(float dx, float dy) const { return {x + dx, y + dy, w - 2 * dx, h - 2 * dy}; }
    Rect clippedTo(const Rect& o) const;
};

using Color = uint32_t;  // 0xAARRGGBB
constexpr Color rgb(uint32_t c) { return 0xFF000000 | c; }

template <class T>
class Com {
public:
    Com() = default;
    Com(const Com&) = delete;
    Com(Com&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    Com& operator=(const Com&) = delete;
    ~Com() { reset(); }
    void reset() { if (p_) p_->Release(); p_ = nullptr; }
    T** put() { reset(); return &p_; }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    explicit operator bool() const { return p_ != nullptr; }
private:
    T* p_ = nullptr;
};

enum class Align { Left, Center, Right };

struct TextStyle {
    float size = 15;
    bool bold = false;
    bool wrap = false;
};

class Gfx {
public:
    bool init();
    void setDpi(float dpi) { dpi_ = dpi; }
    float dpi() const { return dpi_; }

    // Returns false when nothing can be drawn now.
    bool begin(HWND window, Color background);
    void end();
    // Frees everything that belongs to the visible window.
    void releaseTarget();
    void resize(UINT w, UINT h);

    D2D1_SIZE_F measure(const std::string& text, TextStyle style, float maxWidth);
    // Draws inside the rectangle, vertically centred unless the style wraps.
    void text(const std::string& text, Rect r, Color c, TextStyle style, Align align = Align::Left);
    // Distance from the left edge to the caret in front of UTF-16 unit `index`.
    float caretX(const std::string& text, TextStyle style, UINT32 index);
    UINT32 caretIndex(const std::string& text, TextStyle style, float x);

    void fill(Rect r, Color c, float radius = 0);
    void stroke(Rect r, Color c, float width, float radius = 0, bool dashed = false);
    void circle(float cx, float cy, float radius, Color c);
    void ring(float cx, float cy, float radius, Color c, float width);
    void gradient(Rect r);  // purple to orange, for the speed slider
    // Draws path data ("M4 4h6v6H4z") scaled from its own view box.
    void path(const char* data, Rect target, float boxX, float boxY, float boxW, float boxH, Color c, float strokeWidth, bool filled = false);

    void pushClip(Rect r);
    void popClip();
    void setOpacity(float o) { opacity_ = o; }

private:
    IDWriteTextLayout* layout(const std::string& text, TextStyle style, float maxWidth);
    IDWriteTextFormat* format(TextStyle style);
    ID2D1PathGeometry* geometry(const char* data, bool filled);
    ID2D1SolidColorBrush* brush(Color c);

    Com<ID2D1Factory> d2d_;
    Com<IDWriteFactory> dwrite_;
    Com<ID2D1HwndRenderTarget> target_;
    Com<ID2D1SolidColorBrush> brush_;
    Com<ID2D1StrokeStyle> dash_, miter_;
    std::wstring family_;
    std::unordered_map<int, Com<IDWriteTextFormat>> formats_;
    std::unordered_map<std::string, Com<IDWriteTextLayout>> layouts_;
    std::unordered_map<const char*, Com<ID2D1PathGeometry>> paths_;
    float dpi_ = 96, opacity_ = 1;
};

}  // namespace mf
