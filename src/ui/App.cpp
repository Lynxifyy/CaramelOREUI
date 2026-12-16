#include "ui/App.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

#include "core/Log.h"
#include "core/Strings.h"
#include "ui/Icons.h"
#include "ui/screens/Screens.h"

namespace caramel::ui {
namespace {

constexpr std::string_view kTag = "ui";
constexpr float kSidebarWidth = 84.0F;

struct NavItem {
    const char* id;
    const char* label;
    IconId icon;
    oreui::ScreenId screen;
};

constexpr NavItem kNavItems[] = {
    {"nav.home", "Home", IconId::Play, oreui::ScreenId::Home},
    {"nav.worlds", "Worlds", IconId::World, oreui::ScreenId::Worlds},
    {"nav.settings", "Settings", IconId::Gear, oreui::ScreenId::Settings},
    {"nav.mods", "Mods", IconId::Puzzle, oreui::ScreenId::Mods},
    {"nav.diagnostics", "Status", IconId::Chart, oreui::ScreenId::Diagnostics},
};

}  // namespace

App& App::instance() {
    static App app;
    return app;
}

void App::configure(const config::Settings& settings, std::filesystem::path dataDirectory,
                    AppHooks hooks) {
    settings_ = settings;
    dataDirectory_ = std::move(dataDirectory);
    hooks_ = std::move(hooks);
    applyTheme();
    router_.reset(settings_.showDiagnostics ? screens::makeDiagnosticsScreen()
                                            : screens::makeHomeScreen());
    startedAt_ = 0.0;
    configured_ = true;
    log::info(kTag, "CaramelUI configured");
}

void App::setSettings(const config::Settings& settings) {
    settings_ = settings;
    applyTheme();
}

void App::applyTheme() {
    ui_.theme = makeTheme(settings_.accent, settings_.glass);
    ui_.motion.setReduced(!settings_.animate);
    ui_.governor.configure({settings_.boostFps, 3.0F, settings_.targetFps});
}

void App::saveSettings() {
    if (dataDirectory_.empty()) {
        return;
    }
    std::string error;
    if (!config::save(dataDirectory_ / "caramel.json", settings_, &error)) {
        log::errorf(kTag, "could not save settings: ", error);
    }
}

void App::noteDecision(const oreui::Decision& decision) {
    decisions_.push_back(decision);
    if (decisions_.size() > 32) {
        decisions_.erase(decisions_.begin());
    }
}

void App::onScreenChanged(oreui::ScreenId screen, bool paused) {
    paused_ = paused;
    if (paused) {
        if (router_.current() == nullptr || router_.current()->id() != oreui::ScreenId::Pause) {
            router_.push(screens::makePauseScreen());
        }
        return;
    }
    if (screen == oreui::ScreenId::None) {
        return;
    }
    routeTo(screen);
}

void App::routeTo(oreui::ScreenId screen) {
    if (screen == oreui::ScreenId::None) {
        return;
    }
    if (Screen* current = router_.current(); current != nullptr && current->id() == screen) {
        return;
    }
    auto target = screens::makeScreenFor(screen);
    if (target == nullptr) {
        router_.reset(screens::makeHomeScreen());
        return;
    }
    // The rail is a top-level navigator: switching tabs replaces the stack
    // instead of growing it, so Back always leaves the UI rather than walking
    // through visited tabs.
    router_.reset(std::move(target));
}

void App::handleBack() {
    if (Screen* screen = router_.current(); screen != nullptr && screen->onBack()) {
        return;
    }
    if (router_.depth() > 1) {
        router_.pop();
        return;
    }
    if (paused_ && hooks_.resumeGame) {
        hooks_.resumeGame();
    }
    closeRequested_ = true;
}

void App::drawBackground(Canvas& canvas, const Rect& rect) {
    canvas.fillGradient(rect, ui_.theme.abyss, mix(ui_.theme.navy, ui_.theme.abyss, 0.35F), 0.0F);

    // One slow accent glow keeps the surface from reading as a flat fill. It is
    // a single low-alpha blurred shape, so it costs one draw call and is dropped
    // entirely at reduced quality.
    if (ui_.governor.effectsAllowed()) {
        const float t = static_cast<float>(canvas.now() * 0.12);
        const float cx = rect.x + rect.w * (0.74F + 0.05F * std::sin(t));
        const float cy = rect.y + rect.h * (0.18F + 0.04F * std::cos(t * 0.8F));
        const float radius = std::min(rect.w, rect.h) * 0.42F;
        canvas.fillShadow(Rect{cx - radius, cy - radius, radius * 2.0F, radius * 2.0F}, radius,
                          radius * 0.5F, withAlpha(ui_.theme.accent, 0.07F));
    }
    if (settings_.showFps) {
        const auto stats = ui_.governor.stats();
        const std::string label = std::to_string(stats.fps) + " fps";
        canvas.text(Rect{rect.right() - 90.0F, rect.bottom() - 26.0F, 80.0F, 20.0F}, label,
                    withAlpha(ui_.theme.textMuted, 0.9F), 12.0F, FontStyle::Medium, Align::Right);
    }
}

void App::drawSidebar(Canvas& canvas, const Rect& rect) {
    const float itemH = 62.0F;
    const float top = rect.y + 96.0F;
    const Rect rail{rect.x + 8.0F, rect.y + 8.0F, kSidebarWidth - 16.0F, rect.h - 16.0F};
    drawPanel(canvas, rail, ui_.theme, false, ui_.governor.effectsAllowed());

    for (const auto& item : kNavItems) {
        const std::size_t index = static_cast<std::size_t>(&item - kNavItems);
        const Rect cell{rail.x + 8.0F, top + itemH * static_cast<float>(index), rail.w - 16.0F,
                        itemH - 6.0F};
        const bool active = router_.current() != nullptr && router_.current()->id() == item.screen;
        ui_.registerFocusable(item.id, cell);
        auto& state = ui_.widget(item.id);
        const bool hover = ui_.hovered(cell) || ui_.focused(item.id);
        state.hover.setTarget(hover ? 1.0F : 0.0F);
        state.selection.setTarget(active ? 1.0F : 0.0F);
        const float h = state.hover.update(ui_.dt);
        const float s = state.selection.update(ui_.dt);
        if (ui_.clicked(cell) || (ui_.focused(item.id) && ui_.confirmPressed())) {
            routeTo(item.screen);
        }
        if (s > 0.02F || h > 0.02F) {
            canvas.fillRect(cell, withAlpha(ui_.theme.accent, 0.16F * s + 0.07F * h),
                            ui_.theme.radiusSmall);
        }
        const float iconSize = 22.0F;
        drawIcon(canvas, item.icon,
                 Rect{cell.x + cell.w * 0.5F - iconSize * 0.5F, cell.y + 10.0F, iconSize, iconSize},
                 mix(ui_.theme.textDim, ui_.theme.accentLight, std::max(s, h)), 2.0F);
        canvas.text(Rect{cell.x, cell.y + 36.0F, cell.w, 18.0F}, item.label,
                    mix(ui_.theme.textMuted, ui_.theme.text, std::max(s, h)), 11.0F,
                    s > 0.5F ? FontStyle::Bold : FontStyle::Regular, Align::Center);
    }
}

void App::frame(Canvas& canvas, float dt) {
    if (!configured_) {
        return;
    }
    ui_.beginFrame(dt);
    const double frameStart = canvas.now();
    ui_.governor.beginFrame(frameStart);

    const Rect full = canvas.bounds();

    drawBackground(canvas, full);

    const bool showRail = router_.current() != nullptr &&
                          router_.current()->id() != oreui::ScreenId::Pause;
    Rect body = full;
    if (showRail) {
        drawSidebar(canvas, full);
        body = Rect{full.x + kSidebarWidth + 12.0F, full.y + 16.0F,
                    full.w - kSidebarWidth - 28.0F, full.h - 32.0F};
    } else {
        body = Rect{full.x + 24.0F, full.y + 16.0F, full.w - 48.0F, full.h - 32.0F};
    }

    // Input is frozen mid-transition so a tap cannot land on both screens.
    if (router_.transitioning()) {
        ui_.pointer.pressed = false;
        ui_.pointer.released = false;
        ui_.actions.clear();
    }

    router_.update(ui_, dt);
    router_.draw(ui_, canvas, body);

    if (ui_.backPressed()) {
        handleBack();
    }
    ui_.endFrame();
    ui_.governor.recordUi((canvas.now() - frameStart) * 1000.0);
    ui_.governor.endFrame(canvas.now());
}

}  // namespace caramel::ui
