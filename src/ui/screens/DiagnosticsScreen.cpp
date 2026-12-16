#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "core/Log.h"
#include "core/Strings.h"
#include "game/Engine.h"
#include "ui/App.h"
#include "ui/Icons.h"
#include "ui/screens/Common.h"
#include "ui/screens/Screens.h"

namespace caramel::ui::screens {
namespace {

struct Line {
    std::string text;
    Color color;
};

class DiagnosticsScreen final : public Screen {
public:
    oreui::ScreenId id() const override { return oreui::ScreenId::Diagnostics; }
    std::string_view title() const override { return "Status"; }

    void update(UiContext& ui, float dt) override {
        refreshTimer_ += dt;
        if (refreshTimer_ > 1.0F) {
            refreshTimer_ = 0.0F;
            rebuild();
        }
        (void)ui;
    }

    void draw(UiContext& ui, Canvas& canvas, const Rect& body) override {
        if (lines_.empty()) {
            rebuild();
        }
        const float header = drawHeader(canvas, body, "Status", "What CaramelOREUI actually did.",
                                        ui.theme);
        const Rect column{body.x, body.y + header, body.w, body.bottom() - body.y - header};
        const float lineH = 22.0F;
        const float contentH = std::max(lineH, static_cast<float>(lines_.size()) * lineH + 24.0F);
        const float offset = scrollArea(ui, "diag.scroll", column, contentH, inertia_, scroll_);
        canvas.pushClip(column);
        for (std::size_t i = 0; i < lines_.size(); ++i) {
            const float y = column.y + 8.0F + static_cast<float>(i) * lineH - offset;
            if (y + lineH < column.y || y > column.bottom()) {
                continue;
            }
            canvas.text(Rect{column.x, y, column.w, lineH}, lines_[i].text, lines_[i].color, 13.0F,
                        FontStyle::Medium);
        }
        canvas.popClip();
    }

private:
    void add(std::string text, const Color& color) { lines_.push_back(Line{std::move(text), color}); }

    void rebuild() {
        lines_.clear();
        auto& app = App::instance();
        auto& engine = game::Engine::instance();
        const auto& theme = app.ui().theme;

        add("", theme.text);
        add("ENGINE", theme.textMuted);
        add("  attached: " + std::string(engine.attached() ? "yes" : "no"),
            engine.attached() ? theme.success : theme.danger);
        const auto& build = engine.build();
        add("  build id: " + (build.buildId.empty() ? std::string("unknown") : build.buildId),
            theme.text);
        add("  module: " + engine.module().basename + "  base " +
                strings::hex(engine.module().base),
            theme.text);
        if (const auto* image = engine.image(); image != nullptr) {
            add("  elf: " + std::string(image->is64() ? "64-bit" : "32-bit") + "  imports " +
                    std::to_string(image->importedSymbols().size()),
                theme.text);
        }

        add("", theme.text);
        add("OREUI REMOVAL", theme.textMuted);
        const auto& report = oreui::OreUiRemover::instance().report();
        const char* state = report.state == oreui::RemovalState::Active      ? "active"
                            : report.state == oreui::RemovalState::Degraded  ? "degraded"
                                                                             : "inactive";
        add("  state: " + std::string(state),
            report.state == oreui::RemovalState::Active ? theme.success : theme.warning);
        add("  reason: " + (report.reason.empty() ? std::string("not installed yet")
                                                  : report.reason),
            theme.text);
        add("  screens removed: " + std::to_string(report.entriesRemoved) + " / " +
                std::to_string(report.entriesSeen),
            theme.text);

        add("", theme.text);
        add("FRAME BUDGET", theme.textMuted);
        const auto stats = app.ui().governor.stats();
        add("  " + std::to_string(stats.fps) + " fps  ·  ui " + strings::formatMs(stats.uiMs) +
                "  ·  quality " + std::to_string(stats.quality) + "/2",
            theme.text);

        add("", theme.text);
        add("RECENT OREUI DECISIONS", theme.textMuted);
        if (app.recentDecisions().empty()) {
            add("  none yet", theme.textDim);
        }
        const auto& decisions = app.recentDecisions();
        const std::size_t first = decisions.size() > 6 ? decisions.size() - 6 : 0;
        for (std::size_t i = first; i < decisions.size(); ++i) {
            add(std::string("  ") + (decisions[i].suppress ? "replace " : "keep    ") +
                    decisions[i].reason,
                decisions[i].suppress ? theme.accentLight : theme.textDim);
        }

        add("", theme.text);
        add("LOG", theme.textMuted);
        const std::string tail = log::recent(14);
        std::size_t start = 0;
        while (start < tail.size()) {
            const std::size_t end = tail.find('\n', start);
            const std::size_t stop = end == std::string::npos ? tail.size() : end;
            if (stop > start) {
                add("  " + tail.substr(start, stop - start), theme.textDim);
            }
            if (end == std::string::npos) break;
            start = end + 1;
        }
    }

    std::vector<Line> lines_;
    anim::Inertia inertia_;
    anim::Spring1D scroll_{0.0F};
    float refreshTimer_{1.0F};
};

}  // namespace

std::unique_ptr<Screen> makeDiagnosticsScreen() { return std::make_unique<DiagnosticsScreen>(); }

}  // namespace caramel::ui::screens
