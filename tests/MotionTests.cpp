#include "pch.h"
#include <gtest/gtest.h>
#include "Motion.h"
#include "WindowMotion.h"
#include "ToolbarMotion.h"
#include "ThumbnailSchedule.h"
#include "GridBackdrop.h"

using namespace QuickView::Motion;

namespace {
constexpr RECT kWork{-2160, -347, 0, 3401};
constexpr RECT kPhoto{-1960, 10, -40, 1210};
constexpr POINT kWheel{-600, 440};
}

TEST(WheelResizeTests, NewCentreIsTheWheelPointRatherThanItsOldFraction) {
    const auto tiny = CenterAtWheel(kWheel, 346, 304, kWork);
    EXPECT_EQ(tiny.left, -773);
    EXPECT_EQ(tiny.top, 288);
    const auto large = CenterAtWheel(kWheel, 1101, 803, kWork);
    EXPECT_EQ(large.left + 1101 / 2, kWheel.x);
    EXPECT_EQ(large.top + 803 / 2, kWheel.y);
    EXPECT_EQ(large.right - large.left, 1101);
    EXPECT_EQ(large.bottom - large.top, 803);
}

TEST(WheelResizeTests, ClampsToWorkAreaWithoutClippingOrLosingTheCursor) {
    for (const POINT pt : {POINT{-2160, -347}, POINT{-1, 3400}, POINT{-1300, 3400}, POINT{-1, 0}}) {
        const auto r = CenterAtWheel(pt, 880, 620, kWork);
        EXPECT_TRUE(PtInRect(&r, pt));
        EXPECT_GE(r.left, kWork.left);
        EXPECT_GE(r.top, kWork.top);
        EXPECT_LE(r.right, kWork.right);
        EXPECT_LE(r.bottom, kWork.bottom);
        EXPECT_EQ(r.right - r.left, 880);
        EXPECT_EQ(r.bottom - r.top, 620);
    }
    const auto oversized = CenterAtWheel(kWheel, 10000, 10000, kWork);
    EXPECT_TRUE(EqualRect(&oversized, &kWork));
}

TEST(WheelResizeTests, HighRefreshTracksTheSamePathWithoutOvershootOrCursorEscape) {
    const auto tiny = CenterAtWheel(kWheel, 346, 304, kWork);
    const auto large = CenterAtWheel(kWheel, 1920, 1200, kWork);
    for (const double hz : {59.94, 60., 120., 144., 160., 165., 240., 360.}) {
        SCOPED_TRACE(hz);
        WheelResize motion;
        RECT previous = kPhoto;
        for (const RECT goal : {tiny, large}) {
            motion.Begin(kWheel);
            constexpr double start = 123456.0;
            ASSERT_TRUE(motion.Fit(previous, goal.right - goal.left, goal.bottom - goal.top, kWork, true, start));
            int i = 0;
            while (motion.Active() && i < 100) {
                const auto r = motion.Advance(start + ++i / hz);
                const auto between = [](LONG a, LONG b, LONG x) {
                    return x >= (std::min)(a, b) && x <= (std::max)(a, b);
                };
                EXPECT_TRUE(between(previous.left, goal.left, r.left));
                EXPECT_TRUE(between(previous.top, goal.top, r.top));
                EXPECT_TRUE(between(previous.right, goal.right, r.right));
                EXPECT_TRUE(between(previous.bottom, goal.bottom, r.bottom));
                EXPECT_TRUE(PtInRect(&r, kWheel));
                previous = r;
            }
            EXPECT_FALSE(motion.Active());
            EXPECT_TRUE(EqualRect(&previous, &goal));
            EXPECT_GE(i / hz, 0.20);
            EXPECT_LE(i / hz, 0.225 + 1.0 / hz);
        }
    }
}

TEST(WheelResizeTests, UpgradeDoesNotRestartAndDroppedFramesCatchUp) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 346, 304, kWork, true, 0));
    const auto mid = motion.Advance(0.145);
    ASSERT_TRUE(motion.Fit(mid, 346, 304, kWork, true, 0.15));
    const auto last = motion.Advance(0.225);
    EXPECT_FALSE(motion.Active());
    const auto target = CenterAtWheel(kWheel, 346, 304, kWork);
    EXPECT_TRUE(EqualRect(&last, &target));
}

