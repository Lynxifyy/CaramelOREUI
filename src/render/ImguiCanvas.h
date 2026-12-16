#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

#include "ui/Canvas.h"

struct ImFont;

namespace caramel::render {

/// Canvas backend drawn through ImGui's ImDrawList.
///
/// ImGui is used only as a batched 2D renderer (no ImGui widgets), so the whole
/// UI is one vertex buffer and a handful of draw calls per frame. That is what
/// makes an overlay this dense affordable on a phone GPU: no per-widget state,
/// no layout engine, no texture switches beyond the font atlas and thumbnails.
class ImguiCanvas final : public ui::Canvas {
public:
    ImguiCanvas() = default;

    void begin(float width, float height, float scale, ImFont* body, ImFont* display);
    void end();

    [[nodiscard]] ui::Rect bounds() const override { return ui::Rect{0.0F, 0.0F, width_, height_}; }

    void fillRect(const ui::Rect& rect, const ui::Color& color, float radius) override;
    void strokeRect(const ui::Rect& rect, const ui::Color& color, float radius,
                    float thickness) override;
    void fillGradient(const ui::Rect& rect, const ui::Color& top, const ui::Color& bottom,
                      float radius) override;
    void fillCircle(float cx, float cy, float radius, const ui::Color& color) override;
    void fillShadow(const ui::Rect& rect, float radius, float spread,
                    const ui::Color& color) override;
    void fillPolygon(const ui::Vec2* points, std::size_t count, const ui::Color& color) override;
    void strokePolyline(const ui::Vec2* points, std::size_t count, const ui::Color& color,
                        float thickness, bool closed) override;

    void text(const ui::Rect& box, std::string_view text, const ui::Color& color, float size,
              ui::FontStyle style, ui::Align align) override;
    ui::TextMetrics measure(std::string_view text, float size, ui::FontStyle style) override;
    void icon(const ui::Rect& box, ui::IconId id, const ui::Color& color,
              float thickness) override;

    std::uintptr_t loadImage(const void* data, std::size_t size) override;
    void releaseImage(std::uintptr_t handle) override;
    void image(const ui::Rect& box, std::uintptr_t handle, float radius) override;

    void pushClip(const ui::Rect& rect) override;
    void popClip() override;
    void pushScale(float scale, float originX, float originY) override;
    void popScale() override;

    [[nodiscard]] double now() const override { return now_; }

    /// Number of draw commands issued this frame, for the diagnostics screen.
    [[nodiscard]] int drawCommands() const { return commands_; }

private:
    ImFont* fontFor(ui::FontStyle style) const;
    void applyTransform(float& x, float& y) const;

    float width_{0.0F};
    float height_{0.0F};
    float scale_{1.0F};
    ImFont* body_{nullptr};
    ImFont* display_{nullptr};
    std::unordered_map<std::uintptr_t, std::uintptr_t> textures_;  // id -> GL texture
    std::uintptr_t nextImage_{1};
    int commands_{0};
    int clipDepth_{0};
    int scaleDepth_{0};
    double now_{0.0};
};

}  // namespace caramel::render
