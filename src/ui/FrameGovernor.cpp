#include "ui/FrameGovernor.h"

#include <algorithm>
#include <cmath>

namespace caramel::ui {
namespace {

constexpr float kEmaWeight = 0.1F;
constexpr double kRecoverySeconds = 1.0;

}  // namespace

void FrameGovernor::configure(const Config& config) {
    config_ = config;
    if (!config_.enabled) {
        quality_ = 0;
        averageUiMs_ = 0.0F;
        return;
    }
    quality_ = 2;
}

void FrameGovernor::beginFrame(double nowSeconds) {
    if (!config_.enabled) {
        return;
    }
    if (hasLastFrame_) {
        const double delta = nowSeconds - lastFrameTime_;
        if (delta > 0.0) {
            stats_.frameMs = static_cast<float>(delta * 1000.0);
            stats_.fps = static_cast<int>(std::lround(1.0 / delta));
        }
    }
    lastFrameTime_ = nowSeconds;
    hasLastFrame_ = true;
}

void FrameGovernor::recordUi(double uiMs) {
    if (!config_.enabled) {
        stats_.uiMs = 0.0F;
        return;
    }
    const float sample = static_cast<float>(std::max(uiMs, 0.0));
    stats_.uiMs = sample;
    averageUiMs_ = averageUiMs_ == 0.0F ? sample
                                        : averageUiMs_ * (1.0F - kEmaWeight) + sample * kEmaWeight;
}

void FrameGovernor::endFrame(double nowSeconds) {
    if (!config_.enabled) {
        stats_.quality = 0;
        return;
    }
    const float budget = std::max(config_.budgetMs, 0.1F);
    if (averageUiMs_ > budget) {
        quality_ = std::max(0, quality_ - 1);
        goodStreak_ = 0.0;
    } else if (averageUiMs_ < budget * 0.5F) {
        if (goodStreak_ == 0.0) {
            goodStreak_ = nowSeconds;
        } else if (nowSeconds - goodStreak_ >= kRecoverySeconds) {
            quality_ = std::min(2, quality_ + 1);
            goodStreak_ = nowSeconds;
        }
    } else {
        goodStreak_ = 0.0;
    }
    stats_.quality = quality_;
}

bool FrameGovernor::shouldThrottle(double nowSeconds) const {
    if (!config_.enabled || config_.targetFps <= 0 || !hasLastFrame_) {
        return false;
    }
    const double minimumDelta = 1.0 / static_cast<double>(config_.targetFps);
    return (nowSeconds - lastFrameTime_) < minimumDelta * 0.9;
}

}  // namespace caramel::ui