TEST(WheelResizeTests, FullImageStillFinishesCentringAfterSizeRoundsToTarget) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 1919, 1200, kWork, true, 0));
    const auto goal = motion.Target();
    RECT almost = goal;
    OffsetRect(&almost, -17, 6);
    ASSERT_TRUE(motion.Fit(almost, 1919, 1200, kWork, true, 0.08));
    const auto last = motion.Advance(0.23);
    EXPECT_TRUE(EqualRect(&last, &goal));
}

TEST(WheelResizeTests, RapidIdenticalTargetsKeepTimeButSlowDecodesStartWhereWeStopped) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 346, 304, kWork, true, 0));
    auto current = motion.Advance(0.085);
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(current, 346, 304, kWork, true, 0.088));
    current = motion.Advance(0.211);
    EXPECT_FALSE(motion.Active());
    EXPECT_TRUE(EqualRect(&current, &motion.Target()));

    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(current, 1750, 1080, kWork, true, 1));
    current = motion.Advance(1.085);
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(current, 1920, 1200, kWork, true, 1.85));
    const auto resumed = motion.Advance(1.85);
    EXPECT_TRUE(EqualRect(&current, &resumed));
}

TEST(WheelResizeTests, ReversesFromTheLastDisplayedEdgesAndUsesNewestEvent) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 346, 304, kWork, true, 0));
    const auto mid = motion.Advance(0.10);
    POINT newer{-750, 530};
    motion.Begin(newer);
    newer.x = 100; // Pointer moves again before decode completes.
    EXPECT_FALSE(motion.Active());
    ASSERT_TRUE(motion.Fit(mid, 1200, 900, kWork, true, 1.0));
    const auto first = motion.Advance(1);
    EXPECT_TRUE(EqualRect(&first, &mid));
    const auto finish = motion.Advance(5);
    EXPECT_EQ(finish.left, -1350);
    EXPECT_EQ(finish.top, 80);
    EXPECT_FALSE(motion.Active());
}

TEST(WheelResizeTests, NoMovementForEqualSizesAndNoAnimationStillCentres) {
    WheelResize motion;
    motion.Begin(kWheel);
    EXPECT_FALSE(motion.Fit(kPhoto, 1920, 1200, kWork, true, 1));
    EXPECT_TRUE(EqualRect(&motion.Target(), &kPhoto));
    EXPECT_FALSE(motion.Fit(kPhoto, 346, 304, kWork, false, 2));
    const auto target = CenterAtWheel(kWheel, 346, 304, kWork);
    EXPECT_TRUE(EqualRect(&target, &motion.Target()));
    EXPECT_FALSE(motion.Active());
}

TEST(WheelResizeTests, NoHoverFromWindowMotionUntilThePointerActuallyMoves) {
    WheelResize motion;
    const POINT nearBottom{-625, 3309};
    const RECT photo{-1960, 2201, -40, 3401};
    motion.Begin(nearBottom);
    EXPECT_FALSE(motion.HoldingHover());
    ASSERT_TRUE(motion.Fit(photo, 640, 480, kWork, true, 1));
    EXPECT_TRUE(motion.SuppressHoverAt({-610, 3250}, 2.f));
    const auto tiny = motion.Advance(1.3);
    // Clamping leaves the stationary pointer 92 pixels from the bottom.
    EXPECT_EQ(tiny.bottom - nearBottom.y, 92);
    EXPECT_TRUE(motion.SuppressHoverAt(nearBottom, 2.f));
    EXPECT_TRUE(motion.SuppressHoverAt({-623, 3308}, 2.f));
    motion.Begin(nearBottom);
    EXPECT_FALSE(motion.Fit(tiny, 640, 480, kWork, true, 2));
    EXPECT_TRUE(motion.SuppressHoverAt(nearBottom, 2.f));
    EXPECT_FALSE(motion.SuppressHoverAt({-615, 3309}, 2.f));
    EXPECT_FALSE(motion.SuppressHoverAt(nearBottom, 2.f));
}

TEST(WheelResizeTests, SmallToSmallWheelJitterUsesTheLastActualResize) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 640, 480, kWork, true, 1));
    const auto current = motion.Advance(1.3);
    for (LONG offset = 1; offset <= 5; ++offset) {
        const POINT shifted{kWheel.x + offset, kWheel.y};
        motion.Begin(shifted);
        EXPECT_FALSE(motion.Fit(current, 640, 480, kWork, true, 2 + offset));
        EXPECT_TRUE(EqualRect(&current, &motion.Target()));
        EXPECT_EQ(motion.SuppressHoverAt(shifted, 2.f), offset <= 4);
    }
    EXPECT_FALSE(motion.SuppressHoverAt(kWheel, 2.f));
}

