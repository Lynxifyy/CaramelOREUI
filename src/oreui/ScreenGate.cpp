#include "oreui/ScreenGate.h"

#include <array>
#include <utility>

#include "core/Strings.h"

namespace caramel::oreui {
namespace {

struct Rule {
    std::string_view needle;
    ScreenId screen;
};

// Ordered: the first match wins, so put the specific names before the generic
// ones ("InGameSettings" before "Settings", "MainMenu" before "Menu").
constexpr std::array<Rule, 24> kRules{{
    {"MainMenu", ScreenId::Home},
    {"PreStartScreen", ScreenId::Progress},
    {"PlayScreen", ScreenId::Play},
    {"WorldTemplate", ScreenId::Worlds},
    {"StartFromTemplate", ScreenId::Worlds},
    {"CreateNewWorld", ScreenId::Worlds},
    {"EditWorld", ScreenId::Worlds},
    {"Realms", ScreenId::Servers},
    {"SendInvites", ScreenId::Servers},
    {"SignIn", ScreenId::Servers},
    {"Marketplace", ScreenId::Marketplace},
    {"Persona", ScreenId::Persona},
    {"InGameSettings", ScreenId::Settings},
    {"PackSettings", ScreenId::Settings},
    {"PlayerPermissions", ScreenId::Settings},
    {"SafeZone", ScreenId::Settings},
    {"Settings", ScreenId::Settings},
    {"GameMenu", ScreenId::Pause},
    {"Pause", ScreenId::Pause},
    {"DeathScreen", ScreenId::Modal},
    {"BedScreen", ScreenId::Modal},
    {"UpdateVersion", ScreenId::Modal},
    {"CloudSync", ScreenId::Progress},
    {"Credits", ScreenId::Other},
}};

constexpr std::array<std::string_view, 5> kOverlayMarkers{{
    "GameChat",
    "DeathScreen",
    "SafeZone",
    "Hud",
    "BedScreen",
}};

}  // namespace

bool ScreenGate::isOreUi(std::string_view className) {
    return !className.empty() && strings::startsWith(className, "OreUI::");
}

bool ScreenGate::isGameplayOverlay(std::string_view className) {
    for (const auto marker : kOverlayMarkers) {
        if (className.find(marker) != std::string_view::npos) {
            return true;
        }
    }
    return false;
}

ScreenId ScreenGate::classify(std::string_view className) {
    if (className.empty()) {
        return ScreenId::None;
    }
    for (const auto& rule : kRules) {
        if (className.find(rule.needle) != std::string_view::npos) {
            return rule.screen;
        }
    }
    return isOreUi(className) ? ScreenId::Other : ScreenId::None;
}

Decision ScreenGate::decide(std::string_view className) const {
    Decision decision;
    if (!isOreUi(className)) {
        decision.reason = "not OreUI";
        return decision;
    }
    for (const auto& keep : policy_.keep) {
        if (!keep.empty() && className.find(keep) != std::string_view::npos) {
            decision.reason = "kept by allowlist";
            return decision;
        }
    }
    if (isGameplayOverlay(className)) {
        if (!policy_.removeGameplayOverlays) {
            decision.reason = "gameplay overlay kept";
            return decision;
        }
        decision.suppress = true;
        decision.screen = ScreenId::None;
        decision.reason = "gameplay overlay removed";
        return decision;
    }
    if (!policy_.removeMenus) {
        decision.reason = "menu removal disabled";
        return decision;
    }
    decision.suppress = true;
    decision.screen = classify(className);
    decision.reason = "OreUI screen replaced";
    return decision;
}

bool ScreenGate::keepConfigEntry(std::string_view key, const Policy& policy) {
    if (key.empty()) {
        return true;  // an unreadable key is never a licence to disable something
    }
    for (const auto& keep : policy.keep) {
        if (!keep.empty() && key.find(keep) != std::string_view::npos) {
            return true;
        }
    }
    if (isGameplayOverlay(key)) {
        return !policy.removeGameplayOverlays;
    }
    return !policy.removeMenus;
}

std::string_view ScreenGate::idName(ScreenId id) {
    switch (id) {
        case ScreenId::None: return "none";
        case ScreenId::Home: return "home";
        case ScreenId::Play: return "play";
        case ScreenId::Worlds: return "worlds";
        case ScreenId::Servers: return "servers";
        case ScreenId::Settings: return "settings";
        case ScreenId::Mods: return "mods";
        case ScreenId::Pause: return "pause";
        case ScreenId::Diagnostics: return "diagnostics";
        case ScreenId::Progress: return "progress";
        case ScreenId::Marketplace: return "marketplace";
        case ScreenId::Persona: return "persona";
        case ScreenId::Modal: return "modal";
        case ScreenId::Other: return "other";
    }
    return "none";
}

}  // namespace caramel::oreui
