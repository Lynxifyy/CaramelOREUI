#pragma once

#include <cstdint>

namespace caramel::ui {

struct FrameStats {
    float frameMs{0.0F};
    float uiMs{0.0F};
    int fps{0};
    int quality{2};
};

/// Keeps the replacement UI inside a frame budget.
///
/// The honest claim behind "FPS boost" is this class: OreUI is not built, and
/// what replaces it is bounded. The governor measures the milliseconds the UI
/// itself spends, and when that exceeds the budget it first drops decoration
/// (blur, glow, parallax) and then stops animating, before it ever considers
/// drawing less often. Quality only climbs back after a full second under half
/// the budget, so a busy world does not make the UI flicker between tiers.
class FrameGovernor {
public:
    struct Config {
        bool enabled{true};
        float budgetMs{3.0F};
        int targetFps{0};  ///< 0 = follow the device refresh rate
    };

    void configure(const Config& config);
    [[nodiscard]] Config config() const noexcept { return config_; }

    void beginFrame(double nowSeconds);
    void recordUi(double uiMs);
    void endFrame(double nowSeconds);

    /// 2 = everything, 1 = no blur/glow/parallax, 0 = flat fills, no animation.
    [[nodiscard]] int quality() const noexcept { return quality_; }
    [[nodiscard]] bool effectsAllowed() const noexcept { return quality_ >= 2; }
    [[nodiscard]] bool animationAllowed() const noexcept { return quality_ >= 1; }
    [[nodiscard]] FrameStats stats() const noexcept { return stats_; }

    /// True when the frame should be skipped to hold the target frame rate.
    [[nodiscard]] bool shouldThrottle(double nowSeconds) const;

private:
    Config config_{};
    float averageUiMs_{0.0F};
    double lastFrameTime_{0.0};
    double goodStreak_{0.0};
    int quality_{2};
    FrameStats stats_{};
    bool hasLastFrame_{false};
};

}  // namespace caramel::ui
