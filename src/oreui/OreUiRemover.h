#pragma once

#include <atomic>
#include <cstddef>
#include <string>
#include <vector>

#include "hook/Detour.h"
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

    /// Rolling, budgeted heap scan for live `*ScreenController` objects. Called
    /// once per frame; it never reads more than a few MiB per call.
    void sampleHeap();

    /// Logs (a few times) that an object the detour was handed is not a map.
    void noteRejectedObject(void* oreUi, std::size_t count);

    /// Logs the first few detour calls, and counts them all.
    std::size_t noteDetourCall(void* oreUi);
    [[nodiscard]] std::size_t detourCalls() const { return detourCalls_.load(); }

    /// Starts the background heap watch once, independent of the render seam.
    void startHeapWatch();

    /// Replaces `OreUI::Scene`'s working slot with a logging detour. A data
    /// write, so it needs neither a thread freeze nor executable memory.
    void tapSceneSlot();

    /// The screen the engine most recently asked OreUI to show, or `None`.
    ///
    /// Every replaced gate returns false *and* records which screen asked, so
    /// the answer to "should OreUI show this?" doubles as "the game wants to
    /// show this screen now" — the only signal CaramelUI needs to appear at the
    /// right moment, without hooking the screen stack.
    [[nodiscard]] static ScreenId takeRequestedScreen();

    /// Rewrites every gate in @p oreUi. Public so it can be exercised by tests
    /// against a locally constructed map.
    static RemovalReport applyToConfigs(void* oreUi, const Policy& policy,
                                        std::size_t* entriesSeen);

private:
    OreUiRemover() = default;

    /// Called from a replaced gate. Allocation-free: the index is small enough
    /// to live inside libc++'s inline buffer for std::function.
    static void noteRequest(std::size_t index);

    void* original_{nullptr};
    hook::Detour hook_;
    Policy policy_{};
    RemovalReport report_{};
    void* appliedObject_{nullptr};
    std::atomic<std::size_t> rejected_{};
    std::atomic<std::size_t> detourCalls_{};
    std::atomic<std::size_t> emptyLogged_{};
};

}  // namespace caramel::oreui