TEST(WheelResizeTests, DisabledMotionAlsoGuardsHoverAndManualActionsReleaseIt) {
    WheelResize motion;
    motion.Begin(kWheel);
    EXPECT_FALSE(motion.Fit(kPhoto, 640, 480, kWork, false, 1));
    EXPECT_TRUE(motion.SuppressHoverAt(kWheel, 2.f));
    motion.Interrupt();
    EXPECT_FALSE(motion.SuppressHoverAt(kWheel, 2.f));
    motion.Begin(kWheel);
    EXPECT_FALSE(motion.Fit(kPhoto, 1920, 1200, kWork, true, 2));
    EXPECT_FALSE(motion.SuppressHoverAt(kWheel, 2.f));
    ASSERT_TRUE(motion.Fit(kPhoto, 320, 240, kWork, true, 2));
    motion.Begin(std::nullopt);
    EXPECT_FALSE(motion.SuppressHoverAt(kWheel, 2.f));
}

TEST(WheelResizeTests, UserTakeoverRejectsLateFullImageButNotTheNextNavigation) {
    WheelResize motion;
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(kPhoto, 346, 304, kWork, true, 1));
    const auto mid = motion.Advance(1.06);
    motion.Interrupt();
    EXPECT_TRUE(motion.Interrupted());
    EXPECT_FALSE(motion.Active());
    EXPECT_FALSE(motion.Fit(mid, 660, 500, kWork, true, 1.09));
    motion.Begin(std::nullopt);
    EXPECT_FALSE(motion.Interrupted());
    EXPECT_FALSE(motion.Anchor());
    motion.Begin(kWheel);
    ASSERT_TRUE(motion.Fit(mid, 660, 500, kWork, true, 1.12));
}

TEST(MotionTests, ThumbnailArrivingAfterAMissFadesButCacheHitsAreImmediate) {
    PreviewContent content;
    EXPECT_EQ(content.Observe(3, true, true, 1.0), 1.f);
    EXPECT_FALSE(content.Active());
    EXPECT_EQ(content.Observe(4, false, true, 1.1), 0.f);
    EXPECT_FALSE(content.Active());
    EXPECT_EQ(content.Observe(4, true, true, 1.2), 0.f);
    EXPECT_TRUE(content.Active());
    float previous = 0;
    // The 145 ms dissolve lands on refresh 24 at 165 Hz. Refresh 25
    // must be quiet, including when the cached bitmap is observed again.
    for (int i = 1; i <= std::ceil(.145 * 165.); ++i) {
        const double now = 1.2 + i / 165.;
        EXPECT_TRUE(content.Advance(now));
        const float alpha = content.Observe(4, true, true, now);
        EXPECT_GT(alpha, previous);
        previous = alpha;
    }
    EXPECT_FALSE(content.Active());
    EXPECT_EQ(previous, 1.f);
    EXPECT_FALSE(content.Advance(1.2 + 25 / 165.));
    EXPECT_EQ(content.Observe(4, true, true, 2), 1.f);
}

TEST(MotionTests, ImageFadeNeverFollowsThePointerToAnotherPhoto) {
    PreviewContent content;
    content.Observe(2, false, true, 1);
    content.Observe(2, true, true, 2);
    content.Advance(2.05);
    EXPECT_TRUE(content.Active());
    EXPECT_EQ(content.Observe(3, true, true, 2.06), 1.f);
    EXPECT_FALSE(content.Active());
    EXPECT_EQ(content.Observe(5, false, true, 3), 0.f);
    EXPECT_EQ(content.Observe(5, true, false, 3.1), 1.f);
    EXPECT_FALSE(content.Active());
}

TEST(MotionTests, ToolbarSpringHasAQuietStartAndAnExactEndAtEveryRefreshRate) {
    for (int hz : {60, 90, 120, 144, 160, 165, 240, 360}) {
        ToolbarSpring spring;
        for (bool reveal : {true, false}) {
            const double seconds = reveal ? ToolbarSpring::Reveal : ToolbarSpring::Dismiss;
            const double start = reveal ? 1000. : 1001.;
            spring.Set(reveal, start, seconds);
            int frames = 0;
            while (spring.Active() && frames < hz) {
                const float before = spring.Value();
                double t = double(++frames) / hz;
                spring.Set(reveal, start + t, seconds);
                spring.Advance(start + t);
                if (reveal) EXPECT_GE(spring.Value(), before);
                else EXPECT_LE(spring.Value(), before);
                const float progress = reveal ? spring.Value() : 1 - spring.Value();
                if (frames == 1) EXPECT_LT(progress, .025f);
                if (t < .080) EXPECT_LT(progress, .35f);
                if (t >= .175) EXPECT_GT(progress, .59f);
            }
            EXPECT_EQ(frames, int(std::ceil(seconds * hz)));
            EXPECT_EQ(spring.Value(), reveal ? 1 : 0);
            EXPECT_FALSE(spring.Advance(start + 5));
        }
    }
}

