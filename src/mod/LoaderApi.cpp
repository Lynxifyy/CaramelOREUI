#include "mod/LoaderApi.h"

#include <dlfcn.h>
#include <link.h>

#include <vector>

#include "LoaderSymbols.generated.hpp"

namespace caramel::loader {
namespace {

struct Candidate {
    void* handle;
    const char* name;
};

int collectLoaded(dl_phdr_info* info, size_t, void* data) {
    auto* candidates = static_cast<std::vector<Candidate>*>(data);
    if (!isPreloaderPath(info->dlpi_name)) {
        return 0;
    }
    if (void* handle = dlopen(info->dlpi_name, RTLD_NOW | RTLD_NOLOAD)) {
        candidates->push_back({handle, info->dlpi_name});
    }
    return 0;
}

std::vector<Candidate> candidates() {
    std::vector<Candidate> found;
    for (const char* name : kPreloaderNames) {
        if (void* handle = dlopen(name, RTLD_NOW | RTLD_NOLOAD)) {
            found.push_back({handle, name});
        }
    }
    dl_iterate_phdr(&collectLoaded, &found);
    // A build that links the preloader into the app itself. Only -rdynamic puts
    // its symbols in the executable's dynamic table, so this is the last resort.
    if (void* handle = dlopen(nullptr, RTLD_NOW)) {
        found.push_back({handle, "the global scope"});
    }
    return found;
}

template <typename Function>
Function lookup(void* handle, const char* name) {
    if (void* symbol = handle != nullptr ? dlsym(handle, name) : nullptr) {
        return reinterpret_cast<Function>(symbol);
    }
    return nullptr;
}

Api resolveFrom(const Candidate& candidate) {
    Api api;
    api.source = candidate.name;
    api.registerRenderCallback = lookup<decltype(api.registerRenderCallback)>(
        candidate.handle, symbols::kRegisterRenderCallback);
    if (api.registerRenderCallback == nullptr) {
        // The first candidate that lacks the render seam is not the preloader.
        return Api{};
    }
    api.registerTouchCallback = lookup<decltype(api.registerTouchCallback)>(
        candidate.handle, symbols::kRegisterTouchCallback);
    api.registerKeyCallback = lookup<decltype(api.registerKeyCallback)>(
        candidate.handle, symbols::kRegisterKeyCallback);
    api.registerTextInputCallback = lookup<decltype(api.registerTextInputCallback)>(
        candidate.handle, symbols::kRegisterTextInputCallback);
    return api;
}

Api resolve() {
    for (const Candidate& candidate : candidates()) {
        if (Api api = resolveFrom(candidate); api.usable()) {
            return api;
        }
    }
    Api missing;
    missing.missing = symbols::kRegisterRenderCallback;
    return missing;
}

} // namespace

const Api& api() {
    static const Api resolved = resolve();
    return resolved;
}

} // namespace caramel::loader
