#pragma once

#include <cstddef>
#include <vector>

namespace caramel::ui::anim {

/// Semi-implicit Euler spring. Sub-stepped at a fixed 240 Hz so a long frame
/// (a world load can stall for 300 ms) cannot make the spring explode.
struct Spring {
    float stiffness{220.0F};
    float damping{26.0F};
    float mass{1.0F};
};

class Spring1D {
public:
    explicit Spring1D(float value = 0.0F) : value_(value), target_(value) {}

    void setTarget(float target) { target_ = target; }
    void snap(float value) { value_ = value; target_ = value; velocity_ = 0.0F; }
    [[nodiscard]] float value() const noexcept { return value_; }
    [[nodiscard]] float target() const noexcept { return target_; }
    [[nodiscard]] bool settled(float epsilon = 0.001F) const noexcept;

    /// Advances by @p dt seconds. Returns the new value.
    float update(float dt, const Spring& spring = {});

private:
    float value_{0.0F};
    float target_{0.0F};
    float velocity_{0.0F};
};

float easeOutCubic(float t);
float easeInOutCubic(float t);
float easeOutQuint(float t);
float easeOutBack(float t);
float smoothstep(float t);
float clamp01(float t);

/// Linear tween with an easing curve; `update` returns the eased value.
class Tween {
public:
    Tween(float from, float to, float duration, float (*easing)(float) = &easeOutCubic);

    void retarget(float to, bool restart = true);
    [[nodiscard]] bool done() const noexcept { return done_; }
    [[nodiscard]] float value() const noexcept { return value_; }
    float update(float dt);

private:
    float from_{0.0F};
    float to_{0.0F};
    float duration_{0.0F};
    float elapsed_{0.0F};
    float value_{0.0F};
    bool done_{true};
    float (*easing_)(float){nullptr};
};

/// Honours the system "remove animations" setting by scaling every duration.
class Motion {
public:
    void setReduced(bool reduced) { reduced_ = reduced; }
    [[nodiscard]] bool reduced() const noexcept { return reduced_; }
    [[nodiscard]] float scale(float seconds) const noexcept {
        return reduced_ ? 0.0F : seconds;
    }

private:
    bool reduced_{false};
};

/// Tracks a decaying scroll velocity so a flick keeps moving and settles.
class Inertia {
public:
    void begin(float velocity) { velocity_ = velocity; }
    void stop() { velocity_ = 0.0F; }
    [[nodiscard]] float velocity() const noexcept { return velocity_; }
    [[nodiscard]] bool active() const noexcept { return velocity_ != 0.0F; }
    /// Returns the distance to scroll this frame and decays the velocity.
    float update(float dt, float friction = 6.0F);

private:
    float velocity_{0.0F};
};

}  // namespace caramel::ui::anim