TEST(MotionTests, ToolbarChangesDirectionWithoutJumpingInValueOrSpeed) {
    ToolbarSpring spring;
    spring.Set(true, 0, ToolbarSpring::Reveal);
    constexpr double dt = .00005;
    for (double time : {.08, .14, .22, .44, .75}) {
        const bool next = !spring.Target();
        spring.Advance(time - dt);
        const float a = spring.Value();
        spring.Advance(time);
        const float b = spring.Value();
        spring.Set(next, time, next ? ToolbarSpring::Reveal : ToolbarSpring::Dismiss);
        EXPECT_FLOAT_EQ(spring.Value(), b);
        spring.Advance(time + dt);
        EXPECT_NEAR((b-a) / dt, (spring.Value()-b) / dt, .02);
    }
    spring.Advance(1.8);
    EXPECT_FALSE(spring.Active());
    EXPECT_EQ(spring.Value(), 0.f);
}

TEST(MotionTests, ToolbarMotionHandlesCancelledInputAndTurningAnimationsOff) {
    ToolbarSpring spring;
    spring.Set(true, 10, ToolbarSpring::Reveal);
    spring.Set(false, 10, ToolbarSpring::Dismiss);
    EXPECT_FALSE(spring.Active());
    spring.Set(true, 12, ToolbarSpring::Reveal);
    spring.Advance(12.11);
    spring.Set(true, 12.11, 0);
    EXPECT_EQ(spring.Value(), 1.f);
    EXPECT_FALSE(spring.Active());
    spring.Set(false, 20, 0);
    EXPECT_EQ(spring.Value(), 0.f);
    EXPECT_FALSE(spring.Active());
}

TEST(MotionTests, RefreshPeriodPreservesFractionalRatesAndHasNo165HzCap) {
    EXPECT_NEAR(Interval(60000.0 / 1001.0), 1001.0 / 60000.0, 1e-12);
    EXPECT_NEAR(Interval(165) * 1000, 6.060606, 1e-6);
    EXPECT_NEAR(Interval(360) * 1000, 2.777778, 1e-6);
    EXPECT_DOUBLE_EQ(Interval(0), Interval(60));
    EXPECT_DOUBLE_EQ(Interval(1), Interval(60));
}

TEST(MotionTests, FallbackSkipsMissedRefreshesAndKeepsItsPhase) {
    const double step = Interval(165);
    EXPECT_DOUBLE_EQ(NextDeadline(5, 4.99, step), 5);
    EXPECT_DOUBLE_EQ(NextDeadline(5, 5, step), 5 + step);
    EXPECT_NEAR(NextDeadline(5, 5 + step * 12.5, step), 5 + step * 13, 1e-10);
    for (int i = 0; i <= 48; ++i) {
        const double exact = 876543.0 + i * step;
        EXPECT_GT(NextDeadline(876543.0, exact, step), exact);
    }
    double due = 1.0;
    for (int i = 0; i < 1650; ++i) due = NextDeadline(due, due + 0.0003, step);
    EXPECT_NEAR(due, 11.0, 1e-9);
}

