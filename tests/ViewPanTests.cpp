#include "pch.h"
#include <gtest/gtest.h>
#include "ViewPanController.h"
#include "EditState.h"

#include <cmath>

using namespace QuickView;

// ---------------------------------------------------------------------------
// 1. Chromium-Inspired Axial Deadzone & Power-Law Speed Curve
// ---------------------------------------------------------------------------

TEST(ViewPanMathTests, AxialDeadzoneKeepsSingleAxisStraightAndIsC1Continuous) {
    float vx = 0.0f;
    float vy = 0.0f;

    // Within 12 DIP deadzone on both axes -> exact zero
    ViewPanMath::ComputeVelocity(12.0f, -11.5f, 1.0f, vx, vy);
    EXPECT_FLOAT_EQ(vx, 0.0f);
    EXPECT_FLOAT_EQ(vy, 0.0f);

    // Slight horizontal jitter (8 DIP <= 12 DIP) during vertical pan stays locked to vertical
    ViewPanMath::ComputeVelocity(8.0f, 62.0f, 1.0f, vx, vy);
    EXPECT_FLOAT_EQ(vx, 0.0f);
    EXPECT_GT(vy, 0.0f);

    // Just outside deadzone starts continuously from near zero (no jump step)
    ViewPanMath::ComputeVelocity(12.5f, 0.0f, 1.0f, vx, vy);
    EXPECT_GT(vx, 0.0f);
    EXPECT_LT(vx, 0.1f);
}

TEST(ViewPanMathTests, PowerLawScalesPrecisionToHighSpeedAndClampsUpperBound) {
    const float slow = ViewPanMath::AxisSpeed(32.0f, 1.0f);   // 20 DIP effective
    const float med = ViewPanMath::AxisSpeed(112.0f, 1.0f);   // 100 DIP effective
    const float fast = ViewPanMath::AxisSpeed(312.0f, 1.0f);  // 300 DIP effective
    const float clamped = ViewPanMath::AxisSpeed(5000.0f, 1.0f);

    EXPECT_GT(slow, 10.0f);
    EXPECT_LT(slow, 50.0f);
    EXPECT_GT(med, slow * 20.0f);
    EXPECT_GT(fast, med * 8.0f);
    EXPECT_FLOAT_EQ(clamped, ViewPanMath::kMaxAxisSpeedDip);

    // Negative direction is symmetric
    EXPECT_FLOAT_EQ(ViewPanMath::AxisSpeed(-112.0f, 1.0f), -med);
}

TEST(ViewPanMathTests, DpiNormalizationScalesDeadzoneAndPixelVelocityProportionally) {
    float vx1 = 0.0f, vy1 = 0.0f;
    float vx2 = 0.0f, vy2 = 0.0f;

    // 62 DIP at 100% (62px) vs 200% (124px): velocity in physical px/s scales 2x
    ViewPanMath::ComputeVelocity(62.0f, 0.0f, 1.0f, vx1, vy1);
    ViewPanMath::ComputeVelocity(124.0f, 0.0f, 2.0f, vx2, vy2);
    EXPECT_NEAR(vx2, vx1 * 2.0f, 1.0e-2f);

    // 20 physical px at 200% DPI = 10 DIP (inside 12 DIP deadzone) -> zero
    ViewPanMath::ComputeVelocity(20.0f, 0.0f, 2.0f, vx2, vy2);
    EXPECT_FLOAT_EQ(vx2, 0.0f);
}

// ---------------------------------------------------------------------------
// 2. Controller Dual-Mode Lifecycle & Instant Zero-Lag Response
// ---------------------------------------------------------------------------

TEST(ViewPanControllerTests, InactiveControllerProducesNoMotion) {
    ViewPanController ctrl;
    EXPECT_FALSE(ctrl.IsActive());
    float dx = 99.0f, dy = 99.0f;
    EXPECT_FALSE(ctrl.Step(1.0f / 60.0f, dx, dy));
    EXPECT_FLOAT_EQ(dx, 0.0f);
    EXPECT_FLOAT_EQ(dy, 0.0f);
}

TEST(ViewPanControllerTests, HoldDragAndToggleModesTrackStateAndStopInstantlyAtCenter) {
    ViewPanController ctrl;

    ctrl.Begin(POINT{ 100, 100 }, POINT{ 212, 100 }, 1.0f, ViewPanMode::HoldDrag);
    EXPECT_TRUE(ctrl.IsActive());
    EXPECT_FALSE(ctrl.IsToggleMode());
    EXPECT_FLOAT_EQ(ctrl.GetDeadzonePx(), 12.0f);

    float dx = 0.0f, dy = 0.0f;
    ASSERT_TRUE(ctrl.Step(1.0f / 60.0f, dx, dy));
    EXPECT_GT(dx, 5.0f);
    EXPECT_FLOAT_EQ(dy, 0.0f);

    // Returning cursor inside axial deadzone stops velocity immediately with zero overshoot
    ctrl.UpdateCursor(POINT{ 105, 105 });
    EXPECT_FALSE(ctrl.Step(1.0f / 60.0f, dx, dy));
    EXPECT_FLOAT_EQ(ctrl.GetVelocityX(), 0.0f);
    EXPECT_FLOAT_EQ(ctrl.GetVelocityY(), 0.0f);

    ctrl.Stop();
    EXPECT_FALSE(ctrl.IsActive());

    ctrl.Begin(POINT{ 50, 50 }, POINT{ 50, 50 }, 1.5f, ViewPanMode::Toggle);
    EXPECT_TRUE(ctrl.IsActive());
    EXPECT_TRUE(ctrl.IsToggleMode());
    EXPECT_FLOAT_EQ(ctrl.GetDeadzonePx(), 18.0f);
    ctrl.Stop();
    EXPECT_FALSE(ctrl.IsActive());
}

