#include "harness.h"
#include "ui/FrameGovernor.h"

using namespace caramel::ui;

namespace {

void pump(FrameGovernor& governor, double startTime, int frames, double uiMs) {
    double time = startTime;
    for (int i = 0; i < frames; ++i) {
        governor.beginFrame(time);
        governor.recordUi(uiMs);
        governor.endFrame(time);
        time += 1.0 / 60.0;
    }
}

}  // namespace

TEST(GovernorStartsAtFullQuality) {
    FrameGovernor governor;
    governor.configure({true, 3.0F, 0});
    CHECK_EQ(governor.quality(), 2);
    CHECK(governor.effectsAllowed());
    CHECK(governor.animationAllowed());
}

TEST(GovernorDropsQualityUnderBudgetPressure) {
    FrameGovernor governor;
    governor.configure({true, 2.0F, 0});
    pump(governor, 0.0, 200, 20.0);  // 20 ms per frame, way over 2 ms
    CHECK(governor.quality() < 2);
    CHECK(!governor.effectsAllowed());
}

TEST(GovernorReachesFlatQualityUnderSustainedPressure) {
    FrameGovernor governor;
    governor.configure({true, 1.0F, 0});
    pump(governor, 0.0, 600, 30.0);
    CHECK_EQ(governor.quality(), 0);
    CHECK(!governor.animationAllowed());
}

TEST(GovernorRecoversSlowlyAfterPressureEnds) {
    FrameGovernor governor;
    governor.configure({true, 4.0F, 0});
    pump(governor, 0.0, 400, 40.0);
    const int depressed = governor.quality();
    CHECK(depressed < 2);
    pump(governor, 100.0, 60, 0.2);   // one second of cheap frames
    const int afterOneSecond = governor.quality();
    CHECK(afterOneSecond >= depressed);
    CHECK(afterOneSecond < 2);        // recovery is deliberately not instant
    pump(governor, 200.0, 240, 0.2);  // four more seconds
    CHECK_EQ(governor.quality(), 2);
}

TEST(GovernorDisabledDoesNoWork) {
    FrameGovernor governor;
    governor.configure({false, 3.0F, 0});
    pump(governor, 0.0, 60, 50.0);
    CHECK_EQ(governor.quality(), 0);
    CHECK(!governor.shouldThrottle(1.0));
}

TEST(GovernorThrottleHoldsTargetFrameRate) {
    FrameGovernor governor;
    governor.configure({true, 8.0F, 30});
    governor.beginFrame(0.0);
    governor.recordUi(0.1);
    governor.endFrame(0.0);
    CHECK(governor.shouldThrottle(0.010));  // 10 ms < 33 ms
    CHECK(!governor.shouldThrottle(0.040)); // 40 ms > 33 ms
}

TEST(GovernorReportsFrameStats) {
    FrameGovernor governor;
    governor.configure({true, 8.0F, 0});
    governor.beginFrame(0.0);
    governor.beginFrame(1.0 / 60.0);
    governor.recordUi(1.5);
    governor.endFrame(1.0 / 60.0);
    const auto stats = governor.stats();
    CHECK(stats.fps >= 59 && stats.fps <= 61);
    CHECK_CLOSE(stats.uiMs, 1.5F, 1e-4);
}
