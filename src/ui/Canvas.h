#pragma once

#include <cstdint>
#include <string_view>

#include "ui/Layout.h"
#include "ui/Theme.h"

namespace caramel::ui {

enum class FontStyle : std::uint8_t { Regular, Medium, Bold, Display };
enum class Align : std::uint8_t { Left, Center, Right };
enum class IconId : std::uint8_t {
    None,
    Play,
    World,
    Globe,
    Gear,
    Puzzle,
    Pause,
    Chart,
    ChevronRight,
    Close,
    Check,
    Warning,
    Search,
    Refresh,
    Trash,
    Plus,
};

struct Vec2 {
    float x{0.0F};
    float y{0.0F};
};

struct TextMetrics {
    float width{0.0F};
    float height{0.0F};
};

/// Backend-agnostic drawing surface.
///
/// The whole UI is written against this interface, so the ImGui/OpenGL ES
/// backend is the only platform code and every screen can be exercised against a
/// recording canvas in tests. All coordinates are in logical pixels; the backend
/// applies the display scale once.
class Canvas {
public:
    virtual ~Canvas() = default;

    virtual void fillRect(const Rect& rect, const Color& color, float radius = 0.0F) = 0;
    virtual void strokeRect(const Rect& rect, const Color& color, float radius, float thickness) = 0;
    virtual void fillGradient(const Rect& rect, const Color& top, const Color& bottom,
                              float radius = 0.0F) = 0;
    virtual void fillCircle(float cx, float cy, float radius, const Color& color) = 0;
    virtual void fillShadow(const Rect& rect, float radius, float spread, const Color& color) = 0;
    virtual void fillPolygon(const Vec2* points, std::size_t count, const Color& color) = 0;
    virtual void strokePolyline(const Vec2* points, std::size_t count, const Color& color,
                                float thickness, bool closed = false) = 0;

    virtual void text(const Rect& box, std::string_view text, const Color& color, float size,
                      FontStyle style = FontStyle::Regular, Align align = Align::Left) = 0;
    virtual TextMetrics measure(std::string_view text, float size,
                                FontStyle style = FontStyle::Regular) = 0;

    virtual void icon(const Rect& box, IconId id, const Color& color, float thickness = 2.0F) = 0;

    /// Uploads a JPEG/PNG from memory; returns 0 when the backend cannot decode it.
    virtual std::uintptr_t loadImage(const void* data, std::size_t size) = 0;
    virtual void releaseImage(std::uintptr_t handle) = 0;
    virtual void image(const Rect& box, std::uintptr_t handle, float radius = 0.0F) = 0;

    virtual void pushClip(const Rect& rect) = 0;
    virtual void popClip() = 0;
    virtual void pushScale(float scale, float originX, float originY) = 0;
    virtual void popScale() = 0;

    /// Logical size of the drawable surface.
    [[nodiscard]] virtual Rect bounds() const = 0;

    /// Seconds since the UI started. Animation is driven from this so a paused
    /// or throttled frame simply continues where it left off.
    [[nodiscard]] virtual double now() const = 0;
};

/// Draws a rounded-rect panel with the glass treatment when it is affordable.
void drawPanel(Canvas& canvas, const Rect& rect, const Theme& theme, bool elevated,
               bool withBlur);

}  // namespace caramel::ui
