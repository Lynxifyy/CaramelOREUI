#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace caramel::oreui {

/// The replacement surfaces CaramelUI can show. A suppressed OreUI entry point
/// maps to one of these so the player lands somewhere instead of a black frame.
enum class ScreenId : std::uint8_t {
    None = 0,
    Home,
    Play,
    Worlds,
    Servers,
    Settings,
    Mods,
    Pause,
    Diagnostics,
    Progress,
    Marketplace,
    Persona,
    Modal,
    Other,
};

struct Policy {
    bool removeMenus{true};
    /// Chat, the death screen and safe-zone overlays are OreUI too. Removing them
    /// breaks gameplay, so they stay unless the user explicitly asks.
    bool removeGameplayOverlays{false};
    /// Substring allowlist: a class name containing any entry is never suppressed.
    std::vector<std::string> keep;
};

struct Decision {
    bool suppress{false};
    ScreenId screen{ScreenId::None};
    std::string reason;
};

/// Decides what happens to one OreUI object, using only its RTTI class name.
/// Pure and fully unit-tested: this is the rule set the whole "remove OreUI"
/// feature reduces to, so it must be readable and predictable.
class ScreenGate {
public:
    void setPolicy(const Policy& policy) { policy_ = policy; }
    [[nodiscard]] const Policy& policy() const noexcept { return policy_; }

    [[nodiscard]] Decision decide(std::string_view className) const;

    /// True for any `OreUI::` object. An empty name is never OreUI: an unreadable
    /// vtable must not be treated as proof.
    static bool isOreUi(std::string_view className);

    /// True for overlays that live on top of gameplay rather than replacing it.
    static bool isGameplayOverlay(std::string_view className);

    static ScreenId classify(std::string_view className);
    static std::string_view idName(ScreenId id);

    /// Same decision as `decide`, but for the plain screen names used as keys in
    /// OreUI's own switch map ("PlayScreen", "GameMenu", ...). Returns true when
    /// the entry must keep its original behaviour.
    static bool keepConfigEntry(std::string_view key, const Policy& policy);

private:
    Policy policy_{};
};

}  // namespace caramel::oreui
