#include <algorithm>
#include <memory>
#include <string_view>

#include "ui/screens/Screens.h"

#include "ui/App.h"
#include "ui/Icons.h"
#include "ui/screens/Common.h"
#include "ui/screens/Screens.h"

namespace caramel::ui::screens {
namespace {

class PauseScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Pause; }
    std::string_view title() const override { return "Paused"; }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        canvas.fillRect(body, withAlpha(ui.theme.abyss, 0.72F), 0.0F);

        const float width = std::min(body.w * 0.42F, 460.0F);
        const float buttonH = 56.0F;
        const float gap = 12.0F;
        const int buttonCount = 4;
        const float height =
            120.0F + static_cast<float>(buttonCount) * (buttonH + gap) + 24.0F;
        const Rect panel{body.x + body.w * 0.5F - width * 0.5F,
                         body.y + body.h * 0.5F - height * 0.5F, width, height};
        drawPanel(canvas, panel, ui.theme, true, ui.governor.effectsAllowed());

        canvas.text(Rect{panel.x + 24.0F, panel.y + 24.0F, panel.w - 48.0F, 34.0F}, "Paused",
                    ui.theme.text, 26.0F, FontStyle::Display);
        canvas.text(Rect{panel.x + 24.0F, panel.y + 60.0F, panel.w - 48.0F, 24.0F},
                    "OreUI's pause menu is replaced by this one.", ui.theme.textDim, 12.5F);

        float y = panel.y + 100.0F;
        auto& app = App::instance();
        const Rect resume{panel.x + 24.0F, y, panel.w - 48.0F, buttonH};
        if (button(ui, canvas, "pause.resume", resume, "Resume", IconId::Play,
                   ButtonStyle::Primary)) {
            if (app.hooks().resumeGame) {
                app.hooks().resumeGame();
            }
        }
        y += buttonH + gap;

        const Rect settings{panel.x + 24.0F, y, panel.w - 48.0F, buttonH};
        if (button(ui, canvas, "pause.settings", settings, "Settings", IconId::Gear,
                   ButtonStyle::Secondary)) {
            app.router().push(screens::makeSettingsScreen());
        }
        y += buttonH + gap;

        const Rect mods{panel.x + 24.0F, y, panel.w - 48.0F, buttonH};
        if (button(ui, canvas, "pause.mods", mods, "Mods", IconId::Puzzle, ButtonStyle::Secondary)) {
            app.router().push(screens::makeModsScreen());
        }
        y += buttonH + gap;

        const Rect status{panel.x + 24.0F, y, panel.w - 48.0F, buttonH};
        if (button(ui, canvas, "pause.status", status, "Status", IconId::Chart,
                   ButtonStyle::Secondary)) {
            app.router().push(screens::makeDiagnosticsScreen());
        }
        y += buttonH + gap;

        canvas.text(Rect{panel.x + 24.0F, y + 6.0F, panel.w - 48.0F, 22.0F},
                    "Resume returns to the game. Back closes this menu too.", ui.theme.textDim,
                    12.0F, FontStyle::Regular, Align::Center);
    }
};

}  // namespace

std::unique_ptr<Screen> makePauseScreen() { return std::make_unique<PauseScreen>(); }

}  // namespace caramel::ui::screens
