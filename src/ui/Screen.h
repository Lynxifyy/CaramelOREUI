#pragma once

#include <memory>
#include <string_view>
#include <vector>

#include "oreui/ScreenGate.h"
#include "ui/Anim.h"
#include "ui/Canvas.h"
#include "ui/Widgets.h"

namespace caramel::ui {

/// One full-window CaramelUI surface. Screens own no platform state; everything
/// they need arrives through UiContext and the App services.
class Screen {
public:
    virtual ~Screen() = default;
    [[nodiscard]] virtual oreui::ScreenId id() const = 0;
    [[nodiscard]] virtual std::string_view title() const = 0;
    virtual void enter() {}
    virtual void update(UiContext& ui, float dt) {
        (void)ui;
        (void)dt;
    }
    virtual void draw(UiContext& ui, Canvas& canvas, const Rect& body) = 0;
    /// Return true when the screen handled Back itself.
    virtual bool onBack() { return false; }
};

/// Stack of screens with an animated push/pop transition.
class Router {
public:
    void push(std::unique_ptr<Screen> screen);
    void pop();
    void replace(std::unique_ptr<Screen> screen);
    void reset(std::unique_ptr<Screen> screen);

    [[nodiscard]] Screen* current() const;
    [[nodiscard]] bool empty() const noexcept { return stack_.empty(); }
    [[nodiscard]] std::size_t depth() const noexcept { return stack_.size(); }

    void update(UiContext& ui, float dt);
    /// Draws the outgoing screen underneath the incoming one during a
    /// transition. `clip` keeps the slide inside the body area.
    void draw(UiContext& ui, Canvas& canvas, const Rect& body);

    [[nodiscard]] bool transitioning() const noexcept { return transition_ < 1.0F; }

private:
    void beginTransition();

    std::vector<std::unique_ptr<Screen>> stack_;
    float transition_{1.0F};
    bool pushing_{true};
};

}  // namespace caramel::ui
