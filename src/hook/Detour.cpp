#include "hook/Detour.h"

#include <string_view>

#include "core/Hook.h"
#include "core/Log.h"

#if defined(__has_include)
#if __has_include(<pl/memory/Hook.hpp>) && !defined(CARAMEL_NO_SWEETLOADER)
#define CARAMEL_HAS_PL_HOOK 1
#include <pl/memory/Hook.hpp>
#endif
#endif

namespace caramel::hook {
namespace {

constexpr std::string_view kTag = "hook";

}  // namespace

const char* Detour::backendName() {
#if defined(CARAMEL_HAS_PL_HOOK)
    return "sweetloader";
#else
    return "inline";
#endif
}

bool Detour::install(void* target, void* detour, void** original) {
    if (installed_) {
        return true;
    }
    if (target == nullptr || detour == nullptr) {
        refusal_ = "null target or detour";
        return false;
    }
#if defined(CARAMEL_HAS_PL_HOOK)
    const int result = pl::memory::hook(target, detour, original, pl::memory::HookPriority::Normal,
                                        "CaramelOREUI");
    if (result != 0) {
        refusal_ = "sweetloader hook refused";
        return false;
    }
#else
    if (!inline_.install(target, detour, original)) {
        refusal_ = inline_.refusal();
        return false;
    }
#endif
    target_ = target;
    detour_ = detour;
    installed_ = true;
    refusal_.clear();
    log::debugf(kTag, "detour installed (", backendName(), ")");
    return true;
}

void Detour::remove() {
    if (!installed_) {
        return;
    }
#if defined(CARAMEL_HAS_PL_HOOK)
    pl::memory::unhook(target_, detour_);
#else
    inline_.remove();
#endif
    installed_ = false;
    target_ = nullptr;
    detour_ = nullptr;
}

Detour::~Detour() { remove(); }

}  // namespace caramel::hook
