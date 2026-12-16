#include <filesystem>
#include <fstream>
#include <string>

#include "core/Config.h"
#include "harness.h"

using namespace caramel;

namespace {

std::filesystem::path scratchDir(const char* name) {
    const auto dir = std::filesystem::temp_directory_path() / "caramel-tests" / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

}  // namespace

TEST(ConfigDefaultsRoundTrip) {
    config::Settings settings;
    const std::string json = config::toJson(settings);
    config::Validation validation;
    const auto parsed = config::fromJson(json, &validation);
    CHECK(parsed.has_value());
    CHECK(validation.warnings.empty());
    if (parsed) {
        CHECK_EQ(parsed->removeOreUi, settings.removeOreUi);
        CHECK_EQ(parsed->accent, settings.accent);
        CHECK_CLOSE(parsed->uiScale, settings.uiScale, 1e-6);
        CHECK_EQ(parsed->targetFps, settings.targetFps);
    }
}

TEST(ConfigClampsAndCoerces) {
    const std::string json = R"({
        "uiScale": 9.0,
        "targetFps": -20,
        "accent": "chartreuse",
        "animate": "no",
        "glass": 0,
        "keepOreUiScreens": ["Chat", 5, "Persona"]
    })";
    config::Validation validation;
    const auto parsed = config::fromJson(json, &validation);
    CHECK(parsed.has_value());
    if (!parsed) return;
    CHECK_CLOSE(parsed->uiScale, 1.5F, 1e-6);
    CHECK_EQ(parsed->targetFps, 0);
    CHECK_EQ(parsed->accent, std::string("blue"));
    CHECK_EQ(parsed->animate, false);
    CHECK_EQ(parsed->glass, false);
    CHECK_EQ(parsed->keepOreUiScreens.size(), std::size_t{2});
    CHECK_EQ(validation.warnings.size(), std::size_t{3});  // scale, fps, accent
}

TEST(ConfigRejectsCorruptJson) {
    config::Validation validation;
    CHECK(!config::fromJson("{ this is not json", &validation).has_value());
    CHECK(!validation.warnings.empty());
    CHECK(!config::fromJson("[1,2,3]", &validation).has_value());
}

TEST(ConfigLoadCreatesMissingFile) {
    const auto dir = scratchDir("config-create");
    const auto path = dir / "caramel.json";
    const auto settings = config::loadOrCreate(path);
    CHECK(std::filesystem::exists(path));
    CHECK_EQ(settings.accent, std::string("blue"));
    CHECK(!std::filesystem::exists(path.string() + ".tmp"));
}

TEST(ConfigLoadBacksUpCorruptFile) {
    const auto dir = scratchDir("config-corrupt");
    const auto path = dir / "caramel.json";
    {
        std::ofstream out(path);
        out << "{ broken";
    }
    config::Validation validation;
    const auto settings = config::loadOrCreate(path, &validation);
    CHECK(std::filesystem::exists(path.string() + ".broken"));
    CHECK(std::filesystem::exists(path));
    CHECK_EQ(settings.accent, std::string("blue"));
    CHECK(!validation.warnings.empty());
}

TEST(ConfigSaveIsAtomic) {
    const auto dir = scratchDir("config-save");
    const auto path = dir / "nested" / "caramel.json";
    config::Settings settings;
    settings.accent = "caramel";
    settings.uiScale = 1.25F;
    std::string error;
    CHECK(config::save(path, settings, &error));
    CHECK(error.empty());
    const auto loaded = config::loadOrCreate(path);
    CHECK_EQ(loaded.accent, std::string("caramel"));
    CHECK_CLOSE(loaded.uiScale, 1.25F, 1e-6);
    CHECK(!std::filesystem::exists(path.string() + ".tmp"));
}

TEST(ConfigAccentNamesMatchTheme) {
    CHECK_EQ(config::accentNames().size(), std::size_t{5});
    CHECK_EQ(config::accentNames().front(), std::string("blue"));
}