TEST(MotionTests, GridCacheTracksViewportAndGlassChangesAndLimitsAllocation) {
    using QuickView::Gallery::GridBackdrop;
    EXPECT_TRUE(GridBackdrop::Fits(3840, 2160));
    EXPECT_TRUE(GridBackdrop::Fits(2160, 3840));
    EXPECT_FALSE(GridBackdrop::Fits(7680, 4320));
    EXPECT_FALSE(GridBackdrop::Fits(1920, 0));
    EXPECT_FALSE(GridBackdrop::Fits(1800.5f, 900));
    QuickView::UI::GeekGlass::GeekGlassConfig glass;
    glass.panelBounds = D2D1::RectF(0, 0, 1920, 1080);
    const auto original = GridBackdrop::Describe(glass, true);
    EXPECT_EQ(original, GridBackdrop::Describe(glass, true));
    EXPECT_NE(original, GridBackdrop::Describe(glass, false));
    auto variant = glass;
    variant.backgroundTransform._31 += 1;
    EXPECT_NE(original, GridBackdrop::Describe(variant, true));
    variant = glass;
    variant.customTintColor.b += 0.1f;
    EXPECT_NE(original, GridBackdrop::Describe(variant, true));
    variant = glass;
    variant.theme = QuickView::UI::GeekGlass::ThemeMode::Light;
    EXPECT_NE(original, GridBackdrop::Describe(variant, true));
    variant = glass;
    variant.panelBounds.right += 1;
    EXPECT_NE(original, GridBackdrop::Describe(variant, true));
}

TEST(MotionTests, HudCountsEveryTickWithoutRedrawingCountersEveryTick) {
    for (int hz : {60, 120, 160, 165, 240}) {
        Cadence stats;
        int redraw = 0;
        for (int n = 0; n <= hz; ++n) redraw += stats.Sample(100.0 + static_cast<double>(n) / hz);
        EXPECT_GE(redraw, 9);
        EXPECT_LE(redraw, 12);
        EXPECT_NEAR(stats.Rate(), hz, 0.001);
        EXPECT_NEAR(stats.MaxMs(), 1000.0 / hz, 0.001);
    }
}

TEST(MotionTests, HudIncludesSlowFramesAndResetsBetweenMonitors) {
    Cadence stats;
    for (int i = 0; i <= 80; ++i) stats.Sample(10 + i / 160.0);
    EXPECT_FLOAT_EQ(stats.Rate(), 160);
    EXPECT_FLOAT_EQ(stats.MaxMs(), 6.25f);
    stats = {};
    stats.Sample(20);
    stats.Sample(20.25);
    for (int i = 1; i <= 15; ++i) stats.Sample(20.25 + i / 60.0);
    EXPECT_FLOAT_EQ(stats.Rate(), 32);
    EXPECT_FLOAT_EQ(stats.MaxMs(), 250);
}

TEST(MotionTests, SameWallClockDurationAndEndPointAcrossDisplays) {
    constexpr double start = 800000.0;
    for (const double hz : {59.94, 60., 90., 120., 144., 160., 165., 240., 360.}) {
        SCOPED_TRACE(hz);
        Tween scale;
        scale.Start(1.0f, 1.1f, start, 0.125);
        float value = 1;
        int frames = 0;
        while (scale.Active() && frames < 100) {
            const float previous = value;
            value = scale.Advance(start + ++frames / hz);
            EXPECT_GE(value, previous);
            EXPECT_LE(value, 1.1f);
        }
        EXPECT_FLOAT_EQ(value, 1.1f);
        EXPECT_EQ(frames, static_cast<int>(std::ceil(0.125 * hz)));
        EXPECT_FLOAT_EQ(scale.Progress(), 1.0f);
        if (hz == 165.0) EXPECT_EQ(frames, 21);
    }
}

TEST(MotionTests, CompositorOpacityMatchesUiTimeIncludingMidFadeReversal) {
    Tween fade;
    auto check = [&](int frames) {
        const auto c = fade.Coefficients();
        float value = c.constant;
        for (int i = 0; i <= frames; ++i) {
            const double seconds = (std::min)(c.duration, i / 165.0);
            const double opacity = c.constant + seconds * (c.linear + seconds * (c.quadratic + seconds * c.cubic));
            value = fade.Advance(c.start + seconds);
            EXPECT_NEAR(opacity, value, 1e-5);
        }
        return value;
    };
    fade.Start(0, 1, 100, 0.16);
    const float partial = check(10);
    fade.Start(partial, 0, 100.063, 0.14);
    EXPECT_FLOAT_EQ(check(24), 0);
    fade.Start(0, 1, 105, 0.16);
    EXPECT_FLOAT_EQ(check(27), 1);
}

TEST(MotionTests, CoalescedInputStillAdvancesAndReversesWithoutOvershoot) {
    Tween scale;
    scale.Start(1, 1.1f, 0, 0.125);
    for (int i = 1; i <= 6; ++i) scale.Start(1, 1.1f + 0.01f * i, i * 0.001, 0.125);
    float value = scale.Advance(1.0 / 165.0);
    EXPECT_GT(value, 1.005f);
    scale.Start(value, 0.8f, 0.007, 0.125);
    for (int i = 2; i < 24; ++i) {
        const float prev = value;
        value = scale.Advance(i / 165.0);
        EXPECT_LE(value, prev);
        EXPECT_GE(value, 0.8f);
    }
    EXPECT_FLOAT_EQ(value, 0.8f);
    EXPECT_FALSE(scale.Active());
}

