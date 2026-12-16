#include <algorithm>
#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>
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

class WorldsScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Worlds; }
    std::string_view title() const override { return "Worlds"; }

    void enter() override {
        root_ = game::resolveComMojang();
        refresh();
    }

    void update(UiContext& ui, float dt) override {
        (void)dt;
        if (ui.actionPressed(Action::Tab)) {
            tab_ = (tab_ + 1) % 3;
            refresh();
        }
    }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        const float header = drawHeader(canvas, body, "Worlds",
                                        "Everything Minecraft can open, in one list.", ui.theme);
        const float gap = 14.0F;

        const Rect tabsRect{body.x, body.y + header, std::min(body.w * 0.55F, 520.0F), 42.0F};
        const int picked = tabs(ui, canvas, "worlds.tabs", tabsRect, {"Worlds", "Servers", "Realms"},
                                tab_);
        if (picked >= 0 && picked != tab_) {
            tab_ = picked;
            refresh();
        }

        const Rect searchRect{body.right() - std::min(body.w * 0.34F, 340.0F), tabsRect.y,
                              std::min(body.w * 0.34F, 340.0F), 42.0F};
        if (textField(ui, canvas, "worlds.search", searchRect, search_, "Search worlds")) {
            // filtering is applied at draw time, no reload needed
        }

        const Rect listArea{body.x, tabsRect.bottom() + gap, body.w,
                            body.bottom() - tabsRect.bottom() - gap};
        drawList(ui, canvas, listArea);
    }

private:
    void refresh() {
        if (tab_ == 0) {
            worlds_ = game::listWorlds(root_ / "minecraftWorlds");
        } else if (tab_ == 1) {
            worlds_ = game::listWorlds(root_ / "minecraftWorlds");
            worlds_.erase(std::remove_if(worlds_.begin(), worlds_.end(),
                                         [](const game::WorldEntry& world) {
                                             return world.path.filename().string().rfind("_", 0) ==
                                                    0;
                                         }),
                          worlds_.end());
        } else {
            worlds_.clear();
        }
    }

    [[nodiscard]] std::vector<const game::WorldEntry*> filtered() const {
        std::vector<const game::WorldEntry*> out;
        for (const auto& world : worlds_) {
            if (!search_.empty() && !strings::containsInsensitive(world.name, search_)) {
                continue;
            }
            out.push_back(&world);
        }
        return out;
    }

    void drawList(UiContext& ui, Canvas& canvas, const Rect& area) {
        if (tab_ == 2) {
            drawPanel(canvas, area, ui.theme, false, ui.governor.effectsAllowed());
            canvas.text(area.inset(28.0F), "Realms are not linked yet. Sign in from Minecraft.",
                        ui.theme.textDim, 15.0F);
            return;
        }
        const auto entries = filtered();
        const float rowH = 92.0F;
        const float gap = 12.0F;
        const float contentH = std::max(rowH, static_cast<float>(entries.size()) * (rowH + gap));
        const float offset = scrollArea(ui, "worlds.scroll", area, contentH, inertia_, scroll_);
        canvas.pushClip(area);
        for (std::size_t i = 0; i < entries.size(); ++i) {
            const auto& world = *entries[i];
            const Rect row{area.x, area.y + static_cast<float>(i) * (rowH + gap) - offset, area.w,
                           rowH};
            if (row.bottom() < area.y || row.y > area.bottom()) {
                continue;  // off-screen rows cost nothing
            }
            const std::string rowId = "world." + world.id;
            if (cardRow(ui, canvas, rowId, row, world.name,
                        describeWorld(world.sizeBytes, world.modifiedUnix, nowUnix()),
                        IconId::World, thumbnailFor(canvas, world))) {
                auto& app = App::instance();
                app.settings().lastWorldId = world.id;
                app.saveSettings();
                if (app.hooks().launchWorld) {
                    app.hooks().launchWorld(world.id);
                } else if (app.hooks().closeUi) {
                    app.hooks().closeUi();
                }
            }
            const Rect deleteRect{row.right() - 52.0F, row.y + row.h * 0.5F - 18.0F, 36.0F, 36.0F};
            if (button(ui, canvas, rowId + ".delete", deleteRect, "", IconId::Trash,
                       ButtonStyle::Ghost)) {
                pendingDelete_ = world.path;
            }
        }
        canvas.popClip();
        if (entries.empty()) {
            canvas.text(area, search_.empty() ? "No worlds found in this profile."
                                              : "Nothing matches that search.",
                        ui.theme.textDim, 15.0F, FontStyle::Regular, Align::Center);
        }
        drawDeleteConfirm(ui, canvas, area);
    }

    void drawDeleteConfirm(UiContext& ui, Canvas& canvas, const Rect& area) {
        if (pendingDelete_.empty()) {
            return;
        }
        const Rect sheet{area.x + area.w * 0.2F, area.y + area.h * 0.32F, area.w * 0.6F,
                         area.h * 0.34F};
        canvas.fillRect(area, withAlpha(ui.theme.abyss, 0.72F), 0.0F);
        drawPanel(canvas, sheet, ui.theme, true, ui.governor.effectsAllowed());
        canvas.text(sheet.inset(24.0F), "Delete this world?", ui.theme.text, 22.0F,
                    FontStyle::Bold);
        canvas.text(Rect{sheet.x + 24.0F, sheet.y + 64.0F, sheet.w - 48.0F, 40.0F},
                    "The folder is moved to a backup next to your worlds.", ui.theme.textDim, 13.5F);
        const float buttonH = 46.0F;
        const Rect cancel{sheet.x + 24.0F, sheet.bottom() - 24.0F - buttonH, 140.0F, buttonH};
        const Rect confirm{cancel.right() + 12.0F, cancel.y, 160.0F, buttonH};
        if (button(ui, canvas, "worlds.delete.cancel", cancel, "Keep", IconId::None,
                   ButtonStyle::Secondary)) {
            pendingDelete_.clear();
        }
        if (button(ui, canvas, "worlds.delete.confirm", confirm, "Delete", IconId::Trash,
                   ButtonStyle::Danger)) {
            std::error_code ec;
            auto backup = pendingDelete_;
            backup += ".caramel-backup";
            std::filesystem::rename(pendingDelete_, backup, ec);
            pendingDelete_.clear();
            refresh();
        }
        if (ui.backPressed()) {
            pendingDelete_.clear();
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

    std::filesystem::path root_;
    std::vector<game::WorldEntry> worlds_;
    std::unordered_map<std::string, std::uintptr_t> thumbnails_;
    std::filesystem::path pendingDelete_;
    std::string search_;
    anim::Inertia inertia_;
    anim::Spring1D scroll_{0.0F};
    int tab_{0};
};

}  // namespace

std::unique_ptr<Screen> makeWorldsScreen() { return std::make_unique<WorldsScreen>(); }

}  // namespace caramel::ui::screens
