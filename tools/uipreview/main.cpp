// Renders every CaramelUI screen to SVG so the real UI code can be reviewed on a
// workstation. Not part of the shipped mod.
#include <cstdlib>
#include <functional>
#include <filesystem>
#include <iostream>
#include <string>

#include "core/Config.h"
#include "core/Log.h"
#include "ui/App.h"
#include "ui/screens/Screens.h"
#include "uipreview/SvgCanvas.h"

namespace {

constexpr float kWidth = 1280.0F;
constexpr float kHeight = 800.0F;

void settle(caramel::preview::SvgCanvas& canvas, int frames) {
    for (int i = 0; i < frames; ++i) {
        canvas.advance(1.0 / 60.0);
        caramel::ui::App::instance().frame(canvas, 1.0F / 60.0F);
    }
    canvas.reset();
    canvas.advance(1.0 / 60.0);
    caramel::ui::App::instance().frame(canvas, 1.0F / 60.0F);
}

void shoot(const std::filesystem::path& out, const char* name, const char* accent, bool glass,
           const std::function<void()>& setup = {}) {
    auto& app = caramel::ui::App::instance();
    caramel::config::Settings settings;
    settings.accent = accent;
    settings.glass = glass;
    settings.showFps = true;
    app.setSettings(settings);
    if (setup) {
        setup();
    }
    caramel::preview::SvgCanvas canvas(kWidth, kHeight);
    settle(canvas, 90);
    const auto path = out / (std::string(name) + ".svg");
    if (!canvas.write(path.string())) {
        std::cerr << "could not write " << path << "\n";
        std::exit(1);
    }
    std::cout << "wrote " << path << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    const std::filesystem::path out = argc > 1 ? argv[1] : "/tmp/caramel-preview";
    std::filesystem::create_directories(out);
    caramel::log::init("uipreview");

    caramel::ui::AppHooks hooks;
    auto& app = caramel::ui::App::instance();
    caramel::config::Settings settings;
    app.configure(settings, "/tmp/caramel-preview/data", hooks);

    shoot(out, "01-home", "blue", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Home);
    });
    shoot(out, "02-worlds", "blue", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Worlds);
    });
    shoot(out, "03-settings", "caramel", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Settings);
    });
    shoot(out, "04-mods", "violet", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Mods);
    });
    shoot(out, "05-status", "green", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Diagnostics);
    });
    shoot(out, "06-pause", "red", true, [] {
        caramel::ui::App::instance().routeTo(caramel::oreui::ScreenId::Pause);
    });
    return 0;
}