TEST(MotionTests, ScrollAccumulatesFractionalNotchesAndRespectsEdges) {
    Tween wheel;
    float x = 0;
    for (int i = 0; i < 8; ++i) ScrollBy(wheel, x, 7.5f, 0, 100, true, 0.001 * i);
    EXPECT_FLOAT_EQ(x, 0);
    EXPECT_FLOAT_EQ(wheel.Goal(), 60);
    x = wheel.Advance(0.04);
    EXPECT_GT(x, 0);
    EXPECT_LT(x, 60);
    ScrollBy(wheel, x, 120, 0, 100, true, 0.04);
    EXPECT_FLOAT_EQ(wheel.Goal(), 100);
    ScrollBy(wheel, x, -120, 0, 100, false, 0.05);
    EXPECT_FLOAT_EQ(x, 0);
    EXPECT_FALSE(wheel.Active());
}

TEST(MotionTests, FlingDistanceDoesNotDependOnFrameCount) {
    auto flick = [](int hz) {
        float v = 1800, x = 0;
        for (int i = 0; i < hz; ++i) x += IntegrateFling(v, 0.85f, 1.0f / hz);
        return x;
    };
    EXPECT_NEAR(flick(60), flick(165), 0.001f);
    EXPECT_NEAR(flick(60), flick(240), 0.001f);
}

TEST(MotionTests, SkippedFramesAndPauseReachExactSameValue) {
    Tween a, b;
    a.Start(500, 0, 10, 0.15);
    b.Start(500, 0, 10, 0.15);
    for (int i = 1; i < 10; ++i) a.Advance(10 + i / 165.0);
    EXPECT_FLOAT_EQ(a.Advance(10.081), b.Advance(10.081));
    EXPECT_FLOAT_EQ(a.Advance(90), 0);
    EXPECT_FALSE(a.Active());
}

TEST(MotionTests, MorphAndHitTestNeverCullAnIntersectingThumbnail) {
    using QuickView::Gallery::IntersectingRows;
    constexpr int total = 1571;
    for (const int columns : {1, 7, 11, 24}) {
        for (const float grid : {0.f, 0.001f, 0.3f, 0.61f, 0.999f, 1.f}) {
            for (const int anchor : {0, 903, total - 1}) {
                auto rect = [=](int i) {
                    const float x = std::lerp(50.f + (i - anchor) * 150.f, 15.f + (i % columns) * 170.f, grid);
                    const float y = std::lerp(16.f, 40.f + (i / columns - anchor / columns) * 170.f, grid);
                    return D2D1_RECT_F{x, y, x + 140.f, y + 140.f};
                };
                const auto visible = IntersectingRows(total, columns, 0, 0, 1920, 1080, rect);
                ASSERT_GE(visible.begin, 0);
                ASSERT_LE(visible.end, total);
                for (int i = 0; i < total; ++i) {
                    const auto r = rect(i);
                    if (r.right < 0 || r.bottom < 0 || r.left > 1920 || r.top > 1080) continue;
                    ASSERT_GE(i, visible.begin);
                    ASSERT_LT(i, visible.end);
                    const auto hit = IntersectingRows(total, columns, r.left, r.top, r.left, r.top, rect);
                    ASSERT_GE(i, hit.begin);
                    ASSERT_LT(i, hit.end);
                }
            }
        }
    }
}

TEST(MotionTests, LargeDirectoryMorphBoundsTheWorkToVisibleRows) {
    int visits = 0;
    auto rect = [&](int i) {
        ++visits;
        const float x = 0.5f * ((i - 500000) * 100.f + i % 16 * 100.f);
        const float y = 0.5f * (i / 16 - 31250) * 100.f;
        return D2D1_RECT_F{x, y, x + 90, y + 90};
    };
    const auto visible = QuickView::Gallery::IntersectingRows(1000000, 16, 0, 0, 3840, 2160, rect);
    EXPECT_LT(visits, 40);
    EXPECT_LT(visible.end - visible.begin, 128);
    EXPECT_LE(visible.begin, 500000);
    EXPECT_GT(visible.end, 500000);
}
