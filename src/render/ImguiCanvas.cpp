#include "render/ImguiCanvas.h"

#include <algorithm>
#include <cmath>

#include "imgui.h"

#include "platform/Graphics.h"
#include "ui/Icons.h"

namespace caramel::render {
namespace {

ImU32 toIm(const ui::Color& color) {
    return ImGui::ColorConvertFloat4ToU32(ImVec4{color.r, color.g, color.b, color.a});
}

ImDrawList* list() { return ImGui::GetBackgroundDrawList(); }

}  // namespace

void ImguiCanvas::begin(float width, float height, float scale, ImFont* body, ImFont* display) {
    width_ = width;
    height_ = height;
    scale_ = scale;
    body_ = body;
    display_ = display;
    commands_ = 0;
    clipDepth_ = 0;
    scaleDepth_ = 0;
    now_ = ImGui::GetTime();
}

void ImguiCanvas::end() { textures_.clear(); }

ImFont* ImguiCanvas::fontFor(ui::FontStyle style) const {
    return style == ui::FontStyle::Display && display_ != nullptr ? display_ : body_;
}

void ImguiCanvas::applyTransform(float& x, float& y) const {
    (void)x;
    (void)y;
    // ImDrawList has no transform stack; callers that scale are drawing a screen
    // slide, which is expressed with clipping and offsets instead.
}

void ImguiCanvas::fillRect(const ui::Rect& rect, const ui::Color& color, float radius) {
    list()->AddRectFilled(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()}, toIm(color),
                          radius);
    ++commands_;
}

void ImguiCanvas::strokeRect(const ui::Rect& rect, const ui::Color& color, float radius,
                             float thickness) {
    list()->AddRect(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()}, toIm(color),
                    radius, ImDrawFlags_None, thickness);
    ++commands_;
}

void ImguiCanvas::fillGradient(const ui::Rect& rect, const ui::Color& top, const ui::Color& bottom,
                               float radius) {
    if (radius <= 0.5F) {
        list()->AddRectFilledMultiColor(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()},
                                        toIm(top), toIm(top), toIm(bottom), toIm(bottom));
        ++commands_;
        return;
    }
    // Rounded corners plus a vertical ramp: fill the rounded shape with the
    // average colour, then lay the lighter half on top with its own alpha.
    const ui::Color mid = ui::mix(bottom, top, 0.5F);
    list()->AddRectFilled(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()}, toIm(mid),
                          radius);
    ui::Color upper = top;
    upper.a *= 0.6F;
    list()->AddRectFilledMultiColor(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()},
                                    toIm(upper), toIm(upper), toIm(mid), toIm(mid));
    commands_ += 2;
}

void ImguiCanvas::fillCircle(float cx, float cy, float radius, const ui::Color& color) {
    list()->AddCircleFilled(ImVec2{cx, cy}, radius, toIm(color), 32);
    ++commands_;
}

void ImguiCanvas::fillShadow(const ui::Rect& rect, float radius, float spread,
                             const ui::Color& color) {
    // A real blur is a full-screen pass; three nested rounded rects at falling
    // alpha read as a soft shadow for a fraction of the cost.
    for (int step = 3; step >= 1; --step) {
        const float grow = spread * (static_cast<float>(step) / 3.0F);
        ui::Color layer = color;
        layer.a *= 0.45F / static_cast<float>(step);
        list()->AddRectFilled(ImVec2{rect.x - grow, rect.y - grow * 0.6F},
                              ImVec2{rect.right() + grow, rect.bottom() + grow * 0.6F},
                              toIm(layer), radius + grow);
        ++commands_;
    }
}

void ImguiCanvas::fillPolygon(const ui::Vec2* points, std::size_t count, const ui::Color& color) {
    if (count < 3) {
        return;
    }
    list()->AddConvexPolyFilled(reinterpret_cast<const ImVec2*>(points),
                                static_cast<int>(count), toIm(color));
    ++commands_;
}

