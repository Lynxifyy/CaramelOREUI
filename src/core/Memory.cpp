#include "core/Memory.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <link.h>
#include <sstream>

#include "core/Log.h"
#include "core/Strings.h"

#if defined(__ANDROID__)
#include <sys/uio.h>
#endif

namespace caramel::mem {
namespace {

constexpr std::string_view kTag = "memory";

bool parsePermissions(std::string_view text, MapEntry& entry) {
    if (text.size() < 3) {
        return false;
    }
    entry.readable = text[0] == 'r';
    entry.writable = text[1] == 'w';
    entry.executable = text[2] == 'x';
    return true;
}

bool parseHex(std::string_view text, std::uint64_t& value) {
    if (text.empty()) {
        return false;
    }
    value = 0;
    for (char c : text) {
        int digit = -1;
        if (c >= '0' && c <= '9') digit = c - '0';
        else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;
        value = (value << 4) | static_cast<std::uint64_t>(digit);
    }
    return true;
}

}  // namespace

std::string cleanMapsPath(std::string_view raw) {
    std::string_view path = strings::trim(raw);
    constexpr std::string_view kDeleted = " (deleted)";
    if (strings::endsWith(path, kDeleted)) {
        path.remove_suffix(kDeleted.size());
    }
    return std::string(path);
}

std::optional<MapEntry> parseMapsLine(std::string_view line) {
    // 7c00000000-7c00100000 r-xp 00000000 fd:01 1234   /system/lib64/libc.so
    const std::size_t dash = line.find('-');
    if (dash == std::string_view::npos) {
        return std::nullopt;
    }
    MapEntry entry;
    std::uint64_t start = 0;
    std::uint64_t end = 0;
    // The end address is not a fixed width: Linux and Android print 8, 12 or 16
    // hex digits depending on the address space, so it runs to the next space.
    const std::size_t dashEnd = line.find(' ', dash);
    if (dashEnd == std::string_view::npos ||
        !parseHex(line.substr(0, dash), start) ||
        !parseHex(line.substr(dash + 1, dashEnd - dash - 1), end)) {
        return std::nullopt;
    }
    entry.start = static_cast<std::uintptr_t>(start);
    entry.end = static_cast<std::uintptr_t>(end);
    if (entry.end <= entry.start) {
        return std::nullopt;
    }

    const std::size_t permStart = line.find(' ', dash);
    if (permStart == std::string_view::npos) {
        return std::nullopt;
    }
    std::size_t cursor = permStart + 1;
    while (cursor < line.size() && line[cursor] == ' ') {
        ++cursor;
    }
    const std::size_t permEnd = line.find(' ', cursor);
    if (permEnd == std::string_view::npos) {
        return std::nullopt;
    }
    if (!parsePermissions(line.substr(cursor, permEnd - cursor), entry)) {
        return std::nullopt;
    }

    cursor = permEnd + 1;
    while (cursor < line.size() && line[cursor] == ' ') ++cursor;
    const std::size_t offsetEnd = line.find(' ', cursor);
    if (offsetEnd == std::string_view::npos) {
        return std::nullopt;
    }
    std::uint64_t offset = 0;
    if (!parseHex(line.substr(cursor, offsetEnd - cursor), offset)) {
        return std::nullopt;
    }
    entry.offset = offset;

    // Skip dev and inode, then take the rest as the path.
    cursor = offsetEnd + 1;
    for (int field = 0; field < 2 && cursor < line.size(); ++field) {
        while (cursor < line.size() && line[cursor] == ' ') ++cursor;
        while (cursor < line.size() && line[cursor] != ' ') ++cursor;
    }
    while (cursor < line.size() && line[cursor] == ' ') ++cursor;
    if (cursor < line.size()) {
        entry.path = cleanMapsPath(line.substr(cursor));
    }
    return entry;
}

std::vector<MapEntry> maps() {
    std::vector<MapEntry> entries;
    std::ifstream input("/proc/self/maps");
    if (!input.is_open()) {
        return entries;
    }
    std::string line;
    while (std::getline(input, line)) {
        if (auto entry = parseMapsLine(line)) {
            entries.push_back(std::move(*entry));
        }
    }
    return entries;
}

bool modulePathMatches(std::string_view path, std::string_view basename) {
    if (path.empty() || basename.empty()) {
        return false;
    }
    const std::size_t slash = path.find_last_of('/');
    if ((slash == std::string_view::npos ? path : path.substr(slash + 1)) == basename) {
        return true;
    }
    if (path.size() < basename.size() ||
        path.compare(path.size() - basename.size(), basename.size(), basename) != 0) {
        return false;
    }
    // `notlibminecraftpe.so` ends with the name but is a different file, so the
    // suffix has to start at a separator.
    const char before = path[path.size() - basename.size() - 1];
    return before == '/' || before == ':' || before == '!';
}

std::optional<Module> findModuleByPhdr(std::string_view basename) {
    struct Search {
        std::string_view name;
        std::uintptr_t base{0};
        std::uintptr_t end{0};
        std::string path;
        bool found{false};
    } search{basename};
    dl_iterate_phdr(
        [](dl_phdr_info* info, std::size_t, void* data) {
            auto* search = static_cast<Search*>(data);
            if (info->dlpi_name == nullptr || info->dlpi_name[0] == '\0') {
                return 0;  // the executable itself
            }
            if (!modulePathMatches(info->dlpi_name, search->name)) {
                return 0;
            }
            std::uintptr_t end = info->dlpi_addr;
            for (int i = 0; i < info->dlpi_phnum; ++i) {
                const auto& header = info->dlpi_phdr[i];
                if (header.p_type != PT_LOAD) {
                    continue;
                }
                const auto segmentEnd = static_cast<std::uintptr_t>(
                    info->dlpi_addr + header.p_vaddr + header.p_memsz);
                end = std::max(end, segmentEnd);
            }
            search->base = info->dlpi_addr;
            search->end = end;
            search->path = info->dlpi_name;
            search->found = true;
            return 1;
        },
        &search);
    if (!search.found || search.end <= search.base) {
        return std::nullopt;
    }
    Module module;
    module.path = search.path;
    module.basename = std::string(basename);
    module.base = search.base;
    module.end = search.end;
    for (const auto& entry : maps()) {
        if (entry.end <= search.base || entry.start >= search.end) {
            continue;
        }
        module.regions.push_back(entry);
    }
    return module;
}

bool readable(std::uintptr_t address, std::size_t size) {
    if (address == 0 || size == 0) {
        return false;
    }
    const auto end = address + size;
    for (const auto& entry : maps()) {
        if (entry.readable && address >= entry.start && end <= entry.end) {
            return true;
        }
    }
    return false;
}

std::string processName() {
    std::ifstream input("/proc/self/cmdline");
    if (!input.is_open()) {
        return {};
    }
    std::string name;
    std::getline(input, name, '\0');
    return name;
}

std::vector<std::string> sharedObjectPaths(std::size_t limit) {
    std::vector<std::string> out;
    for (const auto& entry : maps()) {
        if (out.size() >= limit) {
            break;
        }
        if (entry.path.find(".so") == std::string::npos) {
            continue;
        }
        std::string line = entry.path + " ";
        line += entry.readable ? "r" : "-";
        line += entry.writable ? "w" : "-";
        line += entry.executable ? "x" : "-";
        out.push_back(std::move(line));
    }
    return out;
}

std::optional<Module> findModule(std::string_view basename) {
    const auto all = maps();
    std::optional<Module> module;
    for (const auto& entry : all) {
        if (entry.path.empty()) continue;
        const std::size_t slash = entry.path.find_last_of('/');
        const std::string_view name =
            slash == std::string::npos ? std::string_view(entry.path)
                                       : std::string_view(entry.path).substr(slash + 1);
        if (!modulePathMatches(entry.path, basename)) {
            continue;
        }
        if (!module) {
            module = Module{};
            module->path = entry.path;
            module->basename = std::string(name);
            module->base = entry.start;
            module->end = entry.end;
        }
        module->base = std::min(module->base, entry.start);
        module->end = std::max(module->end, entry.end);
        module->regions.push_back(entry);
    }
    return module;
}

std::optional<Module> mainExecutable() {
    std::vector<MapEntry> entries;
    std::ifstream input("/proc/self/maps");
    if (!input.is_open()) {
        return std::nullopt;
    }
    std::string line;
    std::string firstPath;
    while (std::getline(input, line)) {
        auto entry = parseMapsLine(line);
        if (!entry || entry->path.empty() || entry->path[0] != '/') {
            continue;
        }
        if (firstPath.empty()) {
            firstPath = entry->path;
        }
        if (entry->executable && entry->offset == 0) {
            Module module;
            module.path = entry->path;
            module.basename = entry->path.substr(entry->path.find_last_of('/') + 1);
            module.base = entry->start;
            module.end = entry->end;
            module.regions.push_back(*entry);
            return module;
        }
        entries.push_back(std::move(*entry));
    }
    if (!firstPath.empty()) {
        return findModule(firstPath.substr(firstPath.find_last_of('/') + 1));
    }
    return std::nullopt;
}

std::size_t pageSize() {
    static const std::size_t size = [] {
        const long value = sysconf(_SC_PAGESIZE);
        return value > 0 ? static_cast<std::size_t>(value) : std::size_t{4096};
    }();
    return size;
}

bool read(std::uintptr_t address, void* out, std::size_t size) {
    if (address == 0 || out == nullptr || size == 0) {
        return false;
    }
#if defined(__ANDROID__)
    struct iovec local{};
    struct iovec remote{};
    local.iov_base = out;
    local.iov_len = size;
    remote.iov_base = reinterpret_cast<void*>(address);
    remote.iov_len = size;
    const ssize_t got = process_vm_readv(getpid(), &local, 1, &remote, 1, 0);
    if (got == static_cast<ssize_t>(size)) {
        return true;
    }
#endif
    std::memcpy(out, reinterpret_cast<const void*>(address), size);
    return true;
}

bool write(std::uintptr_t address, const void* data, std::size_t size) {
    if (address == 0 || data == nullptr || size == 0) {
        return false;
    }
    void* target = reinterpret_cast<void*>(address);
    if (!makeWritable(target, size)) {
        return false;
    }
    std::memcpy(target, data, size);
    flushInstructionCache(target, size);
    return true;
}

bool makeWritable(void* address, std::size_t size) {
    if (address == nullptr || size == 0) {
        return false;
    }
    const std::size_t page = pageSize();
    const auto start = reinterpret_cast<std::uintptr_t>(address);
    const auto aligned = start & ~(static_cast<std::uintptr_t>(page) - 1U);
    const auto span = start + size - aligned;
    // Never hand back a code page without execute permission: the mprotect would
    // succeed and every thread already running on that page would fault at once.
    // RWX first; RW only as a fallback for pages that were never executable.
    if (mprotect(reinterpret_cast<void*>(aligned), span,
                 PROT_READ | PROT_WRITE | PROT_EXEC) == 0) {
        return true;
    }
    return mprotect(reinterpret_cast<void*>(aligned), span, PROT_READ | PROT_WRITE) == 0;
}

bool makeExecutable(void* address, std::size_t size) {
    if (address == nullptr || size == 0) {
        return false;
    }
    const std::size_t page = pageSize();
    const auto start = reinterpret_cast<std::uintptr_t>(address);
    const auto aligned = start & ~(static_cast<std::uintptr_t>(page) - 1U);
    const auto span = start + size - aligned;
    return mprotect(reinterpret_cast<void*>(aligned), span, PROT_READ | PROT_EXEC) == 0;
}

void* allocateExecutable(std::size_t size) {
    const std::size_t page = pageSize();
    const std::size_t rounded = (size + page - 1U) & ~(page - 1U);
    void* memory = mmap(nullptr, rounded, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (memory == MAP_FAILED) {
        log::errorf(kTag, "mmap(", rounded, ") failed: ", std::strerror(errno));
        return nullptr;
    }
    return memory;
}

void* allocateNear(std::uintptr_t target, std::size_t size) {
    // A branch patch reaches +-128 MiB, so the stub has to live in that window.
    // MAP_FIXED_NOREPLACE is a request, not a demand: a taken address fails with
    // EEXIST and the next candidate is tried.
    const std::size_t page = pageSize();
    const std::size_t rounded = (size + page - 1U) & ~(page - 1U);
    constexpr std::uintptr_t kReach = 120U << 20;
    constexpr std::uintptr_t kStep = 64U << 10;
    for (std::uintptr_t delta = 0; delta < kReach; delta += kStep) {
        for (int side = 0; side < 2; ++side) {
            const std::uintptr_t raw = side == 0 ? target - delta : target + delta;
            const std::uintptr_t candidate = raw & ~(page - 1U);
            if (candidate == 0) {
                continue;
            }
            void* memory = mmap(reinterpret_cast<void*>(candidate), rounded,
                                PROT_READ | PROT_WRITE | PROT_EXEC,
                                MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (memory == MAP_FAILED) {
                continue;
            }
            if (reinterpret_cast<std::uintptr_t>(memory) != candidate) {
                munmap(memory, rounded);
                continue;
            }
            return memory;
        }
    }
    return nullptr;
}

bool freeExecutable(void* address, std::size_t size) {
    if (address == nullptr) return false;
    const std::size_t page = pageSize();
    const std::size_t rounded = (size + page - 1U) & ~(page - 1U);
    return munmap(address, rounded) == 0;
}

void flushInstructionCache(void* address, std::size_t size) {
#if defined(__GNUC__)
    __builtin___clear_cache(reinterpret_cast<char*>(address),
                            reinterpret_cast<char*>(address) + size);
#else
    (void)address;
    (void)size;
#endif
}

}  // namespace caramel::mem
