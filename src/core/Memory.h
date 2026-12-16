#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::mem {

struct MapEntry {
    std::uintptr_t start{};
    std::uintptr_t end{};
    std::uint64_t offset{};
    bool readable{false};
    bool writable{false};
    bool executable{false};
    std::string path;
};

/// Parses one `/proc/self/maps` line. Pure so the permission/path edge cases
/// (deleted files, anonymous mappings, spaces in paths) are unit-testable.
std::optional<MapEntry> parseMapsLine(std::string_view line);

std::vector<MapEntry> maps();

struct Module {
    std::string path;           ///< canonical path from maps
    std::string basename;       ///< file name only
    std::uintptr_t base{};      ///< lowest mapping start
    std::uintptr_t end{};       ///< highest mapping end
    std::vector<MapEntry> regions;
};

std::optional<Module> findModule(std::string_view basename);
std::optional<Module> mainExecutable();

std::size_t pageSize();

/// Reads through `process_vm_readv` on Android (a bad pointer is an error, not a
/// SIGSEGV) and falls back to memcpy on hosts.
bool read(std::uintptr_t address, void* out, std::size_t size);
bool write(std::uintptr_t address, const void* data, std::size_t size);

bool makeWritable(void* address, std::size_t size);
bool makeExecutable(void* address, std::size_t size);
void* allocateExecutable(std::size_t size);
bool freeExecutable(void* address, std::size_t size);
void flushInstructionCache(void* address, std::size_t size);

/// Resolves a path without following a replaced file (maps reports " (deleted)").
std::string cleanMapsPath(std::string_view raw);

}  // namespace caramel::mem
