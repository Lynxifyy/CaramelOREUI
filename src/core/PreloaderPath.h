#pragma once

#include <cstring>

namespace caramel::loader {

/// The sonames the client can load; both export the same pl:: surface.
inline constexpr const char* kPreloaderNames[] = {"librustyloader.so", "libsweetloader.so"};

/// True when @p path names one of the preloader libraries.
///
/// Compared by basename, not substring: `libsweetloader_nethernet.so` is a
/// different library that is also mapped, and handing its handle to dlsym would
/// report every entry point as missing.
inline bool isPreloaderPath(const char* path) noexcept {
    if (path == nullptr || path[0] == '\0') {
        return false;
    }
    const char* base = std::strrchr(path, '/');
    base = base != nullptr ? base + 1 : path;
    for (const char* name : kPreloaderNames) {
        if (std::strcmp(base, name) == 0) {
            return true;
        }
    }
    return false;
}

} // namespace caramel::loader
