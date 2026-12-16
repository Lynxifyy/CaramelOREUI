#include <chrono>
#include <ctime>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/Strings.h"
#include "game/GameCommands.h"
#include "ui/App.h"
#include "ui/Icons.h"
#include "ui/screens/Common.h"
#include "ui/screens/Screens.h"

namespace caramel::ui::screens {
namespace {

std::int64_t nowUnix() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

class HomeScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Home; }
    std::string_view title() const override { return "Home"; }

    void enter() override {
        const auto root = game::resolveComMojang();
        worlds_ = game::listWorlds(root / "minecraftWorlds");
    }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        auto& app = App::instance();
        const auto& report = oreui::OreUiRemover::instance().report();
        HeaderPill pill;
        pill.visible = true;
        if (report.state == oreui::RemovalState::Active) {
            pill.text = "OreUI removed";
            pill.color = ui.theme.success;
        } else if (report.state == oreui::RemovalState::Degraded) {
            pill.text = "OreUI active";
            pill.color = ui.theme.warning;
        } else {
            pill.text = "OreUI kept";
            pill.color = ui.theme.textDim;
        }
        const float header = drawHeader(canvas, body, "Caramel", "Bedrock, but yours.", ui.theme,
                                        pill);

        const float gap = 14.0F;
        const Rect hero{body.x, body.y + header, body.w, std::min(body.h * 0.34F, 240.0F)};
        drawHero(ui, canvas, hero);

        const float quickHeight = std::min(body.bottom() - hero.bottom() - gap, 210.0F);
        const Rect quick{hero.x, hero.bottom() + gap, hero.w, quickHeight};
        drawQuickTiles(ui, canvas, quick);
        (void)app;
    }

