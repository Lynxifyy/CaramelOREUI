#include "ui/Icons.h"

#include <array>
#include <cmath>

namespace caramel::ui {
namespace {

Vec2 at(const Rect& box, float u, float v) {
    return Vec2{box.x + box.w * u, box.y + box.h * v};
}

/// A circle as a 20-gon, for icons that need a ring rather than a filled disc.
std::array<Vec2, 20> ring(float cx, float cy, float radius) {
    std::array<Vec2, 20> points{};
    for (std::size_t i = 0; i < points.size(); ++i) {
        const float angle = static_cast<float>(i) / static_cast<float>(points.size()) * 6.2831853F;
        points[i] = Vec2{cx + std::cos(angle) * radius, cy + std::sin(angle) * radius};
    }
    return points;
}

void chevron(Canvas& canvas, const Rect& box, const Color& color, float thickness, float dir) {
    const std::array<Vec2, 3> points{at(box, 0.62F - dir * 0.12F, 0.18F),
                                     at(box, 0.40F + dir * 0.12F, 0.5F),
                                     at(box, 0.62F - dir * 0.12F, 0.82F)};
    canvas.strokePolyline(points.data(), points.size(), color, thickness);
}

void cross(Canvas& canvas, const Rect& box, const Color& color, float thickness) {
    const std::array<Vec2, 2> a{at(box, 0.25F, 0.25F), at(box, 0.75F, 0.75F)};
    const std::array<Vec2, 2> b{at(box, 0.75F, 0.25F), at(box, 0.25F, 0.75F)};
    canvas.strokePolyline(a.data(), a.size(), color, thickness);
    canvas.strokePolyline(b.data(), b.size(), color, thickness);
}

}  // namespace

void drawIcon(Canvas& canvas, IconId id, const Rect& box, const Color& color, float thickness) {
    const float unit = std::min(box.w, box.h);
    switch (id) {
        case IconId::None:
            return;
        case IconId::Play: {
            const std::array<Vec2, 3> triangle{at(box, 0.32F, 0.22F), at(box, 0.80F, 0.5F),
                                               at(box, 0.32F, 0.78F)};
            canvas.fillPolygon(triangle.data(), triangle.size(), color);
            return;
        }
        case IconId::World: {
            canvas.strokeRect(Rect{box.x + unit * 0.14F, box.y + unit * 0.18F, unit * 0.72F,
                                   unit * 0.64F},
                              color, unit * 0.14F, thickness);
            const std::array<Vec2, 2> equator{at(box, 0.14F, 0.5F), at(box, 0.86F, 0.5F)};
            canvas.strokePolyline(equator.data(), equator.size(), color, thickness * 0.8F);
            const std::array<Vec2, 2> meridian{at(box, 0.5F, 0.18F), at(box, 0.5F, 0.82F)};
            canvas.strokePolyline(meridian.data(), meridian.size(), color, thickness * 0.8F);
            return;
        }
        case IconId::Globe: {
            const auto rim = ring(box.x + box.w * 0.5F, box.y + box.h * 0.5F, unit * 0.36F);
            canvas.strokePolyline(rim.data(), rim.size(), color, thickness, true);
            const std::array<Vec2, 2> horizon{at(box, 0.14F, 0.5F), at(box, 0.86F, 0.5F)};
            canvas.strokePolyline(horizon.data(), horizon.size(), color, thickness * 0.8F);
            const std::array<Vec2, 2> meridian{at(box, 0.5F, 0.14F), at(box, 0.5F, 0.86F)};
            canvas.strokePolyline(meridian.data(), meridian.size(), color, thickness * 0.8F);
            return;
        }
        case IconId::Gear: {
            const float cx = box.x + box.w * 0.5F;
            const float cy = box.y + box.h * 0.5F;
            const auto outer = ring(cx, cy, unit * 0.34F);
            canvas.strokePolyline(outer.data(), outer.size(), color, thickness, true);
            for (int tooth = 0; tooth < 8; ++tooth) {
                const float angle = static_cast<float>(tooth) * 0.7853982F;
                const float tx = cx + std::cos(angle) * unit * 0.42F;
                const float ty = cy + std::sin(angle) * unit * 0.42F;
                canvas.fillCircle(tx, ty, unit * 0.075F, color);
            }
            const auto hub = ring(cx, cy, unit * 0.12F);
            canvas.fillPolygon(hub.data(), hub.size(), color);
            return;
        }
        case IconId::Puzzle: {
            canvas.strokeRect(Rect{box.x + unit * 0.16F, box.y + unit * 0.16F, unit * 0.3F,
                                   unit * 0.3F},
                              color, unit * 0.08F, thickness);
            canvas.strokeRect(Rect{box.x + unit * 0.54F, box.y + unit * 0.16F, unit * 0.3F,
                                   unit * 0.3F},
                              color, unit * 0.08F, thickness);
            canvas.strokeRect(Rect{box.x + unit * 0.16F, box.y + unit * 0.54F, unit * 0.3F,
                                   unit * 0.3F},
                              color, unit * 0.08F, thickness);
            canvas.strokeRect(Rect{box.x + unit * 0.54F, box.y + unit * 0.54F, unit * 0.3F,
                                   unit * 0.3F},
                              color, unit * 0.08F, thickness);
            return;
        }
        case IconId::Pause: {
            canvas.fillRect(Rect{box.x + box.w * 0.3F, box.y + box.h * 0.22F, unit * 0.13F,
                                 unit * 0.56F},
                            color, unit * 0.05F);
            canvas.fillRect(Rect{box.x + box.w * 0.57F, box.y + box.h * 0.22F, unit * 0.13F,
                                 unit * 0.56F},
                            color, unit * 0.05F);
            return;
        }
        case IconId::Chart: {
            const std::array<Vec2, 2> axis{at(box, 0.18F, 0.2F), at(box, 0.18F, 0.82F)};
            canvas.strokePolyline(axis.data(), axis.size(), color, thickness);
            const std::array<Vec2, 2> base{at(box, 0.18F, 0.82F), at(box, 0.86F, 0.82F)};
            canvas.strokePolyline(base.data(), base.size(), color, thickness);
            const std::array<Vec2, 4> bars{at(box, 0.34F, 0.6F), at(box, 0.48F, 0.42F),
                                           at(box, 0.62F, 0.5F), at(box, 0.76F, 0.3F)};
            canvas.strokePolyline(bars.data(), bars.size(), color, thickness);
            return;
        }
        case IconId::ChevronRight:
            chevron(canvas, box, color, thickness, 1.0F);
            return;
        case IconId::Close:
            cross(canvas, box, color, thickness);
            return;
        case IconId::Check: {
            const std::array<Vec2, 3> tick{at(box, 0.22F, 0.52F), at(box, 0.42F, 0.72F),
                                           at(box, 0.78F, 0.3F)};
            canvas.strokePolyline(tick.data(), tick.size(), color, thickness);
            return;
        }
        case IconId::Warning: {
            const std::array<Vec2, 3> triangle{at(box, 0.5F, 0.16F), at(box, 0.88F, 0.82F),
                                               at(box, 0.12F, 0.82F)};
            canvas.strokePolyline(triangle.data(), triangle.size(), color, thickness, true);
            const std::array<Vec2, 2> stem{at(box, 0.5F, 0.42F), at(box, 0.5F, 0.62F)};
            canvas.strokePolyline(stem.data(), stem.size(), color, thickness);
            canvas.fillCircle(box.x + box.w * 0.5F, box.y + box.h * 0.71F, thickness * 0.7F,
                              color);
            return;
        }
        case IconId::Search: {
            const auto lens = ring(box.x + box.w * 0.44F, box.y + box.h * 0.44F, unit * 0.24F);
            canvas.strokePolyline(lens.data(), lens.size(), color, thickness, true);
            const std::array<Vec2, 2> handle{at(box, 0.63F, 0.63F), at(box, 0.84F, 0.84F)};
            canvas.strokePolyline(handle.data(), handle.size(), color, thickness);
            return;
        }
        case IconId::Refresh: {
            const std::array<Vec2, 3> arc{at(box, 0.74F, 0.34F), at(box, 0.5F, 0.2F),
                                          at(box, 0.26F, 0.34F)};
            canvas.strokePolyline(arc.data(), arc.size(), color, thickness);
            const std::array<Vec2, 3> arc2{at(box, 0.26F, 0.66F), at(box, 0.5F, 0.8F),
                                           at(box, 0.74F, 0.66F)};
            canvas.strokePolyline(arc2.data(), arc2.size(), color, thickness);
            const std::array<Vec2, 3> arrow{at(box, 0.62F, 0.24F), at(box, 0.78F, 0.34F),
                                            at(box, 0.62F, 0.44F)};
            canvas.strokePolyline(arrow.data(), arrow.size(), color, thickness);
            return;
        }
        case IconId::Trash: {
            const std::array<Vec2, 2> lid{at(box, 0.18F, 0.28F), at(box, 0.82F, 0.28F)};
            canvas.strokePolyline(lid.data(), lid.size(), color, thickness);
            const std::array<Vec2, 2> handle{at(box, 0.4F, 0.28F), at(box, 0.4F, 0.18F)};
            canvas.strokePolyline(handle.data(), handle.size(), color, thickness);
            canvas.strokeRect(Rect{box.x + unit * 0.26F, box.y + unit * 0.32F, unit * 0.48F,
                                   unit * 0.5F},
                              color, unit * 0.08F, thickness);
            return;
        }
        case IconId::Plus: {
            const std::array<Vec2, 2> vertical{at(box, 0.5F, 0.2F), at(box, 0.5F, 0.8F)};
            const std::array<Vec2, 2> horizontal{at(box, 0.2F, 0.5F), at(box, 0.8F, 0.5F)};
            canvas.strokePolyline(vertical.data(), vertical.size(), color, thickness);
            canvas.strokePolyline(horizontal.data(), horizontal.size(), color, thickness);
            return;
        }
    }
}

}  // namespace caramel::ui
