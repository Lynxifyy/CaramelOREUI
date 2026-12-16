#include "game/GameCommands.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "core/Log.h"
#include "core/Strings.h"

namespace caramel::game {
namespace {

constexpr std::string_view kTag = "worlds";

std::int64_t fileTimeToUnix(std::filesystem::file_time_type time) {
    // libc++ (NDK 27) ships no std::chrono::clock_cast, so anchor the file
    // clock to the system clock by measuring "now" in both.
    const auto anchor = std::filesystem::file_time_type::clock::now();
    const auto systemNow = std::chrono::system_clock::now();
    const auto delta = time - anchor;
    const auto shifted = systemNow + std::chrono::duration_cast<std::chrono::system_clock::duration>(delta);
    return std::chrono::duration_cast<std::chrono::seconds>(shifted.time_since_epoch()).count();
}

std::string readSmallFile(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

}  // namespace

std::vector<WorldEntry> listWorlds(const std::filesystem::path& worldsDirectory) {
    std::vector<WorldEntry> worlds;
    std::error_code ec;
    if (!std::filesystem::is_directory(worldsDirectory, ec)) {
        return worlds;
    }
    for (const auto& entry : std::filesystem::directory_iterator(worldsDirectory, ec)) {
        if (ec) break;
        if (!entry.is_directory()) continue;
        WorldEntry world;
        world.path = entry.path();
        world.id = entry.path().filename().string();

        const auto nameFile = entry.path() / "levelname.txt";
        std::string name = readSmallFile(nameFile);
        while (!name.empty() && (name.back() == '\n' || name.back() == '\r')) {
            name.pop_back();
        }
        world.name = name.empty() ? world.id : name;

        const auto icon = entry.path() / "world_icon.jpeg";
        std::error_code iconError;
        world.hasIcon = std::filesystem::exists(icon, iconError);

        const auto level = entry.path() / "level.dat";
        std::error_code levelError;
        if (std::filesystem::exists(level, levelError)) {
            const auto time = std::filesystem::last_write_time(level, levelError);
            if (!levelError) {
                world.modifiedUnix = fileTimeToUnix(time);
            }
        }
        worlds.push_back(std::move(world));
    }
    sortWorlds(worlds);
    return worlds;
}

void sortWorlds(std::vector<WorldEntry>& worlds) {
    std::sort(worlds.begin(), worlds.end(), [](const WorldEntry& a, const WorldEntry& b) {
        if (a.modifiedUnix != b.modifiedUnix) {
            return a.modifiedUnix > b.modifiedUnix;
        }
        return a.name < b.name;
    });
}

OptionsFile parseOptions(std::string_view text) {
    OptionsFile file;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = text.find('\n', start);
        const std::size_t stop = end == std::string_view::npos ? text.size() : end;
        std::string line(text.substr(start, stop - start));
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        file.lines.push_back(line);
        const std::string_view trimmed = strings::trim(line);
        if (!trimmed.empty() && trimmed.front() != '#') {
            const std::size_t colon = trimmed.find(':');
            if (colon != std::string_view::npos) {
                OptionLine option;
                option.key = std::string(strings::trim(trimmed.substr(0, colon)));
                option.value = std::string(strings::trim(trimmed.substr(colon + 1)));
                if (!option.key.empty()) {
                    file.entries.push_back(std::move(option));
                }
            }
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
    if (!file.lines.empty() && file.lines.back().empty() && text.size() > 0 &&
        text.back() == '\n') {
        file.lines.pop_back();
    }
    return file;
}

std::optional<std::string> findOption(const OptionsFile& file, std::string_view key) {
    for (const auto& option : file.entries) {
        if (option.key == key) {
            return option.value;
        }
    }
    return std::nullopt;
}

std::string setOption(std::string_view text, std::string_view key, std::string_view value) {
    OptionsFile file = parseOptions(text);
    const std::string replacement = std::string(key) + ":" + std::string(value);
    bool replaced = false;
    for (auto& line : file.lines) {
        const std::string_view trimmed = strings::trim(line);
        if (trimmed.empty() || trimmed.front() == '#') continue;
        const std::size_t colon = trimmed.find(':');
        if (colon == std::string_view::npos) continue;
        const std::string_view lineKey = strings::trim(trimmed.substr(0, colon));
        if (lineKey != key) continue;
        line = replacement;
        replaced = true;
    }
    if (!replaced) {
        file.lines.push_back(replacement);
    }
    std::string out;
    for (const auto& line : file.lines) {
        out += line;
        out += '\n';
    }
    return out;
}

std::optional<std::string> readOption(const std::filesystem::path& optionsFile,
                                      std::string_view key) {
    const std::string text = readSmallFile(optionsFile);
    if (text.empty()) {
        return std::nullopt;
    }
    return findOption(parseOptions(text), key);
}

bool writeOption(const std::filesystem::path& optionsFile, std::string_view key,
                 std::string_view value, std::string* error) {
    std::string text = readSmallFile(optionsFile);
    const std::string updated = setOption(text, key, value);
    const auto temp = optionsFile.string() + ".caramel.tmp";
    {
        std::ofstream output(temp, std::ios::binary | std::ios::trunc);
        if (!output.is_open()) {
            if (error) *error = "cannot open " + temp;
            return false;
        }
        output.write(updated.data(), static_cast<std::streamsize>(updated.size()));
        if (!output) {
            if (error) *error = "write failed";
            return false;
        }
    }
    std::error_code ec;
    std::filesystem::rename(temp, optionsFile, ec);
    if (ec) {
        if (error) *error = ec.message();
        return false;
    }
    return true;
}

std::vector<std::filesystem::path> comMojangCandidates() {
    std::vector<std::filesystem::path> candidates;
    if (const char* env = std::getenv("CARAMEL_COMOJANG"); env != nullptr && env[0] != '\0') {
        candidates.emplace_back(env);
    }
    candidates.emplace_back(
        "/storage/emulated/0/Android/data/com.mojang.minecraftpe/files/games/com.mojang");
    candidates.emplace_back("/sdcard/Android/data/com.mojang.minecraftpe/files/games/com.mojang");
    candidates.emplace_back("/sdcard/games/com.mojang");
    candidates.emplace_back("/storage/emulated/0/games/com.mojang");
    return candidates;
}

std::filesystem::path resolveComMojang() {
    const auto candidates = comMojangCandidates();
    std::error_code ec;
    for (const auto& candidate : candidates) {
        if (std::filesystem::is_directory(candidate, ec)) {
            return candidate;
        }
    }
    return candidates.empty() ? std::filesystem::path{} : candidates.front();
}

std::vector<std::uint8_t> readFileBytes(const std::filesystem::path& path,
                                        std::size_t maxBytes) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size == 0 || size > maxBytes) {
        return {};
    }
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    std::ifstream input(path, std::ios::binary);
    if (!input.is_open()) {
        return {};
    }
    input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!input) {
        return {};
    }
    return bytes;
}

std::uint64_t directorySize(const std::filesystem::path& directory, std::size_t maxEntries) {
    std::uint64_t total = 0;
    std::error_code ec;
    std::size_t visited = 0;
    for (auto it = std::filesystem::recursive_directory_iterator(
             directory, std::filesystem::directory_options::skip_permission_denied, ec);
         it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        if (ec) break;
        if (++visited > maxEntries) break;
        std::error_code sizeError;
        if (it->is_regular_file(sizeError)) {
            total += it->file_size(sizeError);
        }
    }
    return total;
}

}  // namespace caramel::game