void ImguiCanvas::strokePolyline(const ui::Vec2* points, std::size_t count, const ui::Color& color,
                                 float thickness, bool closed) {
    if (count < 2) {
        return;
    }
    list()->AddPolyline(reinterpret_cast<const ImVec2*>(points), static_cast<int>(count),
                        toIm(color), closed ? ImDrawFlags_Closed : ImDrawFlags_None, thickness);
    ++commands_;
}

void ImguiCanvas::text(const ui::Rect& box, std::string_view text, const ui::Color& color,
                       float size, ui::FontStyle style, ui::Align align) {
    ImFont* font = fontFor(style);
    if (font == nullptr || text.empty()) {
        return;
    }
    const ImVec2 measured = font->CalcTextSizeA(size, FLT_MAX, 0.0F, text.data(),
                                                text.data() + text.size());
    float x = box.x;
    if (align == ui::Align::Center) {
        x = box.x + (box.w - measured.x) * 0.5F;
    } else if (align == ui::Align::Right) {
        x = box.right() - measured.x;
    }
    const float y = box.y + (box.h - measured.y) * 0.5F;
    list()->AddText(font, size, ImVec2{x, y}, toIm(color), text.data(), text.data() + text.size());
    ++commands_;
}

ui::TextMetrics ImguiCanvas::measure(std::string_view text, float size, ui::FontStyle style) {
    ImFont* font = fontFor(style);
    if (font == nullptr) {
        return ui::TextMetrics{static_cast<float>(text.size()) * size * 0.55F, size * 1.3F};
    }
    const ImVec2 measured =
        font->CalcTextSizeA(size, FLT_MAX, 0.0F, text.data(), text.data() + text.size());
    return ui::TextMetrics{measured.x, measured.y};
}

void ImguiCanvas::icon(const ui::Rect& box, ui::IconId id, const ui::Color& color,
                       float thickness) {
    ui::drawIcon(*this, id, box, color, thickness);
}

std::uintptr_t ImguiCanvas::loadImage(const void* data, std::size_t size) {
    const std::uintptr_t texture = platform::createTextureFromImage(data, size);
    if (texture == 0) {
        return 0;
    }
    const std::uintptr_t id = nextImage_++;
    textures_.emplace(id, texture);
    return id;
}

void ImguiCanvas::releaseImage(std::uintptr_t handle) {
    const auto it = textures_.find(handle);
    if (it == textures_.end()) {
        return;
    }
    platform::destroyTexture(it->second);
    textures_.erase(it);
}

void ImguiCanvas::image(const ui::Rect& box, std::uintptr_t handle, float radius) {
    const auto it = textures_.find(handle);
    if (it == textures_.end()) {
        fillRect(box, ui::Color{0.16F, 0.18F, 0.24F, 1.0F}, radius);
        return;
    }
    // Rounded thumbnails are drawn with the image as a texture and a rounded
    // clip: ImDrawList has no rounded-image primitive.
    list()->AddImageRounded(static_cast<ImTextureID>(it->second), ImVec2{box.x, box.y},
                            ImVec2{box.right(), box.bottom()}, ImVec2{0.0F, 0.0F},
                            ImVec2{1.0F, 1.0F}, IM_COL32_WHITE, radius);
    ++commands_;
}

void ImguiCanvas::pushClip(const ui::Rect& rect) {
    list()->PushClipRect(ImVec2{rect.x, rect.y}, ImVec2{rect.right(), rect.bottom()}, true);
    ++clipDepth_;
}

void ImguiCanvas::popClip() {
    if (clipDepth_ > 0) {
        list()->PopClipRect();
        --clipDepth_;
    }
}

void ImguiCanvas::pushScale(float scale, float originX, float originY) {
    (void)scale;
    (void)originX;
    (void)originY;
    ++scaleDepth_;
}

void ImguiCanvas::popScale() {
    if (scaleDepth_ > 0) {
        --scaleDepth_;
    }
}

}  // namespace caramel::render
