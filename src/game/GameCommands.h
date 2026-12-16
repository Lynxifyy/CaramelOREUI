#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace caramel::game {

struct WorldEntry {
    std::string id;
    std::string name;
    std::filesystem::path path;
    std::uint64_t sizeBytes{0};
    std::int64_t modifiedUnix{0};
    bool hasIcon{false};
};

/// Reads `minecraftWorlds/*/levelname.txt`. The directory name is the world id
/// the game itself uses, so a launch request can be keyed on it without parsing
/// level.dat.
std::vector<WorldEntry> listWorlds(const std::filesystem::path& worldsDirectory);

/// Newest first; ties broken by name so the order is stable across refreshes.
void sortWorlds(std::vector<WorldEntry>& worlds);

struct OptionLine {
    std::string key;
    std::string value;
};

/// Parses `options.txt`. Comments (`#`) and blank lines are kept in `lines` so a
/// write can preserve the file byte-for-byte outside the edited key.
struct OptionsFile {
    std::vector<OptionLine> entries;
    std::vector<std::string> lines;
};

OptionsFile parseOptions(std::string_view text);
std::optional<std::string> findOption(const OptionsFile& file, std::string_view key);

/// Sets @p key in @p text, preserving every other line. Pure, so the rewriting
/// rules are covered by host tests instead of by hoping.
std::string setOption(std::string_view text, std::string_view key, std::string_view value);

std::optional<std::string> readOption(const std::filesystem::path& optionsFile,
                                      std::string_view key);
bool writeOption(const std::filesystem::path& optionsFile, std::string_view key,
                 std::string_view value, std::string* error = nullptr);

/// Candidate locations for `com.mojang`, most specific first. The first existing
/// one is returned; when none exists the first candidate is returned so a caller
/// can report where it looked.
std::vector<std::filesystem::path> comMojangCandidates();
std::filesystem::path resolveComMojang();

/// Reads a small file (icons, manifests). Returns empty on failure or when the
/// file exceeds @p maxBytes.
std::vector<std::uint8_t> readFileBytes(const std::filesystem::path& path,
                                        std::size_t maxBytes = 4U * 1024U * 1024U);

/// Recursive size with a hard cap on visited entries so a pathological folder
/// cannot stall the render thread.
std::uint64_t directorySize(const std::filesystem::path& directory,
                            std::size_t maxEntries = 4096);

}  // namespace caramel::game
