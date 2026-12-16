#pragma once

#include <memory>

#include "ui/Screen.h"

namespace caramel::ui::screens {

std::unique_ptr<Screen> makeHomeScreen();
std::unique_ptr<Screen> makeWorldsScreen();
std::unique_ptr<Screen> makeSettingsScreen();
std::unique_ptr<Screen> makeModsScreen();
std::unique_ptr<Screen> makePauseScreen();
std::unique_ptr<Screen> makeDiagnosticsScreen();

/// Maps a routed OreUI id onto the screen that replaces it. Returns nullptr for
/// ids CaramelUI has no dedicated surface for, in which case Home is used.
std::unique_ptr<Screen> makeScreenFor(oreui::ScreenId id);

}  // namespace caramel::ui::screens
