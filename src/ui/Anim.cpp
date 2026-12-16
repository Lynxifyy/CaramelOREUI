#include "ui/Anim.h"

#include <algorithm>
#include <cmath>

namespace caramel::ui::anim {
namespace {

constexpr float kFixedStep = 1.0F / 240.0F;
constexpr int kMaxSteps = 48;

}  // namespace

bool Spring1D::settled(float epsilon) const noexcept {
    return std::fabs(target_ - value_) < epsilon && std::fabs(velocity_) < epsilon;
}

float Spring1D::update(float dt, const Spring& spring) {
    if (dt <= 0.0F) {
        return value_;
    }
    const float mass = std::max(spring.mass, 0.01F);
    float remaining = std::min(dt, 0.25F);
    for (int step = 0; step < kMaxSteps && remaining > 0.0F; ++step) {
        const float h = std::min(remaining, kFixedStep);
        const float force = -spring.stiffness * (value_ - target_) - spring.damping * velocity_;
        velocity_ += (force / mass) * h;
        value_ += velocity_ * h;
        remaining -= h;
    }
    if (settled()) {
        value_ = target_;
        velocity_ = 0.0F;
    }
    return value_;
}

float clamp01(float t) { return std::clamp(t, 0.0F, 1.0F); }

float easeOutCubic(float t) {
    const float x = clamp01(t);
    const float inv = 1.0F - x;
    return 1.0F - inv * inv * inv;
}

float easeInOutCubic(float t) {
    const float x = clamp01(t);
    return x < 0.5F ? 4.0F * x * x * x : 1.0F - std::pow(-2.0F * x + 2.0F, 3.0F) / 2.0F;
}

float easeOutQuint(float t) {
    const float x = clamp01(t);
    return 1.0F - std::pow(1.0F - x, 5.0F);
}

float easeOutBack(float t) {
    const float x = clamp01(t);
    constexpr float c1 = 1.70158F;
    constexpr float c3 = c1 + 1.0F;
    const float inv = x - 1.0F;
    return 1.0F + c3 * inv * inv * inv + c1 * inv * inv;
}

float smoothstep(float t) {
    const float x = clamp01(t);
    return x * x * (3.0F - 2.0F * x);
}

Tween::Tween(float from, float to, float duration, float (*easing)(float))
    : from_(from), to_(to), duration_(duration), value_(from), easing_(easing) {
    done_ = duration_ <= 0.0F;
    if (done_) {
        value_ = to_;
    }
}

void Tween::retarget(float to, bool restart) {
    to_ = to;
    if (restart) {
        from_ = value_;
        elapsed_ = 0.0F;
        done_ = duration_ <= 0.0F;
        if (done_) {
            value_ = to_;
        }
    }
}

float Tween::update(float dt) {
    if (done_ || duration_ <= 0.0F) {
        value_ = to_;
        return value_;
    }
    elapsed_ += std::max(dt, 0.0F);
    const float t = clamp01(elapsed_ / duration_);
    const float eased = easing_ != nullptr ? easing_(t) : t;
    value_ = from_ + (to_ - from_) * eased;
    if (t >= 1.0F) {
        done_ = true;
        value_ = to_;
    }
    return value_;
}

float Inertia::update(float dt, float friction) {
    if (velocity_ == 0.0F || dt <= 0.0F) {
        return 0.0F;
    }
    const float distance = velocity_ * dt;
    const float decay = std::exp(-friction * dt);
    velocity_ *= decay;
    if (std::fabs(velocity_) < 1.0F) {
        velocity_ = 0.0F;
    }
    return distance;
}

}  // namespace caramel::ui::anim
