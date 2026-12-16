// CaramelOREUI entry point for the sweetloader runtime.
//
// Everything platform specific lives here: the mod lifecycle, the render seam,
// the input bridge and the hooks handed to CaramelUI. The UI itself (src/ui) and
// the OreUI removal (src/oreui) know nothing about the host.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <string>

#include "core/Config.h"
#include "core/Log.h"
#include "game/Engine.h"
#include "mod/LoaderApi.h"
#include "oreui/OreUiRemover.h"
#include "platform/Android.h"
#include "platform/Jni.h"
#include "render/ImguiHost.h"
#include "ui/App.h"

#if defined(__ANDROID__) && __has_include(<pl/Mod.hpp>)
#define CARAMEL_HAS_SWEETLOADER 1
#include <pl/Input.hpp>
#include <pl/Mod.hpp>
#include <pl/Render.hpp>
#else
#error "CaramelOREUI is a sweetloader mod: point CMake at a sweetloader checkout with -DCARAMEL_SWEETLOADER_DIR=<dir>"
#endif

namespace caramel {
namespace {

constexpr std::string_view kTag = "mod";
constexpr float kReferenceShortSide = 720.0F;

/// The client keeps mods under `/data/data/<package>/…`, which no file manager
/// can read. The same package's external files directory can be read over MTP
/// and by most file managers, so the log is mirrored there.
std::filesystem::path mirrorPathFor(const std::filesystem::path& dataDirectory) {
    const std::string text = dataDirectory.generic_string();
    constexpr std::string_view prefix = "/data/data/";
    if (text.compare(0, prefix.size(), prefix) != 0) {
        return {};
    }
    const std::size_t end = text.find('/', prefix.size());
    if (end == std::string::npos) {
        return {};
    }
    const std::string package = text.substr(prefix.size(), end - prefix.size());
    if (package.empty()) {
        return {};
    }
    return "/sdcard/Android/data/" + package + "/files/CaramelOREUI/caramel.log";
}

oreui::Policy policyFrom(const config::Settings& settings) {
    oreui::Policy policy;
    policy.removeMenus = settings.removeOreUi;
    policy.removeGameplayOverlays = settings.removeGameplayOverlays;
    policy.keep = settings.keepOreUiScreens;
    return policy;
}

/// Caramel's runtime object.
///
/// The class deliberately owns no ImGui state until a render callback actually
/// runs, so a device where the render seam never becomes live still removes
/// OreUI and reports why the UI did not appear.
class CaramelMod {
public:
    bool load(pl::mod::ModContext& context);
    bool enable(pl::mod::ModContext& context);
    bool disable(pl::mod::ModContext& context);
    bool unload(pl::mod::ModContext& context);

public:
    void hide();

private:
    void onFrame(const pl::render::RenderContext& frame);
    bool onTouch(const pl::input::TouchEvent& event);
    bool onKey(const pl::input::KeyEvent& event);
    bool onText(const pl::input::TextInputEvent& event);

    void attachToHost();
    void showScreen(oreui::ScreenId screen);
    void applySettings();

    static CaramelMod*& slot();
    static CaramelMod* instance() { return slot(); }

