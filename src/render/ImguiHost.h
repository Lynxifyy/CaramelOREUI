#pragma once

#include <functional>
#include <string>

#include "render/ImguiCanvas.h"

struct ImFont;

namespace caramel::render {

struct HostConfig {
    float displayScale{1.0F};
    std::string bodyFont;     ///< regular TTF path, empty = ImGui default
    std::string displayFont;  ///< heavier TTF path for titles, empty = body font
};

/// Owns the ImGui context, font atlas and GL ES backend for one render thread.
///
/// There is no window and no swap chain: the game's context is already current
/// inside the render callback, so a frame here is "build the draw list, submit
/// it" and nothing else. All ImGui global state is private to this module.
class ImguiHost {
public:
    bool init(const HostConfig& config);
    void shutdown();
    [[nodiscard]] bool ready() const noexcept { return ready_; }

    /// Draws one frame of UI. @p width and @p height are in physical pixels.
    void frame(float width, float height, float dt,
               const std::function<void(ui::Canvas&)>& draw);

    [[nodiscard]] ImguiCanvas& canvas() noexcept { return canvas_; }

private:
    ImguiCanvas canvas_{};
    ImFont* body_{nullptr};
    ImFont* display_{nullptr};
    bool ready_{false};
    bool backendReady_{false};
    double lastTime_{0.0};
};

}  // namespace caramel::render
