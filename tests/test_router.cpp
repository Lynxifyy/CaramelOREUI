#include <memory>

#include "harness.h"
#include "ui/Screen.h"

using namespace caramel::ui;
using caramel::oreui::ScreenId;

namespace {

class DummyScreen final : public Screen {
public:
    explicit DummyScreen(ScreenId id, std::string_view title) : id_(id), title_(title) {}
    [[nodiscard]] ScreenId id() const override { return id_; }
    [[nodiscard]] std::string_view title() const override { return title_; }
    void draw(UiContext&, Canvas&, const Rect&) override {}
    void enter() override { ++entered; }
    bool onBack() override {
        ++backs;
        return false;
    }

    int entered{0};
    int backs{0};

private:
    ScreenId id_;
    std::string_view title_;
};

std::unique_ptr<DummyScreen> make(ScreenId id, std::string_view title) {
    return std::make_unique<DummyScreen>(id, title);
}

}  // namespace

TEST(RouterStartsEmpty) {
    Router router;
    CHECK(router.empty());
    CHECK_EQ(router.depth(), std::size_t{0});
    CHECK(router.current() == nullptr);
}

TEST(RouterPushEntersScreen) {
    Router router;
    auto screen = make(ScreenId::Home, "Home");
    DummyScreen* raw = screen.get();
    router.push(std::move(screen));
    CHECK_EQ(router.depth(), std::size_t{1});
    CHECK_EQ(raw->entered, 1);
    CHECK(router.current() == raw);
    CHECK(!router.transitioning());  // first push has nothing to animate from
}

TEST(RouterPushMarksTransition) {
    Router router;
    router.push(make(ScreenId::Home, "Home"));
    router.push(make(ScreenId::Settings, "Settings"));
    CHECK_EQ(router.depth(), std::size_t{2});
    CHECK(router.transitioning());
    CHECK(router.current()->id() == ScreenId::Settings);
}

TEST(RouterPopKeepsRoot) {
    Router router;
    router.push(make(ScreenId::Home, "Home"));
    router.push(make(ScreenId::Settings, "Settings"));
    router.pop();
    CHECK_EQ(router.depth(), std::size_t{1});
    CHECK(router.current()->id() == ScreenId::Home);
    // The root cannot be popped: Back at the root belongs to the platform.
    router.pop();
    CHECK_EQ(router.depth(), std::size_t{1});
}

TEST(RouterReplaceSwapsTop) {
    Router router;
    router.push(make(ScreenId::Home, "Home"));
    router.push(make(ScreenId::Settings, "Settings"));
    auto replacement = make(ScreenId::Mods, "Mods");
    DummyScreen* raw = replacement.get();
    router.replace(std::move(replacement));
    CHECK_EQ(router.depth(), std::size_t{2});
    CHECK_EQ(raw->entered, 1);
    CHECK(router.current() == raw);
}

TEST(RouterResetDropsStack) {
    Router router;
    router.push(make(ScreenId::Home, "Home"));
    router.push(make(ScreenId::Settings, "Settings"));
    router.push(make(ScreenId::Mods, "Mods"));
    router.reset(make(ScreenId::Pause, "Pause"));
    CHECK_EQ(router.depth(), std::size_t{1});
    CHECK(router.current()->id() == ScreenId::Pause);
}

TEST(RouterIgnoresNullScreens) {
    Router router;
    router.push(nullptr);
    router.replace(nullptr);
    CHECK(router.empty());
}

TEST(RouterTransitionSettles) {
    Router router;
    UiContext ui;
    router.push(make(ScreenId::Home, "Home"));
    router.push(make(ScreenId::Settings, "Settings"));
    for (int frame = 0; frame < 60; ++frame) {
        ui.beginFrame(1.0F / 60.0F);
        router.update(ui, 1.0F / 60.0F);
        ui.endFrame();
    }
    CHECK(!router.transitioning());
}

TEST(RouterPopReportsToTopScreen) {
    Router router;
    router.push(make(ScreenId::Home, "Home"));
    auto settings = make(ScreenId::Settings, "Settings");
    DummyScreen* raw = settings.get();
    router.push(std::move(settings));
    CHECK(!router.current()->onBack());
    CHECK_EQ(raw->backs, 1);
}
