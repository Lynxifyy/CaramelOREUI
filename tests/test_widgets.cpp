#include <string>
#include <vector>

#include "harness.h"
#include "ui/Canvas.h"
#include "ui/Icons.h"
#include "ui/Widgets.h"

using namespace caramel::ui;

namespace {

/// Minimal canvas: records what was drawn so widget behaviour can be asserted
/// without a GPU, and counts calls so "did it draw at all" is checkable.
class RecordingCanvas final : public Canvas {
public:
    [[nodiscard]] Rect bounds() const override { return Rect{0.0F, 0.0F, 800.0F, 600.0F}; }
    void fillRect(const Rect& rect, const Color&, float) override {
        rects.push_back(rect);
    }
    void strokeRect(const Rect&, const Color&, float, float) override { ++strokes; }
    void fillGradient(const Rect&, const Color&, const Color&, float) override { ++gradients; }
    void fillCircle(float, float, float, const Color&) override { ++circles; }
    void fillShadow(const Rect&, float, float, const Color&) override { ++shadows; }
    void fillPolygon(const Vec2*, std::size_t, const Color&) override { ++polygons; }
    void strokePolyline(const Vec2*, std::size_t, const Color&, float, bool) override { ++polylines; }
    void text(const Rect&, std::string_view value, const Color&, float, FontStyle,
              Align) override {
        texts.emplace_back(value);
    }
    [[nodiscard]] TextMetrics measure(std::string_view value, float size,
                                      FontStyle) override {
        return TextMetrics{static_cast<float>(value.size()) * size * 0.55F, size * 1.2F};
    }
    void icon(const Rect& box, IconId id, const Color& color, float thickness) override {
        drawIcon(*this, id, box, color, thickness);
    }
    std::uintptr_t loadImage(const void*, std::size_t) override { return 1; }
    void releaseImage(std::uintptr_t) override {}
    void image(const Rect&, std::uintptr_t, float) override { ++images; }
    void pushClip(const Rect&) override {}
    void popClip() override {}
    void pushScale(float, float, float) override {}
    void popScale() override {}
    [[nodiscard]] double now() const override { return 0.0; }

    std::vector<Rect> rects;
    std::vector<std::string> texts;
    int strokes{0};
    int gradients{0};
    int circles{0};
    int shadows{0};
    int polygons{0};
    int polylines{0};
    int images{0};
};

struct Fixture {
    UiContext ui;
    RecordingCanvas canvas;
    Rect rect{10.0F, 10.0F, 200.0F, 48.0F};

    void press(float x, float y) {
        ui.pointer.x = x;
        ui.pointer.y = y;
        ui.pointer.pressed = true;
        ui.pointer.down = true;
    }
    void release(float x, float y) {
        ui.pointer.x = x;
        ui.pointer.y = y;
        ui.pointer.released = true;
        ui.pointer.down = false;
    }
};

}  // namespace

TEST(ButtonReportsClickOnReleaseInside) {
    Fixture fixture;
    fixture.ui.beginFrame(1.0F / 60.0F);
    CHECK(!button(fixture.ui, fixture.canvas, "b", fixture.rect, "Play"));
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.press(50.0F, 30.0F);
    CHECK(!button(fixture.ui, fixture.canvas, "b", fixture.rect, "Play"));
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.release(50.0F, 30.0F);
    CHECK(button(fixture.ui, fixture.canvas, "b", fixture.rect, "Play"));
    fixture.ui.endFrame();
}

TEST(ButtonIgnoresReleaseOutside) {
    Fixture fixture;
    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.press(50.0F, 30.0F);
    button(fixture.ui, fixture.canvas, "b", fixture.rect, "Play");
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.release(500.0F, 400.0F);
    CHECK(!button(fixture.ui, fixture.canvas, "b", fixture.rect, "Play"));
    fixture.ui.endFrame();
}

TEST(ButtonDrawsLabel) {
    Fixture fixture;
    fixture.ui.beginFrame(1.0F / 60.0F);
    button(fixture.ui, fixture.canvas, "b", fixture.rect, "Open worlds");
    fixture.ui.endFrame();
    bool found = false;
    for (const auto& text : fixture.canvas.texts) {
        found = found || text == "Open worlds";
    }
    CHECK(found);
    CHECK(!fixture.canvas.rects.empty() || fixture.canvas.gradients > 0);
}

TEST(TextFieldTypesAndBackspaces) {
    Fixture fixture;
    std::string text;
    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.press(50.0F, 30.0F);
    textField(fixture.ui, fixture.canvas, "f", fixture.rect, text, "Search");
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.release(50.0F, 30.0F);
    textField(fixture.ui, fixture.canvas, "f", fixture.rect, text, "Search");
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.ui.typed = "abc";
    textField(fixture.ui, fixture.canvas, "f", fixture.rect, text, "Search");
    fixture.ui.endFrame();
    CHECK_EQ(text, std::string("abc"));

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.ui.backspace = true;
    textField(fixture.ui, fixture.canvas, "f", fixture.rect, text, "Search");
    fixture.ui.endFrame();
    CHECK_EQ(text, std::string("ab"));
}

TEST(TextFieldShowsPlaceholderWhenEmpty) {
    Fixture fixture;
    std::string text;
    fixture.ui.beginFrame(1.0F / 60.0F);
    textField(fixture.ui, fixture.canvas, "f", fixture.rect, text, "Search worlds");
    fixture.ui.endFrame();
    bool found = false;
    for (const auto& value : fixture.canvas.texts) {
        found = found || value == "Search worlds";
    }
    CHECK(found);
}

TEST(ToggleRowFlipsValueOnClick) {
    Fixture fixture;
    bool value = false;
    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.press(50.0F, 30.0F);
    toggleRow(fixture.ui, fixture.canvas, "t", fixture.rect, "Glass", "Translucent panels", value);
    fixture.ui.endFrame();

    fixture.ui.beginFrame(1.0F / 60.0F);
    fixture.release(50.0F, 30.0F);
    CHECK(toggleRow(fixture.ui, fixture.canvas, "t", fixture.rect, "Glass",
                    "Translucent panels", value));
    fixture.ui.endFrame();
    CHECK(value);
}

TEST(ScrollAreaClampsToContent) {
    Fixture fixture;
    anim::Inertia inertia;
    anim::Spring1D offset;
    const Rect viewport{0.0F, 0.0F, 400.0F, 200.0F};
    float result = 0.0F;
    for (int frame = 0; frame < 120; ++frame) {
        fixture.ui.beginFrame(1.0F / 60.0F);
        fixture.ui.pointer.scroll = 40.0F;
        result = scrollArea(fixture.ui, "list", viewport, 120.0F, inertia, offset);
        fixture.ui.endFrame();
    }
    // Content is shorter than the viewport, so it never scrolls away.
    CHECK_CLOSE(result, 0.0F, 0.5);
}

TEST(TabsReportSelection) {
    Fixture fixture;
    fixture.ui.beginFrame(1.0F / 60.0F);
    const int picked = tabs(fixture.ui, fixture.canvas, "tabs", Rect{0.0F, 0.0F, 600.0F, 40.0F},
                            {"Look", "Performance", "OreUI", "Advanced"}, 0);
    fixture.ui.endFrame();
    CHECK_EQ(picked, -1);
}

TEST(IconsDrawGeometry) {
    RecordingCanvas canvas;
    drawIcon(canvas, IconId::Gear, Rect{0.0F, 0.0F, 32.0F, 32.0F}, Color{1.0F, 1.0F, 1.0F, 1.0F},
             2.0F);
    CHECK(canvas.circles > 0);
    CHECK(canvas.polylines > 0);
}
