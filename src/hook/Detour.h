#pragma once

#include <string>

#include "core/Hook.h"

namespace caramel::hook {

/// Function detour with a host-provided backend.
///
/// Inside the game the sweetloader already links a hardened hooking backend
/// (Dobby with prologue verification and a per-target chain), so CaramelOREUI
/// uses it instead of shipping a second trampoline engine. Standalone builds and
/// host tests fall back to the small in-tree InlineHook.
class Detour {
public:
    Detour() = default;
    ~Detour();
    Detour(const Detour&) = delete;
    Detour& operator=(const Detour&) = delete;

    bool install(void* target, void* detour, void** original);
    void remove();

    [[nodiscard]] bool installed() const noexcept { return installed_; }
    [[nodiscard]] const std::string& refusal() const noexcept { return refusal_; }
    [[nodiscard]] static const char* backendName();

private:
    InlineHook inline_;
    void* target_{nullptr};
    void* detour_{nullptr};
    bool installed_{false};
    std::string refusal_;
};

}  // namespace caramel::hook
