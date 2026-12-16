#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "core/Strings.h"
#include "game/GameCommands.h"
#include "ui/App.h"
#include "ui/Icons.h"
#include "ui/screens/Common.h"
#include "ui/screens/Screens.h"

namespace caramel::ui::screens {
namespace {

struct ModEntry {
    std::string name;
    std::string kind;
    std::uint64_t bytes{0};
};

class ModsScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Mods; }
    std::string_view title() const override { return "Mods"; }

    void enter() override { reload(); }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        const float header = drawHeader(canvas, body, "Mods", "SweetLoader packages in this build.",
                                        ui.theme);
        const Rect toolbar{body.x, body.y + header, body.w, 46.0F};
        const Rect refresh{toolbar.x, toolbar.y, 150.0F, toolbar.h};
        if (button(ui, canvas, "mods.refresh", refresh, "Rescan", IconId::Refresh,
                   ButtonStyle::Secondary)) {
            reload();
        }
        const Rect open{refresh.right() + 12.0F, toolbar.y, 170.0F, toolbar.h};
        if (button(ui, canvas, "mods.open", open, "Mods folder", IconId::Puzzle,
                   ButtonStyle::Ghost)) {
            if (App::instance().hooks().openModsFolder) {
                App::instance().hooks().openModsFolder();
            }
        }
        canvas.text(Rect{body.right() - 300.0F, toolbar.y, 300.0F, toolbar.h},
                    std::to_string(mods_.size()) + " mod(s) found", ui.theme.textDim, 13.0F,
                    FontStyle::Medium, Align::Right);

        const Rect list{body.x, toolbar.bottom() + 14.0F, body.w,
                        body.bottom() - toolbar.bottom() - 14.0F};
        const float rowH = 72.0F;
        const float contentH =
            std::max(rowH, static_cast<float>(mods_.size()) * (rowH + 10.0F));
        const float offset = scrollArea(ui, "mods.scroll", list, contentH, inertia_, scroll_);
        canvas.pushClip(list);
        for (std::size_t i = 0; i < mods_.size(); ++i) {
            const Rect row{list.x, list.y + static_cast<float>(i) * (rowH + 10.0F) - offset,
                           list.w, rowH};
            if (row.bottom() < list.y || row.y > list.bottom()) {
                continue;
            }
            drawPanel(canvas, row, ui.theme, false, false);
            const float iconSize = 26.0F;
            canvas.fillRect(Rect{row.x + 16.0F, row.y + row.h * 0.5F - 22.0F, 44.0F, 44.0F},
                            withAlpha(ui.theme.accent, 0.14F), 12.0F);
            drawIcon(canvas, IconId::Puzzle,
                     Rect{row.x + 25.0F, row.y + row.h * 0.5F - 13.0F, iconSize, iconSize},
                     ui.theme.accentLight, 2.0F);
            canvas.text(Rect{row.x + 76.0F, row.y + 12.0F, row.w - 300.0F, 26.0F}, mods_[i].name,
                        ui.theme.text, 16.0F, FontStyle::Bold);
            canvas.text(Rect{row.x + 76.0F, row.y + 38.0F, row.w - 300.0F, 22.0F},
                        strings::humanBytes(mods_[i].bytes) + "  ·  " + mods_[i].kind,
                        ui.theme.textDim, 12.0F);
        }
        canvas.popClip();
        if (mods_.empty()) {
            canvas.text(list, "No mods in the mods folder yet.", ui.theme.textDim, 15.0F,
                        FontStyle::Regular, Align::Center);
        }
    }

private:
    void reload() {
        mods_.clear();
        const auto folder = App::instance().dataDirectory().parent_path() / "mods";
        std::error_code ec;
        if (!std::filesystem::is_directory(folder, ec)) {
            return;
        }
        for (const auto& entry : std::filesystem::directory_iterator(folder, ec)) {
            if (ec) break;
            if (!entry.is_regular_file()) continue;
            const auto ext = strings::toLower(entry.path().extension().string());
            std::string kind;
            if (ext == ".universe") {
                kind = "universe package";
            } else if (ext == ".singularity") {
                kind = "singularity package";
            } else if (ext == ".so") {
                kind = "native library";
            } else {
                continue;
            }
            ModEntry mod;
            mod.name = entry.path().filename().string();
            mod.kind = std::move(kind);
            std::error_code sizeError;
            mod.bytes = entry.file_size(sizeError);
            mods_.push_back(std::move(mod));
        }
        std::sort(mods_.begin(), mods_.end(),
                  [](const ModEntry& a, const ModEntry& b) { return a.name < b.name; });
    }

    std::vector<ModEntry> mods_;
    anim::Inertia inertia_;
    anim::Spring1D scroll_{0.0F};
};

}  // namespace

std::unique_ptr<Screen> makeModsScreen() { return std::make_unique<ModsScreen>(); }

}  // namespace caramel::ui::screens
