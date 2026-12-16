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

/// Same search through the dynamic loader instead of `/proc/self/maps`. The
/// linker knows the load bias and the segment sizes even when the mapping has a
/// name no path comparison can recognise (`/memfd:…`, an APK sub-path, a deleted
/// cache file), which is exactly when the maps walk comes back empty.
std::optional<Module> findModuleByPhdr(std::string_view basename);

/// Whether [address, address + size) lies in a readable mapping. Used before
/// dereferencing a pointer handed over by code that may not be what we think.
bool readable(std::uintptr_t address, std::size_t size);

/// Whether a `/proc/self/maps` path names @p basename. Libraries are mapped
/// under names that are not their file name: `/memfd:libminecraftpe.so`,
/// `base.apk!/lib/arm64-v8a/libminecraftpe.so`, a deleted cache copy. Public so
/// the matching rules can be tested without a device.
bool modulePathMatches(std::string_view path, std::string_view basename);

/// `/proc/self/cmdline` (the process name), empty when it cannot be read.
std::string processName();

/// `path perms` for every mapping whose path looks like a shared object, capped
/// at @p limit. Only used to explain a failed search in the log.
std::vector<std::string> sharedObjectPaths(std::size_t limit);
std::optional<Module> mainExecutable();

std::size_t pageSize();

/// Reads through `process_vm_readv` on Android (a bad pointer is an error, not a
/// SIGSEGV) and falls back to memcpy on hosts.
bool read(std::uintptr_t address, void* out, std::size_t size);
bool write(std::uintptr_t address, const void* data, std::size_t size);

bool makeWritable(void* address, std::size_t size);
bool makeExecutable(void* address, std::size_t size);
void* allocateExecutable(std::size_t size);

/// Executable memory within branch reach of @p target, or null. A single
/// instruction can be replaced atomically; two cannot.
void* allocateNear(std::uintptr_t target, std::size_t size);
bool freeExecutable(void* address, std::size_t size);
void flushInstructionCache(void* address, std::size_t size);

/// Resolves a path without following a replaced file (maps reports " (deleted)").
std::string cleanMapsPath(std::string_view raw);

}  // namespace caramel::mem
