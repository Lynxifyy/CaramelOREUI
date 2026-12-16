#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "ui/Anim.h"
#include "ui/Canvas.h"
#include "ui/FrameGovernor.h"
#include "ui/Layout.h"
#include "ui/Theme.h"

namespace caramel::ui {

enum class Action : std::uint8_t {
    None,
    Up,
    Down,
    Left,
    Right,
    Confirm,
    Back,
    Menu,
    Tab,
};

struct PointerState {
    float x{0.0F};
    float y{0.0F};
    bool down{false};
    bool pressed{false};   ///< down edge this frame
    bool released{false};  ///< up edge this frame
    float scroll{0.0F};
    float dragX{0.0F};
    float dragY{0.0F};
};

/// Shared UI state: theme, input, focus navigation and per-widget animation.
///
/// Keyboard/gamepad navigation is geometric, so it works for any layout without
/// per-screen wiring: arrow keys move focus to the nearest focusable in that
/// direction, Confirm activates it, Back pops the screen.
class UiContext {
public:
    Theme theme{makeTheme("blue", true)};
    anim::Motion motion;
    FrameGovernor governor;
    PointerState pointer;
    float dt{1.0F / 60.0F};
    std::vector<Action> actions;
    /// UTF-8 characters typed this frame, and whether Backspace was pressed.
    std::string typed;
    bool backspace{false};

    void beginFrame(float deltaSeconds);
    void endFrame();

    [[nodiscard]] bool hovered(const Rect& rect) const;
    /// True on the frame the pointer is released inside @p rect after being
    /// pressed inside it (a normal click, not a drag-through).
    bool clicked(const Rect& rect);

    void registerFocusable(std::string_view id, const Rect& rect);
    void focus(std::string_view id);
    [[nodiscard]] bool focused(std::string_view id) const;
    [[nodiscard]] bool confirmPressed() const;
    [[nodiscard]] bool backPressed() const;
    [[nodiscard]] bool actionPressed(Action action) const;

    struct WidgetState {
        anim::Spring1D hover{0.0F};
        anim::Spring1D press{0.0F};
        anim::Spring1D selection{0.0F};
        bool wasPressed{false};
    };
    WidgetState& widget(std::string_view id);

private:
    struct Focusable {
        std::string id;
        Rect rect;
    };
    void navigate(Action action);

    std::vector<Focusable> focusables_;
    std::string focusedId_;
    std::string clickCandidate_;
    std::unordered_map<std::string, WidgetState> widgets_;
};

enum class ButtonStyle : std::uint8_t { Primary, Secondary, Ghost, Danger };

bool button(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
            std::string_view label, IconId icon = IconId::None,
            ButtonStyle style = ButtonStyle::Secondary);

/// Large tappable row: icon or thumbnail, title, optional subtitle, chevron.
bool cardRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
             std::string_view title, std::string_view subtitle, IconId icon,
             std::uintptr_t thumbnail = 0, bool selected = false);

bool toggleRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string_view label, std::string_view description, bool& value);

bool sliderRow(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string_view label, float& value, float minimum, float maximum, float step,
               std::string_view valueText);

/// Single-line text field with a caret. Returns true when the text changed.
bool textField(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
               std::string& text, std::string_view placeholder);

void sectionHeader(Canvas& canvas, const Rect& rect, std::string_view title,
                   const Theme& theme);

/// Returns the index the user picked, or -1.
int tabs(UiContext& ui, Canvas& canvas, std::string_view id, const Rect& rect,
         const std::vector<std::string>& labels, int current);

void progressBar(Canvas& canvas, const Rect& rect, float fraction, const Theme& theme,
                 const Color& fill);

/// Advances a scroll area and returns the clamped offset. Handles flick inertia
/// and rubber-banding at the ends.
float scrollArea(UiContext& ui, std::string_view id, const Rect& viewport, float contentHeight,
                 anim::Inertia& inertia, anim::Spring1D& offset);

}  // namespace caramel::ui
