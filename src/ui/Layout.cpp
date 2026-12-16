#include "ui/Layout.h"

#include <algorithm>
#include <cmath>

namespace caramel::ui {

Rect Rect::intersect(const Rect& other) const noexcept {
    const float left = std::max(x, other.x);
    const float top = std::max(y, other.y);
    const float rightEdge = std::min(right(), other.right());
    const float bottomEdge = std::min(bottom(), other.bottom());
    if (rightEdge <= left || bottomEdge <= top) {
        return Rect{left, top, 0.0F, 0.0F};
    }
    return Rect{left, top, rightEdge - left, bottomEdge - top};
}

Rect Padding::apply(const Rect& rect) const noexcept {
    return Rect{rect.x + left, rect.y + top,
                std::max(0.0F, rect.w - left - right),
                std::max(0.0F, rect.h - top - bottom)};
}

std::vector<float> flexSizes(float available, const std::vector<FlexItem>& items, float gap) {
    std::vector<float> sizes(items.size(), 0.0F);
    if (items.empty()) {
        return sizes;
    }
    const float totalGap = gap * static_cast<float>(items.size() - 1);
    float used = totalGap;
    for (std::size_t i = 0; i < items.size(); ++i) {
        sizes[i] = std::clamp(items[i].basis, items[i].minSize, items[i].maxSize);
        used += sizes[i];
    }

    float free = available - used;
    if (free > 0.0F) {
        float growTotal = 0.0F;
        for (const auto& item : items) growTotal += std::max(item.grow, 0.0F);
        if (growTotal > 0.0F) {
            for (std::size_t i = 0; i < items.size(); ++i) {
                const float share = std::max(items[i].grow, 0.0F) / growTotal;
                sizes[i] = std::clamp(sizes[i] + free * share, items[i].minSize,
                                      items[i].maxSize);
            }
        }
        return sizes;
    }
    if (free < 0.0F) {
        float shrinkWeight = 0.0F;
        for (const auto& item : items) {
            if (item.shrink > 0.0F) shrinkWeight += item.basis * item.shrink;
        }
        if (shrinkWeight > 0.0F) {
            const float deficit = -free;
            for (std::size_t i = 0; i < items.size(); ++i) {
                if (items[i].shrink <= 0.0F) continue;
                const float weight = items[i].basis * items[i].shrink / shrinkWeight;
                sizes[i] = std::clamp(sizes[i] - deficit * weight, items[i].minSize,
                                      items[i].maxSize);
            }
        }
    }
    return sizes;
}

std::vector<Rect> layoutFlex(const Rect& container, Axis axis, float gap,
                             const std::vector<FlexItem>& items) {
    const float available = axis == Axis::Row ? container.w : container.h;
    const auto sizes = flexSizes(available, items, gap);
    std::vector<Rect> rects;
    rects.reserve(items.size());
    float cursor = axis == Axis::Row ? container.x : container.y;
    for (float size : sizes) {
        if (axis == Axis::Row) {
            rects.push_back(Rect{cursor, container.y, size, container.h});
        } else {
            rects.push_back(Rect{container.x, cursor, container.w, size});
        }
        cursor += size + gap;
    }
    return rects;
}

float maxScroll(float contentSize, float viewportSize) {
    return std::max(0.0F, contentSize - viewportSize);
}

float clampScroll(float offset, float contentSize, float viewportSize) {
    return std::clamp(offset, 0.0F, maxScroll(contentSize, viewportSize));
}

float rubberBand(float overshoot, float dimension) {
    const float limit = std::max(dimension, 1.0F);
    return overshoot * limit / (limit + std::fabs(overshoot));
}

float ScrollState::progress() const {
    const float range = maxScroll(contentSize, viewportSize);
    if (range <= 0.0F) {
        return 0.0F;
    }
    return std::clamp(offset / range, 0.0F, 1.0F);
}

std::vector<Rect> grid(const Rect& container, float cellWidth, float cellHeight, float gap,
                       std::size_t count) {
    std::vector<Rect> rects;
    if (count == 0 || cellWidth <= 0.0F) {
        return rects;
    }
    const float usable = container.w;
    std::size_t columns = static_cast<std::size_t>(
        std::max(1.0F, std::floor((usable + gap) / (cellWidth + gap))));
    if (columns > count) {
        columns = count;
    }
    // Distribute the leftover width evenly instead of leaving a ragged edge.
    const float totalGap = gap * static_cast<float>(columns - 1);
    const float cell = (usable - totalGap) / static_cast<float>(columns);
    rects.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t column = i % columns;
        const std::size_t row = i / columns;
        rects.push_back(Rect{container.x + static_cast<float>(column) * (cell + gap),
                             container.y + static_cast<float>(row) * (cellHeight + gap), cell,
                             cellHeight});
    }
    return rects;
}

}  // namespace caramel::ui
