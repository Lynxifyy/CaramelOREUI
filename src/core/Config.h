#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::config {

/// User-facing settings. Every field has a safe default so a missing or
/// corrupt config file still starts a working UI.
struct Settings {
    bool removeOreUi = true;      ///< master switch for the OreUI suppression
    bool showCaramelUi = true;    ///< draw the replacement UI
    bool animate = true;          ///< honour reduced-motion when false
    bool glass = true;            ///< translucent surfaces instead of opaque
    bool showDiagnostics = false; ///< boot into the diagnostics screen
    bool boostFps = true;         ///< enable the frame-budget governor
    bool removeGameplayOverlays = false; ///< also hide chat / death / safe-zone
    bool showFps = false;         ///< small frame counter in the corner
    std::string lastWorldId;      ///< last world opened, for the Home card
    float uiScale = 1.0f;         ///< 0.75 .. 1.5
    int targetFps = 0;            ///< 0 = device refresh, otherwise 30..240
    std::string accent = "blue";  ///< blue | caramel | green | red | violet
    std::vector<std::string> keepOreUiScreens;  ///< per-screen opt-in escape hatch
};

struct Validation {
    std::vector<std::string> warnings;
};

/// Parses a JSON document. Unknown keys are ignored, wrong types are coerced
/// when unambiguous, out-of-range numbers are clamped and reported.
std::optional<Settings> fromJson(std::string_view json, Validation* validation = nullptr);

std::string toJson(const Settings& settings);

/// Reads `path`, creating it with defaults when absent. A corrupt file is
/// backed up next to the original and replaced, never silently discarded.
Settings loadOrCreate(const std::filesystem::path& path, Validation* validation = nullptr);

/// Writes atomically (temp file + rename) so a crash mid-write cannot leave a
/// truncated config that fails to parse on the next launch.
bool save(const std::filesystem::path& path, const Settings& settings, std::string* error = nullptr);

/// The accent names the UI accepts. Order is the swatch order in Settings.
const std::vector<std::string>& accentNames();

}  // namespace caramel::config
