#include "ui/screens/Screens.h"

#include <memory>

namespace caramel::ui::screens {

std::unique_ptr<Screen> makeScreenFor(oreui::ScreenId id) {
    switch (id) {
        case oreui::ScreenId::Home:
        case oreui::ScreenId::Play:
            return makeHomeScreen();
        case oreui::ScreenId::Worlds:
        case oreui::ScreenId::Servers:
            return makeWorldsScreen();
        case oreui::ScreenId::Settings:
        case oreui::ScreenId::Persona:
            return makeSettingsScreen();
        case oreui::ScreenId::Mods:
            return makeModsScreen();
        case oreui::ScreenId::Pause:
            return makePauseScreen();
        case oreui::ScreenId::Diagnostics:
        case oreui::ScreenId::Progress:
        case oreui::ScreenId::Other:
            return makeDiagnosticsScreen();
        case oreui::ScreenId::Marketplace:
        case oreui::ScreenId::Modal:
        case oreui::ScreenId::None:
            break;
    }
    return nullptr;
}

}  // namespace caramel::ui::screens
