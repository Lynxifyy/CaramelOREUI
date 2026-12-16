#include <cmath>

#include "harness.h"
#include "ui/Anim.h"

using namespace caramel::ui::anim;

TEST(AnimEasingEndpoints) {
    CHECK_CLOSE(easeOutCubic(0.0F), 0.0F, 1e-6);
    CHECK_CLOSE(easeOutCubic(1.0F), 1.0F, 1e-6);
    CHECK_CLOSE(easeInOutCubic(0.5F), 0.5F, 1e-6);
    CHECK_CLOSE(easeOutQuint(1.0F), 1.0F, 1e-6);
    CHECK_CLOSE(smoothstep(0.0F), 0.0F, 1e-6);
    CHECK_CLOSE(smoothstep(1.0F), 1.0F, 1e-6);
    // Out-of-range input must clamp, not extrapolate.
    CHECK_CLOSE(easeOutCubic(-3.0F), 0.0F, 1e-6);
    CHECK_CLOSE(easeOutCubic(7.0F), 1.0F, 1e-6);
}

TEST(AnimEasingIsMonotonic) {
    float previous = -1.0F;
    for (int i = 0; i <= 100; ++i) {
        const float value = easeOutCubic(static_cast<float>(i) / 100.0F);
        CHECK(value >= previous - 1e-6F);
        previous = value;
    }
}

TEST(AnimSpringConverges) {
    Spring1D spring(0.0F);
    spring.setTarget(100.0F);
    float last = 0.0F;
    for (int i = 0; i < 600; ++i) {
        last = spring.update(1.0F / 60.0F);
    }
    CHECK_CLOSE(last, 100.0F, 0.05);
    CHECK(spring.settled(0.05F));
}

TEST(AnimSpringSurvivesLongFrame) {
    Spring1D spring(0.0F);
    spring.setTarget(50.0F);
    // A 300 ms hitch is sub-stepped, so the spring must not overshoot to absurd
    // values the way a single Euler step would.
    const float value = spring.update(0.3F);
    CHECK(value > -1000.0F);
    CHECK(value < 1000.0F);
}

TEST(AnimTweenClampsAndCompletes) {
    Tween tween(0.0F, 10.0F, 0.1F);
    CHECK(!tween.done());
    tween.update(0.05F);
    CHECK_CLOSE(tween.value(), 8.75F, 1e-3);  // easeOutCubic(0.5) = 0.875
    tween.update(0.2F);
    CHECK(tween.done());
    CHECK_CLOSE(tween.value(), 10.0F, 1e-6);
    // Updating a finished tween keeps the final value.
    CHECK_CLOSE(tween.update(1.0F), 10.0F, 1e-6);
}

TEST(AnimTweenZeroDurationIsImmediate) {
    Tween tween(5.0F, 1.0F, 0.0F);
    CHECK(tween.done());
    CHECK_CLOSE(tween.value(), 1.0F, 1e-6);
}

TEST(AnimInertiaDecays) {
    Inertia inertia;
    inertia.begin(1000.0F);
    float total = 0.0F;
    for (int i = 0; i < 120; ++i) {
        total += inertia.update(1.0F / 60.0F);
    }
    CHECK(total > 0.0F);
    CHECK(total < 1000.0F * 2.0F);
    CHECK(!inertia.active());
}

TEST(AnimMotionRespectsReducedMotion) {
    Motion motion;
    CHECK_CLOSE(motion.scale(0.3F), 0.3F, 1e-6);
    motion.setReduced(true);
    CHECK_CLOSE(motion.scale(0.3F), 0.0F, 1e-6);
}