TEST(ViewPanControllerTests, LargeDeltaTimeIsClampedToPreventTeleport) {
    ViewPanController ctrl;
    ctrl.Begin(POINT{ 0, 0 }, POINT{ 112, 0 }, 1.0f, ViewPanMode::HoldDrag);

    float dx = 0.0f, dy = 0.0f;
    ASSERT_TRUE(ctrl.Step(5.0f, dx, dy));
    const float expectedSpeed = ViewPanMath::AxisSpeed(112.0f, 1.0f);
    EXPECT_NEAR(dx, expectedSpeed * 0.1f, 1.0e-2f);
    EXPECT_FLOAT_EQ(dy, 0.0f);
}

TEST(WindowMetricsTests, StripImagesClampAxesIndependentlyWithoutDivZeroOrInflation) {
    const RECT workArea{ 0, 0, 1920, 1080 };

    // 600x40 strip image should keep natural 600px width instead of inflating to screen width
    const auto mStrip = ComputeInitialWindowMetrics(600, 40, 1.0f, workArea, 90.0f, 0.0f);
    EXPECT_EQ(mStrip.width, 600);
    EXPECT_EQ(mStrip.height, 240);

    // Extreme 20000x10 strip image must not truncate height to 0 or divide by zero
    const auto mExtremeH = ComputeInitialWindowMetrics(20000, 10, 1.0f, workArea, 90.0f, 0.0f);
    EXPECT_EQ(mExtremeH.width, 1728);
    EXPECT_EQ(mExtremeH.height, 240);

    // Extreme 10x20000 vertical strip image must clamp width safely to minimum
    const auto mExtremeV = ComputeInitialWindowMetrics(10, 20000, 1.0f, workArea, 90.0f, 0.0f);
    EXPECT_EQ(mExtremeV.width, 320);
    EXPECT_EQ(mExtremeV.height, 972);

    // Upscale guard threshold stays independent of WindowMinSize (600px)
    EXPECT_FALSE(ShouldGuardSmallImageUpscale(500.0f, 500.0f, false, 1.0f));
    EXPECT_TRUE(ShouldGuardSmallImageUpscale(180.0f, 180.0f, false, 1.0f));
    EXPECT_TRUE(ShouldGuardSmallImageUpscale(250.0f, 250.0f, false, 2.0f));
}

TEST(WindowMetricsTests, AutoFitKeepsCentreAwayFromTheExpandedToolbar) {
    const RECT work{-3840, 0, 0, 2068};
    for (const float scale : {0.75f, 0.9f, 1.f, 1.1f, 1.25f, 1.5f, 1.75f, 2.f, 2.25f, 2.5f, 3.f}) {
        SCOPED_TRACE(scale);
        const auto tiny = ComputeInitialWindowMetrics(1, 1, scale, work, 80.f, 0);
        EXPECT_EQ(tiny.width, std::lround(320 * scale));
        EXPECT_EQ(tiny.height, std::lround(240 * scale));
        EXPECT_LT(tiny.height / 2, tiny.height - std::lround(104 * scale));
        EXPECT_EQ(tiny.x + tiny.width / 2, -1920);
        EXPECT_EQ(tiny.y + tiny.height / 2, 1034);
    }
    const auto saved = ComputeInitialWindowMetrics(100, 75, 2.f, work, 80.f, 304);
    EXPECT_EQ(saved.width, 640);
    EXPECT_EQ(saved.height, 480);
    const auto larger = ComputeInitialWindowMetrics(64, 48, 2.f, work, 80.f, 775);
    EXPECT_EQ(larger.width, 775);
    EXPECT_EQ(larger.height, 775);
    const auto limited = ComputeInitialWindowMetrics(80, 80, 2.f, {0, 0, 1280, 800}, 50.f, 0);
    EXPECT_EQ(limited.width, 640);
    EXPECT_EQ(limited.height, 400);
    const auto normal = ComputeInitialWindowMetrics(1365, 712, 2.f, work, 80.f, 304);
    EXPECT_EQ(normal.width, 1365);
    EXPECT_EQ(normal.height, 712);
}

TEST(WindowMetricsTests, AutoFitPadsSmallBitmapsWithoutEnlargingThem) {
    EXPECT_TRUE(ShouldGuardSmallImageUpscale(398, 325, false, 2.f));
    EXPECT_TRUE(ShouldGuardSmallImageUpscale(635, 250, false, 2.f));
    EXPECT_TRUE(ShouldGuardSmallImageUpscale(185, 195, false, .75f));
    EXPECT_FALSE(ShouldGuardSmallImageUpscale(398, 325, true, 2.f));
    EXPECT_FALSE(ShouldGuardSmallImageUpscale(701, 480, false, 2.f));
    EXPECT_FALSE(ShouldGuardSmallImageUpscale(360, 950, false, 2.f));
}