private:
    void drawHero(UiContext& ui, Canvas& canvas, const Rect& rect) {
        drawPanel(canvas, rect, ui.theme, true, ui.governor.effectsAllowed());
        const float pad = 24.0F;

        if (worlds_.empty()) {
            canvas.text(Rect{rect.x + pad, rect.y + pad, rect.w - pad * 2.0F, 40.0F},
                        "No worlds yet", ui.theme.text, 24.0F, FontStyle::Bold);
            canvas.text(Rect{rect.x + pad, rect.y + pad + 40.0F, rect.w - pad * 2.0F, 60.0F},
                        "Create one in Minecraft, then it shows up here.", ui.theme.textDim, 14.0F);
            const Rect open{rect.x + pad, rect.bottom() - pad - 52.0F, 190.0F, 52.0F};
            if (button(ui, canvas, "home.empty.worlds", open, "Open worlds", IconId::World,
                       ButtonStyle::Secondary)) {
                App::instance().routeTo(oreui::ScreenId::Worlds);
            }
            return;
        }

        const auto& world = worlds_.front();
        const float artSize = rect.h - pad * 2.0F;
        const Rect art{rect.x + pad, rect.y + pad, artSize, artSize};
        const std::uintptr_t thumbnail = thumbnailFor(canvas, world);
        if (thumbnail != 0) {
            canvas.image(art, thumbnail, ui.theme.radiusSmall);
        } else {
            canvas.fillRect(art, withAlpha(ui.theme.accent, 0.12F), ui.theme.radiusSmall);
            drawIcon(canvas, IconId::World, art.inset(artSize * 0.3F), ui.theme.accentLight, 2.5F);
        }

        const float textX = art.right() + pad;
        canvas.text(Rect{textX, rect.y + pad, rect.w * 0.5F, 34.0F}, strings::oneLine(world.name, 42),
                    ui.theme.text, 26.0F, FontStyle::Display);
        canvas.text(Rect{textX, rect.y + pad + 40.0F, rect.w * 0.5F, 24.0F},
                    describeWorld(world.sizeBytes, world.modifiedUnix, nowUnix()),
                    ui.theme.textDim, 13.5F);

        const float buttonH = 52.0F;
        const Rect play{textX, rect.bottom() - pad - buttonH, 190.0F, buttonH};
        if (button(ui, canvas, "home.play", play, "Play", IconId::Play, ButtonStyle::Primary)) {
            auto& app = App::instance();
            app.settings().lastWorldId = world.id;
            app.saveSettings();
            if (app.hooks().launchWorld) {
                app.hooks().launchWorld(world.id);
            } else if (app.hooks().closeUi) {
                app.hooks().closeUi();
            }
        }
        const Rect more{play.right() + 12.0F, play.y, 190.0F, buttonH};
        if (button(ui, canvas, "home.worlds", more, "All worlds", IconId::World,
                   ButtonStyle::Secondary)) {
            App::instance().routeTo(oreui::ScreenId::Worlds);
        }
    }

    void drawQuickTiles(UiContext& ui, Canvas& canvas, const Rect& area) {
        const float gap = 14.0F;
        const std::vector<FlexItem> items(4, FlexItem{0.0F, 1.0F, 1.0F, 0.0F, 1e9F});
        const auto rects = layoutFlex(area, Axis::Row, gap, items);
        struct Tile {
            const char* id;
            const char* title;
            const char* body;
            IconId icon;
            oreui::ScreenId target;
        };
        const Tile tiles[4] = {
            {"home.tile.worlds", "Worlds", "Open, back up, delete", IconId::World,
             oreui::ScreenId::Worlds},
            {"home.tile.settings", "Settings", "Look, performance, OreUI", IconId::Gear,
             oreui::ScreenId::Settings},
            {"home.tile.mods", "Mods", "Installed SweetLoader mods", IconId::Puzzle,
             oreui::ScreenId::Mods},
            {"home.tile.status", "Status", "Hooks, offsets, frame budget", IconId::Chart,
             oreui::ScreenId::Diagnostics},
        };
        for (std::size_t i = 0; i < rects.size(); ++i) {
            const auto& tile = tiles[i];
            drawTile(ui, canvas, rects[i], tile.id, tile.title, tile.body, tile.icon, tile.target);
        }
    }

    void drawTile(UiContext& ui, Canvas& canvas, const Rect& rect, const char* id,
                  const char* title, const char* body, IconId icon, oreui::ScreenId target) {
        ui.registerFocusable(id, rect);
        auto& state = ui.widget(id);
        const bool hover = ui.hovered(rect) || ui.focused(id);
        state.hover.setTarget(hover ? 1.0F : 0.0F);
        const float h = state.hover.update(ui.dt);
        const Color base = mix(ui.theme.surface, ui.theme.surfaceRaised, 0.5F * h);
        canvas.fillGradient(rect, base, mix(base, ui.theme.abyss, 0.2F), ui.theme.radius);
        canvas.strokeRect(rect, mix(ui.theme.stroke, ui.theme.accentLight, 0.5F * h),
                          ui.theme.radius, 1.0F);
        const float iconSize = 26.0F;
        canvas.fillRect(Rect{rect.x + 18.0F, rect.y + 18.0F, 44.0F, 44.0F},
                        withAlpha(ui.theme.accent, 0.16F + 0.1F * h), 12.0F);
        drawIcon(canvas, icon, Rect{rect.x + 18.0F + 9.0F, rect.y + 27.0F, iconSize, iconSize},
                 ui.theme.accentLight, 2.0F);
        canvas.text(Rect{rect.x + 18.0F, rect.y + 74.0F, rect.w - 36.0F, 26.0F}, title,
                    ui.theme.text, 17.0F, FontStyle::Bold);
        canvas.text(Rect{rect.x + 18.0F, rect.y + 100.0F, rect.w - 36.0F, 40.0F}, body,
                    withAlpha(ui.theme.textDim, 0.9F), 12.5F);
        if (ui.clicked(rect) || (ui.focused(id) && ui.confirmPressed())) {
            App::instance().routeTo(target);
        }
    }

    std::uintptr_t thumbnailFor(Canvas& canvas, const game::WorldEntry& world) {
        const auto it = thumbnails_.find(world.id);
        if (it != thumbnails_.end()) {
            return it->second;
        }
        const auto bytes = game::readFileBytes(world.path / "world_icon.jpeg", 2U * 1024U * 1024U);
        const std::uintptr_t handle =
            bytes.empty() ? 0 : canvas.loadImage(bytes.data(), bytes.size());
        thumbnails_.emplace(world.id, handle);
        return handle;
    }

    std::vector<game::WorldEntry> worlds_;
    std::unordered_map<std::string, std::uintptr_t> thumbnails_;
};

}  // namespace

std::unique_ptr<Screen> makeHomeScreen() { return std::make_unique<HomeScreen>(); }

}  // namespace caramel::ui::screens
