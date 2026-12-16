#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Config.h"
#include "oreui/OreUiRemover.h"
#include "oreui/ScreenGate.h"
#include "ui/Screen.h"
#include "ui/Widgets.h"

namespace caramel::ui {

/// What the platform layer can ask CaramelUI to do.
struct AppHooks {
    std::function<void()> resumeGame;
    std::function<void()> closeUi;
    std::function<void()> quitToMenu;
    std::function<void(const std::string& worldId)> launchWorld;
    std::function<void()> openModsFolder;
    std::function<void()> reloadMods;
};

/// Owns the UI state that outlives one screen: theme, router, config, hooks and
/// the frame governor. The renderer calls `frame()` once per presented frame.
class App {
public:
    static App& instance();

    void configure(const config::Settings& settings, std::filesystem::path dataDirectory,
                   AppHooks hooks);
    void setSettings(const config::Settings& settings);
    void applyTheme();
    void saveSettings();

    void frame(Canvas& canvas, float dt);

    /// Called when the game reports a screen change. `paused` drives the pause
    /// menu; OreUI ids are routed to their CaramelUI counterpart.
    void onScreenChanged(oreui::ScreenId screen, bool paused);
    void routeTo(oreui::ScreenId screen);
    void handleBack();

    [[nodiscard]] Router& router() noexcept { return router_; }
    [[nodiscard]] UiContext& ui() noexcept { return ui_; }
    [[nodiscard]] config::Settings& settings() noexcept { return settings_; }
    [[nodiscard]] const config::Settings& settings() const noexcept { return settings_; }
    [[nodiscard]] const AppHooks& hooks() const noexcept { return hooks_; }
    [[nodiscard]] const std::filesystem::path& dataDirectory() const noexcept {
        return dataDirectory_;
    }
    [[nodiscard]] bool paused() const noexcept { return paused_; }
    /// True once when Back was pressed at the root of the stack: the platform
    /// layer hides the overlay.
    bool takeCloseRequest() noexcept {
        const bool requested = closeRequested_;
        closeRequested_ = false;
        return requested;
    }
    [[nodiscard]] const std::vector<oreui::Decision>& recentDecisions() const noexcept {
        return decisions_;
    }

    /// Records an OreUI gate decision for the diagnostics screen.
    void noteDecision(const oreui::Decision& decision);

private:
    App() = default;

    void drawBackground(Canvas& canvas, const Rect& rect);
    void drawSidebar(Canvas& canvas, const Rect& rect);

    UiContext ui_{};
    Router router_{};
    config::Settings settings_{};
    AppHooks hooks_{};
    std::filesystem::path dataDirectory_{};
    std::vector<oreui::Decision> decisions_{};
    anim::Spring1D sidebarGlow_{0.0F};
    double startedAt_{0.0};
    bool paused_{false};
    bool closeRequested_{false};
    bool configured_{false};
};

}  // namespace caramel::ui