    pl::mod::ModContext* context_{nullptr};
    render::ImguiHost host_;
    std::filesystem::path dataDirectory_;
    config::Settings settings_;
    bool enabled_{false};
    bool visible_{false};
    bool frameSeen_{false};
    double lastFrameTime_{0.0};
    float uiScale_{1.0F};
};

CaramelMod*& CaramelMod::slot() {
    static CaramelMod* mod = nullptr;
    return mod;
}

bool CaramelMod::load(pl::mod::ModContext& context) {
    slot() = this;
    context_ = &context;
    platform::jni::setJavaVm(context.javaVm());
    dataDirectory_ = context.dataDir();
    std::error_code ec;
    std::filesystem::create_directories(dataDirectory_, ec);

    log::init("CaramelOREUI", dataDirectory_ / "caramel.log");
    log::mirrorTo(mirrorPathFor(dataDirectory_));
    log::info(kTag, "loading CaramelOREUI");

    config::Validation validation;
    settings_ = config::loadOrCreate(dataDirectory_ / "caramel.json", &validation);
    for (const auto& warning : validation.warnings) {
        log::warnf(kTag, "config: ", warning);
    }

    ui::AppHooks hooks;
    hooks.resumeGame = [] {
        if (!platform::AndroidActions::sendBackKey()) {
            log::warn(kTag, "could not send BACK; close the menu manually");
        }
    };
    hooks.closeUi = [] {
        if (CaramelMod* mod = instance()) {
            mod->hide();
        }
    };
    hooks.openModsFolder = [] { log::info(kTag, "mods folder is managed by the loader"); };
    hooks.reloadMods = [] { log::info(kTag, "reload requested"); };

    ui::App::instance().configure(settings_, dataDirectory_, hooks);

    auto& engine = game::Engine::instance();
    if (!engine.attached()) {
        engine.attach();
    }
    if (!oreui::OreUiRemover::instance().install(policyFrom(settings_))) {
        log::warnf(kTag, "OreUI removal degraded: ",
                   oreui::OreUiRemover::instance().report().reason);
    }

    attachToHost();
    return true;
}

bool CaramelMod::enable(pl::mod::ModContext& context) {
    (void)context;
    enabled_ = true;
    applySettings();
    return true;
}

bool CaramelMod::disable(pl::mod::ModContext& context) {
    (void)context;
    enabled_ = false;
    visible_ = false;
    return true;
}

bool CaramelMod::unload(pl::mod::ModContext& context) {
    (void)context;
    enabled_ = false;
    visible_ = false;
    oreui::OreUiRemover::instance().shutdown();
    ui::App::instance().saveSettings();
    host_.shutdown();
    log::info(kTag, "unloaded");
    return true;
}

void CaramelMod::attachToHost() {
    const loader::Api& host = loader::api();
    if (!host.usable()) {
        log::errorf(kTag, "the preloader does not export ",
                    host.missing ? host.missing : "pl::render",
                    "; CaramelUI cannot draw. OreUI removal is unaffected.");
        return;
    }
    log::infof(kTag, "preloader API resolved from ", host.source);
    if (!host.registerRenderCallback(
            [this](const pl::render::RenderContext& frame) { onFrame(frame); })) {
        log::error(kTag, "render callback rejected; CaramelUI cannot draw");
    }
    if (host.registerTouchCallback) {
        host.registerTouchCallback(
            [this](const pl::input::TouchEvent& event) { return onTouch(event); });
    }
    if (host.registerKeyCallback) {
        host.registerKeyCallback(
            [this](const pl::input::KeyEvent& event) { return onKey(event); });
    }
    if (host.registerTextInputCallback) {
        host.registerTextInputCallback(
            [this](const pl::input::TextInputEvent& event) { return onText(event); });
    }
}

void CaramelMod::applySettings() {
    ui::App::instance().setSettings(settings_);
    oreui::OreUiRemover::instance().setPolicy(policyFrom(settings_));
}

void CaramelMod::showScreen(oreui::ScreenId screen) {
    if (!settings_.showCaramelUi) {
        return;
    }
    visible_ = true;
    ui::App::instance().onScreenChanged(screen, screen == oreui::ScreenId::Pause);
}

void CaramelMod::hide() {
    visible_ = false;
    ui::App::instance().takeCloseRequest();
}

void CaramelMod::onFrame(const pl::render::RenderContext& frame) {
    if (!enabled_) {
        return;
    }
    if (!frameSeen_) {
        frameSeen_ = true;
        log::infof(kTag, "render seam live: ", frame.viewportWidth, "x", frame.viewportHeight);
    }
    if (const auto requested = oreui::OreUiRemover::takeRequestedScreen();
        requested != oreui::ScreenId::None) {
        showScreen(requested);
    }

    const double now = std::chrono::duration<double>(
                           std::chrono::steady_clock::now().time_since_epoch())
                           .count();
    const float dt = lastFrameTime_ > 0.0
                         ? static_cast<float>(std::clamp(now - lastFrameTime_, 0.001, 0.1))
                         : 1.0F / 60.0F;
    lastFrameTime_ = now;

    if (!visible_) {
        return;
    }
    if (!host_.ready()) {
        render::HostConfig config;
        config.displayScale = 1.0F;
        config.bodyFont = "/system/fonts/Roboto-Regular.ttf";
        config.displayFont = "/system/fonts/Roboto-Medium.ttf";
        if (!host_.init(config)) {
            log::error(kTag, "ImGui init failed; hiding CaramelUI");
            hide();
            return;
        }
    }

    const float width = static_cast<float>(frame.viewportWidth);
    const float height = static_cast<float>(frame.viewportHeight);
    if (width < 2.0F || height < 2.0F) {
        return;
    }
    const float shortSide = std::min(width, height);
    uiScale_ = std::clamp(shortSide / kReferenceShortSide, 0.75F, 2.5F) * settings_.uiScale;

    host_.frame(width / uiScale_, height / uiScale_, dt, [dt](ui::Canvas& canvas) {
        ui::App::instance().frame(canvas, dt);
    });

    if (ui::App::instance().takeCloseRequest()) {
        hide();
    }
}

bool CaramelMod::onTouch(const pl::input::TouchEvent& event) {
    if (!enabled_ || !visible_) {
        return false;
    }
    auto& ui = ui::App::instance().ui();
    const float x = event.x / uiScale_;
    const float y = event.y / uiScale_;
    // Android reports DOWN(0), UP(1), MOVE(2), CANCEL(3), POINTER_DOWN(5), POINTER_UP(6).
    const bool down = event.action == 0 || event.action == 2 || event.action == 5;
    const bool up = event.action == 1 || event.action == 3 || event.action == 6;
    ui.pointer.dragY = y - ui.pointer.y;
    ui.pointer.x = x;
    ui.pointer.y = y;
    if (event.action == 0 || event.action == 5) {
        ui.pointer.pressed = true;
    }
    if (up) {
        ui.pointer.released = true;
    }
    ui.pointer.down = down && !up;
    return true;
}

bool CaramelMod::onKey(const pl::input::KeyEvent& event) {
    if (!enabled_ || !visible_) {
        return false;
    }
    if (!event.isKeyDown) {
        return true;
    }
    auto& ui = ui::App::instance().ui();
    switch (event.keyCode) {
        case 19: ui.actions.push_back(ui::Action::Up); break;
        case 20: ui.actions.push_back(ui::Action::Down); break;
        case 21: ui.actions.push_back(ui::Action::Left); break;
        case 22: ui.actions.push_back(ui::Action::Right); break;
        case 23:
        case 66: ui.actions.push_back(ui::Action::Confirm); break;
        case 4: ui.actions.push_back(ui::Action::Back); break;
        case 82: ui.actions.push_back(ui::Action::Menu); break;
        case 61: ui.actions.push_back(ui::Action::Tab); break;
        case 67: ui.backspace = true; break;
        default: break;
    }
    return true;
}

bool CaramelMod::onText(const pl::input::TextInputEvent& event) {
    if (!enabled_ || !visible_) {
        return false;
    }
    ui::App::instance().ui().typed += event.text;
    return true;
}

}  // namespace
}  // namespace caramel

#if defined(CARAMEL_HAS_SWEETLOADER)
PL_REGISTER_MOD(caramel::CaramelMod, caramel::CaramelMod{});
#endif
