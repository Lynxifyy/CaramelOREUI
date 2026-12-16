#pragma once

#include <cstddef>
#include <vector>

namespace caramel::ui {

struct Rect {
    float x{0.0F};
    float y{0.0F};
    float w{0.0F};
    float h{0.0F};

    [[nodiscard]] float right() const noexcept { return x + w; }
    [[nodiscard]] float bottom() const noexcept { return y + h; }
    [[nodiscard]] bool contains(float px, float py) const noexcept {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
    [[nodiscard]] Rect inset(float amount) const noexcept {
        return Rect{x + amount, y + amount, w - 2.0F * amount, h - 2.0F * amount};
    }
    [[nodiscard]] Rect intersect(const Rect& other) const noexcept;
};

struct Padding {
    float left{0.0F};
    float top{0.0F};
    float right{0.0F};
    float bottom{0.0F};

    static Padding all(float value) { return Padding{value, value, value, value}; }
    static Padding symmetric(float horizontal, float vertical) {
        return Padding{horizontal, vertical, horizontal, vertical};
    }
    [[nodiscard]] Rect apply(const Rect& rect) const noexcept;
};

enum class Axis { Row, Column };

struct FlexItem {
    float basis{0.0F};
    float grow{0.0F};
    float shrink{1.0F};
    float minSize{0.0F};
    float maxSize{1.0e9F};
};

/// CSS-flex-like single-axis layout. Items keep `basis`, share positive free
/// space by `grow`, and give back negative space weighted by `basis * shrink`.
/// The result is deterministic for identical inputs, which is what makes the
/// scrolling lists stop jittering between frames.
std::vector<float> flexSizes(float available, const std::vector<FlexItem>& items,
                             float gap = 0.0F);

/// Convenience wrapper returning rectangles for each item.
std::vector<Rect> layoutFlex(const Rect& container, Axis axis, float gap,
                             const std::vector<FlexItem>& items);

/// Clamps a scroll offset to [0, content - viewport]; a zero-height content
/// window yields 0 instead of a negative range.
float clampScroll(float offset, float contentSize, float viewportSize);
float maxScroll(float contentSize, float viewportSize);

/// Rubber-band overscroll used at the ends of a list.
float rubberBand(float overshoot, float dimension);

struct ScrollState {
    float offset{0.0F};
    float velocity{0.0F};
    float contentSize{0.0F};
    float viewportSize{0.0F};

    void clamp() { offset = clampScroll(offset, contentSize, viewportSize); }
    [[nodiscard]] float maxOffset() const { return maxScroll(contentSize, viewportSize); }
    [[nodiscard]] float progress() const;
};

/// Row/column grid used by the worlds and settings lists.
std::vector<Rect> grid(const Rect& container, float cellWidth, float cellHeight, float gap,
                       std::size_t count);

}  // namespace caramel::ui
