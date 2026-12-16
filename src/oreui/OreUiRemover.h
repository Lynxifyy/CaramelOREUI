#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "core/Hook.h"
#include "oreui/ScreenGate.h"

namespace caramel::oreui {

enum class RemovalState {
    Inactive,  ///< switched off by config; nothing was touched
    Active,    ///< the OreUI init hook is installed and the map is rewritten
    Degraded,  ///< the hook could not be installed; OreUI is still alive
};

struct RemovalReport {
    RemovalState state{RemovalState::Inactive};
    std::string mechanism;
    std::string reason;
    std::string signature;
    std::size_t entriesSeen{0};
    std::size_t entriesRemoved{0};
    bool applied{false};
};

/// Removes OreUI's screens and puts CaramelUI in their place.
///
/// Mechanism: inline-hook the function that builds the OreUI screen switch map,
/// let it run, then replace every `std::function<bool()>` gate with one that
/// returns false (or true for an allowlisted screen). The engine then falls back
/// to the classic screens, which CaramelUI draws over.
///
/// The hook is refused rather than forced when the prologue is not relocatable
/// or when no known signature matches. In that case `state` is `Degraded`, the
/// reason is recorded, and the in-game UI says so instead of claiming success.
class OreUiRemover {
public:
    static OreUiRemover& instance();

    bool install(const Policy& policy);
    void shutdown();
    void setPolicy(const Policy& policy);

    [[nodiscard]] const RemovalReport& report() const noexcept { return report_; }
    [[nodiscard]] bool active() const noexcept { return report_.state == RemovalState::Active; }

    /// Called from the detour once the engine has built its switch map.
    void onOreUiInitialised(void* oreUi);

    /// Rewrites every gate in @p oreUi. Public so it can be exercised by tests
    /// against a locally constructed map.
    static RemovalReport applyToConfigs(void* oreUi, const Policy& policy,
                                        std::size_t* entriesSeen);

private:
    OreUiRemover() = default;

    void* original_{nullptr};
    hook::InlineHook hook_;
    Policy policy_{};
    RemovalReport report_{};
    void* appliedObject_{nullptr};
};

}  // namespace caramel::oreui
