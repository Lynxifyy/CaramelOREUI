#include "core/Config.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include <nlohmann/json.hpp>

#include "core/Log.h"
#include "core/Strings.h"

namespace caramel::config {
namespace {

constexpr std::string_view kTag = "config";
using Json = nlohmann::json;

const std::vector<std::string> kAccents{"blue", "caramel", "green", "red", "violet"};

std::optional<bool> coerceBool(const Json& value) {
    if (value.is_boolean()) return value.get<bool>();
    if (value.is_number_integer()) return value.get<long long>() != 0;
    if (value.is_number_unsigned()) return value.get<unsigned long long>() != 0;
    if (value.is_number_float()) return value.get<double>() != 0.0;
    if (value.is_string()) {
        const std::string text = strings::toLower(strings::trim(value.get<std::string>()));
        if (text == "true" || text == "1" || text == "yes" || text == "on" || text == "enabled") {
            return true;
        }
        if (text == "false" || text == "0" || text == "no" || text == "off" ||
            text == "disabled") {
            return false;
        }
    }
    return std::nullopt;
}

std::optional<double> coerceNumber(const Json& value) {
    if (value.is_number()) return value.get<double>();
    if (value.is_string()) {
        try {
            return std::stod(std::string(strings::trim(value.get<std::string>())));
        } catch (...) {
            return std::nullopt;
        }
    }
    if (value.is_boolean()) return value.get<bool>() ? 1.0 : 0.0;
    return std::nullopt;
}

void readBool(const Json& root, const char* key, bool& out, Validation* validation,
              std::vector<std::string>& warnings) {
    const auto it = root.find(key);
    if (it == root.end()) return;
    if (auto parsed = coerceBool(*it)) {
        out = *parsed;
    } else {
        warnings.push_back(std::string("ignored ") + key + ": not a boolean");
    }
    (void)validation;
}

void readFloat(const Json& root, const char* key, float& out, float low, float high,
               std::vector<std::string>& warnings) {
    const auto it = root.find(key);
    if (it == root.end()) return;
    if (auto parsed = coerceNumber(*it)) {
        const auto clamped = std::clamp(static_cast<float>(*parsed), low, high);
        if (clamped != static_cast<float>(*parsed)) {
            warnings.push_back(std::string(key) + " clamped to " + std::to_string(clamped));
        }
        out = clamped;
    } else {
        warnings.push_back(std::string("ignored ") + key + ": not a number");
    }
}

void readInt(const Json& root, const char* key, int& out, int low, int high,
             std::vector<std::string>& warnings) {
    const auto it = root.find(key);
    if (it == root.end()) return;
    if (auto parsed = coerceNumber(*it)) {
        const int value = static_cast<int>(std::lround(*parsed));
        const int clamped = std::clamp(value, low, high);
        if (clamped != value) {
            warnings.push_back(std::string(key) + " clamped to " + std::to_string(clamped));
        }
        out = clamped;
    } else {
        warnings.push_back(std::string("ignored ") + key + ": not a number");
    }
}

}  // namespace

const std::vector<std::string>& accentNames() { return kAccents; }

std::optional<Settings> fromJson(std::string_view json, Validation* validation) {
    Json root = Json::parse(json.begin(), json.end(), nullptr, false);
    if (root.is_discarded()) {
        if (validation) validation->warnings.push_back("config is not valid JSON");
        return std::nullopt;
    }
    if (!root.is_object()) {
        if (validation) validation->warnings.push_back("config root is not an object");
        return std::nullopt;
    }

    Settings settings;
    std::vector<std::string> warnings;
    readBool(root, "removeOreUi", settings.removeOreUi, validation, warnings);
    readBool(root, "showCaramelUi", settings.showCaramelUi, validation, warnings);
    readBool(root, "animate", settings.animate, validation, warnings);
    readBool(root, "glass", settings.glass, validation, warnings);
    readBool(root, "showDiagnostics", settings.showDiagnostics, validation, warnings);
    readBool(root, "boostFps", settings.boostFps, validation, warnings);
    readBool(root, "removeGameplayOverlays", settings.removeGameplayOverlays, validation,
             warnings);
    readBool(root, "showFps", settings.showFps, validation, warnings);
    readFloat(root, "uiScale", settings.uiScale, 0.75F, 1.5F, warnings);
    readInt(root, "targetFps", settings.targetFps, 0, 240, warnings);

    if (const auto it = root.find("accent"); it != root.end() && it->is_string()) {
        const std::string accent = strings::toLower(it->get<std::string>());
        if (std::find(kAccents.begin(), kAccents.end(), accent) != kAccents.end()) {
            settings.accent = accent;
        } else {
            warnings.push_back("unknown accent '" + accent + "', kept blue");
        }
    }

    if (const auto it = root.find("lastWorldId"); it != root.end() && it->is_string()) {
        settings.lastWorldId = it->get<std::string>();
    }
    if (const auto it = root.find("keepOreUiScreens");
        it != root.end() && it->is_array()) {
        settings.keepOreUiScreens.clear();
        for (const auto& item : *it) {
            if (item.is_string()) {
                settings.keepOreUiScreens.push_back(item.get<std::string>());
            }
        }
    }

    if (validation) validation->warnings = std::move(warnings);
    return settings;
}

std::string toJson(const Settings& settings) {
    Json root = Json::object();
    root["removeOreUi"] = settings.removeOreUi;
    root["showCaramelUi"] = settings.showCaramelUi;
    root["animate"] = settings.animate;
    root["glass"] = settings.glass;
    root["showDiagnostics"] = settings.showDiagnostics;
    root["boostFps"] = settings.boostFps;
    root["removeGameplayOverlays"] = settings.removeGameplayOverlays;
    root["showFps"] = settings.showFps;
    root["lastWorldId"] = settings.lastWorldId;
    root["uiScale"] = settings.uiScale;
    root["targetFps"] = settings.targetFps;
    root["accent"] = settings.accent;
    root["keepOreUiScreens"] = settings.keepOreUiScreens;
    return root.dump(2) + "\n";
}

Settings loadOrCreate(const std::filesystem::path& path, Validation* validation) {
    Settings defaults;
    if (path.empty()) {
        return defaults;
    }
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        save(path, defaults, nullptr);
        return defaults;
    }
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        log::warn(kTag, std::string("cannot open ") + path.string());
        return defaults;
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    const std::string text = buffer.str();
    if (auto parsed = fromJson(text, validation)) {
        return *parsed;
    }

