#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/Strings.h"
#include "ui/App.h"
#include "ui/Icons.h"
#include "ui/screens/Common.h"
#include "ui/screens/Screens.h"

namespace caramel::ui::screens {
namespace {

class SettingsScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Settings; }
    std::string_view title() const override { return "Settings"; }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        const float header = drawHeader(canvas, body, "Settings", "Changes apply instantly.",
                                        ui.theme);
        const Rect tabsRect{body.x, body.y + header, std::min(body.w * 0.6F, 560.0F), 42.0F};
        const int picked = tabs(ui, canvas, "settings.tabs", tabsRect,
                                {"Look", "Performance", "OreUI", "Advanced"}, tab_);
        if (picked >= 0) {
            tab_ = picked;
        }
        const Rect content{body.x, tabsRect.bottom() + 16.0F, std::min(body.w, 760.0F),
                           body.bottom() - tabsRect.bottom() - 16.0F};
        canvas.pushClip(content);
        switch (tab_) {
            case 0: drawLook(ui, canvas, content); break;
            case 1: drawPerformance(ui, canvas, content); break;
            case 2: drawOreUi(ui, canvas, content); break;
            default: drawAdvanced(ui, canvas, content); break;
        }
        canvas.popClip();
    }

private:
    void commit() {
        auto& app = App::instance();
        app.applyTheme();
        app.saveSettings();
    }

    void row(float& cursor, const Rect& content, float height,
             const std::function<void(const Rect&)>& body) {
        const Rect cell{content.x, content.y + cursor, content.w, height};
        body(cell);
        cursor += height + 8.0F;
    }

    void drawLook(UiContext& ui, Canvas& canvas, const Rect& content) {
        auto& app = App::instance();
        auto& settings = app.settings();
        float cursor = 0.0F;
        row(cursor, content, 96.0F, [&](const Rect& cell) {
            sectionHeader(canvas, Rect{cell.x, cell.y, cell.w, 22.0F}, "Accent", ui.theme);
            const auto& names = config::accentNames();
            const float swatch = 56.0F;
            for (std::size_t i = 0; i < names.size(); ++i) {
                const Rect box{cell.x + static_cast<float>(i) * (swatch + 14.0F), cell.y + 30.0F,
                               swatch, swatch};
                const auto* accent = findAccent(names[i]);
                const Color color = accent != nullptr ? accent->base : ui.theme.accent;
                const bool active = settings.accent == names[i];
                const std::string id = "settings.accent." + names[i];
                ui.registerFocusable(id, box);
                auto& state = ui.widget(id);
                state.selection.setTarget(active ? 1.0F : 0.0F);
                state.hover.setTarget(ui.hovered(box) || ui.focused(id) ? 1.0F : 0.0F);
                const float s = state.selection.update(ui.dt);
                const float h = state.hover.update(ui.dt);
                canvas.fillRect(box, color, 16.0F);
                if (s > 0.02F || h > 0.02F) {
                    canvas.strokeRect(box.inset(-3.0F), withAlpha(color, 0.4F + 0.6F * s), 19.0F,
                                      2.0F + h);
                }
                if (s > 0.5F) {
                    drawIcon(canvas, IconId::Check, box.inset(14.0F), ui.theme.onAccent, 2.5F);
                }
                if (ui.clicked(box) || (ui.focused(id) && ui.confirmPressed())) {
                    settings.accent = names[i];
                    commit();
                }
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.glass", cell, "Glass surfaces",
                          "Translucent panels instead of flat fills", settings.glass)) {
                commit();
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.animate", cell, "Animations",
                          "Spring transitions and hover motion", settings.animate)) {
                commit();
            }
        });
        row(cursor, content, 84.0F, [&](const Rect& cell) {
            char text[16]{};
            std::snprintf(text, sizeof(text), "%.0f%%", settings.uiScale * 100.0F);
            if (sliderRow(ui, canvas, "settings.scale", cell, "Interface scale", settings.uiScale,
                          0.75F, 1.5F, 0.05F, text)) {
                commit();
            }
        });
    }

    void drawPerformance(UiContext& ui, Canvas& canvas, const Rect& content) {
        auto& app = App::instance();
        auto& settings = app.settings();
        float cursor = 0.0F;
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.boost", cell, "Frame budget guard",
                          "Drops blur and motion before it drops frames", settings.boostFps)) {
                commit();
            }
        });
        row(cursor, content, 84.0F, [&](const Rect& cell) {
            char text[24]{};
            if (settings.targetFps == 0) {
                std::snprintf(text, sizeof(text), "Device");
            } else {
                std::snprintf(text, sizeof(text), "%d fps", settings.targetFps);
            }
            float value = static_cast<float>(settings.targetFps);
            if (sliderRow(ui, canvas, "settings.fps", cell, "Frame cap", value, 0.0F, 240.0F,
                          15.0F, text)) {
                settings.targetFps = static_cast<int>(std::lround(value / 15.0F) * 15);
                if (settings.targetFps < 30) {
                    settings.targetFps = 0;
                }
                commit();
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.showfps", cell, "Show frame rate",
                          "Small counter in the bottom-right corner", settings.showFps)) {
                commit();
            }
        });
        row(cursor, content, 96.0F, [&](const Rect& cell) {
            const auto stats = ui.governor.stats();
            char text[96]{};
            std::snprintf(text, sizeof(text), "%d fps  ·  UI %.2f ms  ·  quality %d/2", stats.fps,
                          static_cast<double>(stats.uiMs), stats.quality);
            canvas.text(Rect{cell.x, cell.y + 18.0F, cell.w, 26.0F}, text, ui.theme.textDim, 13.5F);
        });
    }

    void drawOreUi(UiContext& ui, Canvas& canvas, const Rect& content) {
        auto& app = App::instance();
        auto& settings = app.settings();
        float cursor = 0.0F;
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.removeoreui", cell, "Remove OreUI",
                          "CaramelUI replaces every OreUI menu", settings.removeOreUi)) {
                commit();
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.overlays", cell, "Remove gameplay overlays",
                          "Also hides chat, death screen and safe-zone banners",
                          settings.removeGameplayOverlays)) {
                commit();
            }
        });
        row(cursor, content, 120.0F, [&](const Rect& cell) {
            sectionHeader(canvas, Rect{cell.x, cell.y, cell.w, 22.0F}, "Kept OreUI screens",
                          ui.theme);
            float x = cell.x;
            const float y = cell.y + 30.0F;
            if (settings.keepOreUiScreens.empty()) {
                canvas.text(Rect{cell.x, y, cell.w, 24.0F}, "None — everything is replaced.",
                            ui.theme.textDim, 13.0F);
                return;
            }
            for (const auto& name : settings.keepOreUiScreens) {
                const float w = canvas.measure(name, 12.5F, FontStyle::Medium).width + 28.0F;
                const Rect chip{x, y, w, 30.0F};
                canvas.fillRect(chip, withAlpha(ui.theme.accent, 0.16F), 15.0F);
                canvas.text(chip, name, ui.theme.accentLight, 12.5F, FontStyle::Medium,
                            Align::Center);
                x += w + 8.0F;
            }
        });
        row(cursor, content, 110.0F, [&](const Rect& cell) {
            const auto& report = oreui::OreUiRemover::instance().report();
            const char* state = report.state == oreui::RemovalState::Active    ? "Active"
                                : report.state == oreui::RemovalState::Degraded ? "Degraded"
                                                                                : "Inactive";
            canvas.text(Rect{cell.x, cell.y, cell.w, 24.0F}, std::string("Hook: ") + state,
                        report.state == oreui::RemovalState::Active ? ui.theme.success
                                                                    : ui.theme.warning,
                        14.0F, FontStyle::Bold);
            canvas.text(Rect{cell.x, cell.y + 26.0F, cell.w, 60.0F}, report.reason,
                        ui.theme.textDim, 12.5F);
        });
    }

    void drawAdvanced(UiContext& ui, Canvas& canvas, const Rect& content) {
        auto& app = App::instance();
        float cursor = 0.0F;
        row(cursor, content, 110.0F, [&](const Rect& cell) {
            sectionHeader(canvas, Rect{cell.x, cell.y, cell.w, 22.0F}, "Config", ui.theme);
            canvas.text(Rect{cell.x, cell.y + 26.0F, cell.w, 24.0F},
                        (app.dataDirectory() / "caramel.json").string(), ui.theme.textDim, 12.0F);
            const Rect reload{cell.x, cell.y + 56.0F, 190.0F, 44.0F};
            if (button(ui, canvas, "settings.reload", reload, "Reload from disk", IconId::Refresh,
                       ButtonStyle::Secondary)) {
                const auto loaded = config::loadOrCreate(app.dataDirectory() / "caramel.json");
                app.setSettings(loaded);
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            const Rect reset{cell.x, cell.y + 8.0F, 190.0F, 44.0F};
            if (button(ui, canvas, "settings.reset", reset, "Reset defaults", IconId::Close,
                       ButtonStyle::Danger)) {
                app.setSettings(config::Settings{});
                app.saveSettings();
            }
        });
        row(cursor, content, 76.0F, [&](const Rect& cell) {
            if (toggleRow(ui, canvas, "settings.diagnostics", cell, "Open Status on launch",
                          "Boot straight into diagnostics", app.settings().showDiagnostics)) {
                commit();
            }
        });
    }

    int tab_{0};
};

}  // namespace

std::unique_ptr<Screen> makeSettingsScreen() { return std::make_unique<SettingsScreen>(); }

}  // namespace caramel::ui::screens