    const auto backup = path.string() + ".broken";
    std::filesystem::rename(path, backup, ec);
    log::warn(kTag, std::string("config was corrupt, backed up to ") + backup);
    save(path, defaults, nullptr);
    return defaults;
}

bool save(const std::filesystem::path& path, const Settings& settings, std::string* error) {
    if (path.empty()) {
        if (error) *error = "empty path";
        return false;
    }
    std::error_code ec;
    if (auto parent = path.parent_path(); !parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            if (error) *error = ec.message();
            return false;
        }
    }
    const auto temp = path.string() + ".tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        if (!output.is_open()) {
            if (error) *error = "cannot open temp file";
            return false;
        }
        const std::string payload = toJson(settings);
        output.write(payload.data(), static_cast<std::streamsize>(payload.size()));
        output.flush();
        if (!output) {
            if (error) *error = "write failed";
            return false;
        }
    }
    std::filesystem::rename(temp, path, ec);
    if (ec) {
        std::error_code copyError;
        std::filesystem::copy_file(temp, path,
                                   std::filesystem::copy_options::overwrite_existing, copyError);
        std::error_code removeError;
        std::filesystem::remove(temp, removeError);
        if (copyError) {
            if (error) *error = copyError.message();
            return false;
        }
    }
    return true;
}

}  // namespace caramel::config
