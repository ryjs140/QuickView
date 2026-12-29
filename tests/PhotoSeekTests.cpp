#include "pch.h"
#include "gtest/gtest.h"
#include "PhotoSeek.h"
#include "ToolbarMotion.h"
#include "RailMaterial.h"
#include "ToolbarStyle.h"
#include "ThumbnailSchedule.h"
#include <limits>

TEST(PhotoSeek, BoundsAndInvalidRanges) {
    EXPECT_EQ(PhotoSeek::IndexAt(42, 20, 420, 0), -1);
    EXPECT_EQ(PhotoSeek::IndexAt(42, 20, 420, 1), -1);
    EXPECT_EQ(PhotoSeek::IndexAt(42, 20, 20, 5), -1);
    EXPECT_EQ(PhotoSeek::IndexAt(-500, 20, 420, 10000), 0);
    EXPECT_EQ(PhotoSeek::IndexAt(900, 20, 420, 10000), 9999);
    EXPECT_EQ(PhotoSeek::IndexAt(220, 20, 420, 10000), 5000);
    EXPECT_EQ(PhotoSeek::IndexAt(220, 20, 420, 10001), 5000);
}

TEST(PhotoSeek, LargeFolder) {
    for (int i = 0; i < 10000; ++i) {
        const float x = PhotoSeek::Position(i, 32.5f, 632.5f, 10000);
        EXPECT_EQ(PhotoSeek::IndexAt(x, 32.5f, 632.5f, 10000), i);
    }
    int last = -1;
    for (int x = 20; x <= 420; ++x) {
        const int target = PhotoSeek::IndexAt(static_cast<float>(x), 20, 420, 10000);
        EXPECT_GE(target, last);
        last = target;
    }
    EXPECT_EQ(last, 9999);
}

TEST(PhotoSeek, HoverPaddingDoesNotReachTheCentreOfCompactWindows) {
    for (float s : {.75f, .9f, 1.f, 1.1f, 1.25f, 1.5f, 1.75f, 2.f, 2.25f, 2.5f, 3.f}) {
        SCOPED_TRACE(s);
        for (float height : {130.f, 152.f, 160.f, 200.f, 240.f, 650.f}) {
            const float h = std::round(height * s);
            const float room = std::clamp((h / s - 152.f) / 96.f, 0.f, 1.f);
            const float preferred = std::round(h - std::lerp(68.f, 108.f, room) * s);
            const float bar = (std::max)(preferred, PhotoSeek::MinRailTop(h, s));
            const auto dot = PhotoSeek::RailAt(bar, s, true);
            EXPECT_GE(dot.centerY - dot.radius + .001f, h * .5f + 6.f * s);
            EXPECT_LE(bar + std::lerp(44.f, 60.f, room) * s, h - 8.f * s);
            if (height >= 200.f) EXPECT_EQ(bar, preferred);
            for (bool expanded : {false, true}) {
                const float top = PhotoSeek::HoverTop(bar, h, s, expanded);
                EXPECT_GT(top, std::round(h * .5f));
                EXPECT_LE(top, dot.centerY - dot.radius - dot.rim * .5f);
                if (height >= 300.f)
                    EXPECT_FLOAT_EQ(top, bar - (expanded ? 36.f : PhotoSeek::HitAbove) * s);
            }
        }
    }
}

TEST(PhotoSeek, HoverMatchesStationaryThumb) {
    EXPECT_EQ(PhotoSeek::HoverIndex(157, 20, 374, 10000, 3861, 5), 3861);
    EXPECT_EQ(PhotoSeek::HoverIndex(197, 20, 374, 10000, 3861, 5), 5000);
    EXPECT_EQ(PhotoSeek::HoverIndex(197, 20, 374, 1, 0, 5), -1);
}

TEST(PhotoSeek, PreviewStaysInsideWindow) {
    EXPECT_FLOAT_EQ(PhotoSeek::LayoutPreview(20, 640, 400, 1, 100).centerX, 84);
    EXPECT_FLOAT_EQ(PhotoSeek::LayoutPreview(320, 640, 400, 1, 100).centerX, 320);
    EXPECT_FLOAT_EQ(PhotoSeek::LayoutPreview(630, 640, 400, 1, 100).centerX, 556);
    EXPECT_FLOAT_EQ(PhotoSeek::LayoutPreview(10, 640, 400, 2, 100).centerX, 168);
}

TEST(PhotoSeek, PreviewReservesRoundedPhotoAndExternalBadgeBeforeDecode) {
    const auto f = PhotoSeek::LayoutPreview(300, 800, 400, 1, 100);
    EXPECT_FLOAT_EQ(2 * f.halfWidth, 160);
    EXPECT_FLOAT_EQ(f.bottom - f.top, f.imageHeight + 2 * PhotoSeek::GlassInset);
    EXPECT_FLOAT_EQ(f.imageWidth, 153);
    EXPECT_FLOAT_EQ(f.imageHeight, f.imageWidth * 10 / 16);
    EXPECT_FLOAT_EQ(f.imageCenterY - f.imageHeight / 2, f.top + PhotoSeek::GlassInset);
    EXPECT_FLOAT_EQ(f.imageCenterY + f.imageHeight / 2, f.bottom - PhotoSeek::GlassInset);
    EXPECT_FLOAT_EQ(f.badgeTop + PhotoSeek::BadgeHeight + PhotoSeek::BadgeGap, f.top);
}

TEST(PhotoSeek, PeacockLosesOnlyTheExtraGlassAtTwoHundredPercentDpi) {
    const auto ref = PhotoSeek::LayoutPreview(385, 1221, 395, 2, 100, 240, 3840, 2400);
    const auto f = PhotoSeek::LayoutPreview(385, 1221, 395, 2, 100, 240, 100, 75);
    EXPECT_FLOAT_EQ(f.imageHeight, 191.25f);
    EXPECT_FLOAT_EQ(f.imageWidth, 255.f);
    EXPECT_FLOAT_EQ(f.halfWidth * 2, 269.f);
    EXPECT_FLOAT_EQ(f.halfWidth - f.imageWidth / 2, 7.f);
    EXPECT_FLOAT_EQ((f.bottom - f.top - f.imageHeight) / 2, 7.f);
    EXPECT_FLOAT_EQ(f.imageRadius, 17.f);
    EXPECT_FLOAT_EQ(f.centerX, 385);
    EXPECT_FLOAT_EQ(f.top, ref.top);
    EXPECT_FLOAT_EQ(f.badgeTop, ref.badgeTop);
    EXPECT_FLOAT_EQ(f.bottom, ref.bottom);
    EXPECT_FLOAT_EQ(f.bitmapScale * 100, f.imageWidth);
    EXPECT_FLOAT_EQ(f.bitmapScale * 75, f.imageHeight);
}

TEST(PhotoSeek, PortraitSquareAndLandscapeKeepOneHeightAndConcentricCorners) {
    for (float s : {.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f}) {
        for (float percent : {75.f, 100.f, 135.f, 200.f}) {
            const auto ref = PhotoSeek::LayoutPreview(500*s, 1000*s, 450*s, s, percent);
            for (float w : {1.f, 9.f, 16.f, 21.f, 32.f, 48.f}) {
                const auto f = PhotoSeek::LayoutPreview(500*s, 1000*s, 450*s, s, percent, 120*s, w, 16.f);
                EXPECT_FLOAT_EQ(f.imageHeight, ref.imageHeight);
                EXPECT_FLOAT_EQ(f.imageWidth, f.imageHeight * w / 16.f);
                EXPECT_FLOAT_EQ(f.badgeTop, ref.badgeTop);
                EXPECT_FLOAT_EQ(f.centerX, 500*s);
                EXPECT_NEAR(2*f.halfWidth - f.imageWidth, 7*s, .001f);
                EXPECT_NEAR(f.bottom - f.top - f.imageHeight, 7*s, .001f);
                EXPECT_LE(f.imageRadius, .25f * (std::min)(f.imageWidth, f.imageHeight));
                EXPECT_LE(f.imageRadius + PhotoSeek::GlassInset*s, PhotoSeek::GlassRadius*s);
            }
        }
    }
}

TEST(PhotoSeek, WidePreviewShrinksUniformlyAtTheWindowLimitAndTracksEdges) {
    for (float w : {174.f, 320.f, 800.f}) {
        for (float bottom : {71.f, 120.f, 480.f}) {
            for (float x : {0.f, w*.5f, w}) {
                for (float aspect : {.08f, 1.f, 3.4f, 20.f}) {
                    const auto f = PhotoSeek::LayoutPreview(x, w, bottom, 1, 200, 120, aspect*1000, 1000);
                    EXPECT_GT(f.imageHeight, 0);
                    EXPECT_GT(f.bitmapScale, 0);
                    EXPECT_NEAR(f.imageWidth, f.imageHeight*aspect, .001f);
                    EXPECT_NEAR(f.imageWidth, f.bitmapScale*aspect*1000, .001f);
                    EXPECT_GE(f.centerX - f.halfWidth, 3.999f);
                    EXPECT_LE(f.centerX + f.halfWidth, f.usableWidth - 3.999f);
                    EXPECT_GE(f.badgeTop, 3.999f);
                    EXPECT_TRUE(f.badgeTop >= 39.999f || f.usableWidth <= w - 120);
                    EXPECT_NEAR(f.halfWidth - f.imageWidth/2, PhotoSeek::GlassInset, .001f);
                }
            }
        }
    }
    const auto wide = PhotoSeek::LayoutPreview(250, 320, 360, 1, 100, 0, 2000, 100);
    EXPECT_NEAR(wide.imageWidth, 305, .001f);
    EXPECT_NEAR(wide.imageHeight, 15.25f, .001f);
    EXPECT_NEAR(wide.centerX, 160, .001f);
}

TEST(PhotoSeek, UnavailableImageKeepsFiniteLabelBoundsWithoutBitmapTransform) {
    for (float dimension : {0.f, -1.f, std::numeric_limits<float>::quiet_NaN(),
                            std::numeric_limits<float>::infinity()}) {
        for (bool portrait : {true, false}) {
            const auto f = PhotoSeek::LayoutPreview(180, 450, 400, 1, 100, 0,
                                                   portrait ? dimension : 100, portrait ? 100 : dimension);
            EXPECT_EQ(f.bitmapScale, 0);
            EXPECT_FLOAT_EQ(f.centerX, 180);
            EXPECT_TRUE(std::isfinite(f.badgeTop));
            EXPECT_FLOAT_EQ(f.imageHeight, PhotoSeek::PreferredImageHeight(1, 100));
        }
    }
}

TEST(PhotoSeek, ReferencePreviewSizeStableWhileScrubbingAtDifferentScales) {
    for (float s : {0.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f}) {
        for (float percent : {75.f, 100.f, 135.f, 200.f}) {
            const auto ref = PhotoSeek::LayoutPreview(0, 800*s, 500*s, s, percent);
            EXPECT_FLOAT_EQ(2 * ref.halfWidth, 160 * s * percent / 100);
            for (float x : {0.f, 0.03f, 0.5f, 0.91f, 1.f}) {
                const auto f = PhotoSeek::LayoutPreview(x * 800*s, 800*s, 500*s, s, percent);
                EXPECT_FLOAT_EQ(f.halfWidth, ref.halfWidth);
                EXPECT_FLOAT_EQ(f.top, ref.top);
                EXPECT_FLOAT_EQ(f.badgeTop, ref.badgeTop);
                EXPECT_GE(f.badgeTop, 4*s);
                EXPECT_GE(f.centerX - f.halfWidth, 4*s);
                EXPECT_LE(f.centerX + f.halfWidth, 796*s);
            }
        }
    }
}

TEST(PhotoSeek, PreviewAndBadgeAvoidWindowControlsAcrossTheWholeRail) {
    for (float s : {.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f}) {
        for (float bottom : {49.f, 85.f, 88.f, 116.f, 380.f}) {
            for (float w : {152.f, 220.f, 296.f, 740.f}) {
                const auto f = PhotoSeek::LayoutPreview(w*s, w*s, bottom*s, s, 200.f, 120*s);
                EXPECT_GE(f.badgeTop, 4*s - .001f);
                EXPECT_GT(f.imageWidth, 0.f);
                EXPECT_TRUE(f.badgeTop >= 40*s - .001f || f.usableWidth <= (w-120)*s);
                EXPECT_LE(f.centerX + f.halfWidth, f.usableWidth - 4*s + .001f);
                EXPECT_LT(f.badgeTop + PhotoSeek::BadgeHeight*s, f.top);
            }
        }
    }
}

TEST(PhotoSeek, SmallWindowAndInvalidPreferences) {
    const auto limited = PhotoSeek::LayoutPreview(220, 220, 45, 1, 200);
    EXPECT_GE(limited.top, 4);
    EXPECT_LE(limited.centerX + limited.halfWidth, 216);
    EXPECT_GE(limited.badgeTop, 4);
    EXPECT_LT(limited.badgeTop + PhotoSeek::BadgeHeight, limited.top);
    EXPECT_GT(limited.imageHeight, 0);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewPercent(-1), 75);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewPercent(1000), 200);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewPercent(std::numeric_limits<float>::quiet_NaN()), 100);
}

TEST(PhotoSeek, DecodeFollowsPreviewSizeWithinGalleryLimit) {
    using QuickView::Gallery::TargetPixels;
    EXPECT_EQ(TargetPixels(PhotoSeek::PreferredImageWidth(1, 75), false), 128);
    EXPECT_EQ(TargetPixels(PhotoSeek::PreferredImageWidth(1, 100), false), 192);
    EXPECT_EQ(TargetPixels(PhotoSeek::PreferredImageWidth(1, 150), false), 256);
    EXPECT_EQ(TargetPixels(PhotoSeek::PreferredImageWidth(2, 200), false), 384);
}

TEST(PhotoSeek, PreviewWheelUsesSettingsStepsInBothDirections) {
    PhotoSeek::PreviewWheel wheel;
    float percent = wheel.Apply(100, WHEEL_DELTA, WHEEL_DELTA);
    EXPECT_FLOAT_EQ(percent, 105);
    EXPECT_TRUE(wheel.Adjusting());
    percent = wheel.Apply(percent, 9 * WHEEL_DELTA, WHEEL_DELTA);
    EXPECT_FLOAT_EQ(percent, 150);
    EXPECT_FLOAT_EQ(wheel.Apply(percent, -2 * WHEEL_DELTA, WHEEL_DELTA), 140);
    EXPECT_TRUE(wheel.Reset());
    EXPECT_FALSE(wheel.Adjusting());
}

TEST(PhotoSeek, PreviewWheelAccumulatesFineDeltasOnlyWithinGesture) {
    PhotoSeek::PreviewWheel wheel;
    EXPECT_FLOAT_EQ(wheel.Apply(100, 60, WHEEL_DELTA), 100);
    EXPECT_FALSE(wheel.Reset());
    EXPECT_FLOAT_EQ(wheel.Apply(100, 60, WHEEL_DELTA), 100);
    EXPECT_FLOAT_EQ(wheel.Apply(100, 30, WHEEL_DELTA), 100);
    EXPECT_FLOAT_EQ(wheel.Apply(100, 30, WHEEL_DELTA), 105);
    EXPECT_FLOAT_EQ(wheel.Apply(105, -150, WHEEL_DELTA), 100);
    EXPECT_FLOAT_EQ(wheel.Apply(100, -90, WHEEL_DELTA), 95);
}

TEST(PhotoSeek, PreviewWheelDoesNotCarryExcessPastLimit) {
    PhotoSeek::PreviewWheel wheel;
    EXPECT_FLOAT_EQ(wheel.Apply(195, 350, WHEEL_DELTA), 200);
    EXPECT_FLOAT_EQ(wheel.Apply(200, 60, WHEEL_DELTA), 200);
    EXPECT_FLOAT_EQ(wheel.Apply(200, -WHEEL_DELTA, WHEEL_DELTA), 195);
    EXPECT_FLOAT_EQ(wheel.Apply(195, -32768, WHEEL_DELTA), 75);
    EXPECT_FLOAT_EQ(wheel.Apply(75, -60, WHEEL_DELTA), 75);
    EXPECT_FLOAT_EQ(wheel.Apply(75, WHEEL_DELTA, WHEEL_DELTA), 80);
}

TEST(PhotoSeek, PreviewWheelKeepsSelectionAndCaptionAnchored) {
    PhotoSeek::PreviewWheel wheel;
    const auto before = PhotoSeek::LayoutPreview(320, 640, 380, 1, 100);
    const float percent = wheel.Apply(100, 10 * WHEEL_DELTA, WHEEL_DELTA);
    const auto after = PhotoSeek::LayoutPreview(320, 640, 380, 1, percent);
    EXPECT_EQ(before.centerX, after.centerX);
    EXPECT_EQ(before.bottom, after.bottom);
    EXPECT_GT(before.badgeTop, after.badgeTop);
    EXPECT_FLOAT_EQ(after.halfWidth * 2, 240);
    EXPECT_GT(after.imageHeight, before.imageHeight);
}

TEST(PhotoSeek, PointerFollowsEachPixelAndOnlyDragHasADisk) {
    PhotoSeek::RailPointer pointer;
    EXPECT_TRUE(pointer.Move(44, false));
    EXPECT_TRUE(pointer.Move(45, false));
    EXPECT_FALSE(pointer.dragged);
    pointer.Press(45);
    EXPECT_FALSE(pointer.Move(45, true));
    EXPECT_FALSE(pointer.dragged);
    EXPECT_TRUE(pointer.Move(46, true));
    EXPECT_TRUE(pointer.dragged);
    EXPECT_TRUE(pointer.Move(45, true));
    EXPECT_TRUE(pointer.dragged);
    pointer.Release();
    EXPECT_FALSE(pointer.dragged);
    EXPECT_TRUE(pointer.Move(46, false));
    EXPECT_FALSE(pointer.dragged);
    EXPECT_EQ(PhotoSeek::IndexAt(45, 20, 300, 2), PhotoSeek::IndexAt(46, 20, 300, 2));
    EXPECT_EQ(PhotoSeek::HoverIndex(157,20,374,10000,3861,PhotoSeek::PixelTolerance),3861);
    EXPECT_NE(PhotoSeek::HoverIndex(158,20,374,10000,3861,PhotoSeek::PixelTolerance),3861);
}

TEST(ToolbarStyle, HoverDiskIsInsetAndCircularEvenOnNarrowPlaybackControls) {
    for (float scale : {.75f, 1.f, 1.25f, 1.5f, 2.f, 4.f}) {
        for (float width : {24.f, 32.f, 42.f, 48.f}) {
            const float height = (std::max)(32.f, width);
            const D2D1_RECT_F cell{15.5f, 20.f, 15.5f + width * scale, 20.f + height * scale};
            const auto disk = QuickView::UI::ToolbarStyle::HoverDisk(cell);
            EXPECT_FLOAT_EQ(disk.radiusX, disk.radiusY);
            EXPECT_FLOAT_EQ(disk.point.x, (cell.left + cell.right) / 2);
            EXPECT_FLOAT_EQ(disk.point.y, (cell.top + cell.bottom) / 2);
            EXPECT_LT(disk.radiusX * 2, width * scale);
            EXPECT_GT(disk.radiusY * 2, height * .5f * scale);
            if (width == 48.f) EXPECT_FLOAT_EQ(disk.radiusX, 21.f * scale);
        }
    }
}

TEST(PhotoSeek, DragDiskStaysCenteredOnTopEdgeAndClearOfButtonArtwork) {
    for (const float scale : {.75f, .9f, 1.f, 1.1f, 1.25f, 1.5f, 1.75f, 2.f, 2.25f, 2.5f, 3.f, 4.f}) {
        const float top = std::round(12.5f * scale);
        const auto idle = PhotoSeek::RailAt(top, scale, false);
        const auto drag = PhotoSeek::RailAt(top, scale, true);
        EXPECT_EQ(idle.radius, 0.f);
        EXPECT_EQ(idle.rim, 0.f);
        EXPECT_EQ(idle.thickness, drag.thickness);
        EXPECT_FLOAT_EQ(drag.thickness, std::round(3.5f * scale));
        EXPECT_FLOAT_EQ(drag.radius, 6.f * scale);
        EXPECT_FLOAT_EQ(drag.radius - drag.rim, 4.5f * scale);
        EXPECT_LT(drag.thickness, PhotoSeek::HitBelow * scale);
        for (const auto& rail : {idle, drag}) {
            EXPECT_EQ(idle.centerY, rail.centerY);
            const float edge = rail.centerY - rail.thickness / 2;
            EXPECT_EQ(edge, top);
            EXPECT_GT(rail.centerY - rail.radius, top - PhotoSeek::HitAbove * scale);
            // During capture the disk extends over the cell's transparent
            // inset. The smallest icon row starts 8 DIP below that cell edge.
            EXPECT_LT(rail.centerY + rail.radius, top + (PhotoSeek::HitBelow + 8.f) * scale);
        }
    }
}

TEST(PhotoSeek, LightMovesContinuouslyAndStopsOnBothShoulders) {
    for (float scale : { .75f, 1.f, 1.25f, 1.5f, 2.f, 4.f }) {
        const auto rail = PhotoSeek::RailAt(10, scale, true);
        const float r = 22.f * scale;
        const auto a = PhotoSeek::LightAt(-99, 100, 420, r, rail);
        const auto b = PhotoSeek::LightAt(900, 100, 420, r, rail);
        EXPECT_NEAR(a.x + b.x, 520.f, .0001f);
        EXPECT_EQ(a.y, b.y);
        EXPECT_GT(a.y, rail.centerY);
        float last = a.x;
        for (int x = -20; x <= 540; ++x) {
            const auto p = PhotoSeek::LightAt(float(x), 100, 420, r, rail);
            EXPECT_GE(p.x, last);
            EXPECT_LE(p.x - last, 1.0001f);
            const float dx = p.x - std::clamp(p.x, 100.f, 420.f);
            EXPECT_NEAR(std::hypot(dx, 10 + r - p.y), r - rail.thickness / 2, .0001f);
            last = p.x;
        }
    }
}

TEST(PhotoSeek, ShouldersAreTangentAndNarrowContinuously) {
    for (float r : {16.5f, 22.f, 30.f, 44.f, 60.f, 88.f}) {
        const float width = PhotoSeek::RailAt(0.f, r / 22.f, false).thickness;
        const auto start = PhotoSeek::Shoulder(0, r, width);
        const auto end = PhotoSeek::Shoulder(1, r, width);
        EXPECT_NEAR(std::hypot(r - start.x, r - start.y), r, .0001f);
        EXPECT_NEAR((r - start.x) * start.dx + (r - start.y) * start.dy, 0, .001f);
        EXPECT_FLOAT_EQ(end.x, r);
        EXPECT_FLOAT_EQ(end.y, width);
        EXPECT_FLOAT_EQ(end.dy, 0);
        float last = -.001f;
        for (int i = 0; i <= 100; ++i) {
            const auto p = PhotoSeek::Shoulder(i * .01f, r, width);
            const float distance = r - std::hypot(r - p.x, r - p.y);
            EXPECT_GE(distance, last);
            EXPECT_LE(distance, width + .0001f);
            EXPECT_GT(p.dx, 0);
            EXPECT_LE(p.dy, .0001f);
            last = distance;
        }
    }
}

TEST(PhotoSeek, FrameStepWrapsInBothDirectionsIncludingBatchedInput) {
    EXPECT_EQ(PhotoSeek::OffsetFrame(0, -1, 0), 0u);
    EXPECT_EQ(PhotoSeek::OffsetFrame(0, 1, 1), 0u);
    for (unsigned count : {2u, 15u, 380u, 10000u}) {
        EXPECT_EQ(PhotoSeek::OffsetFrame(0, -1, count), count - 1);
        EXPECT_EQ(PhotoSeek::OffsetFrame(count - 1, 1, count), 0u);
        EXPECT_EQ(PhotoSeek::OffsetFrame(1, -int(count) * 2 - 2, count), count - 1);
        EXPECT_EQ(PhotoSeek::OffsetFrame(0, int(count) * 2 + 1, count), 1u);
        EXPECT_EQ(PhotoSeek::OffsetFrame(PhotoSeek::OffsetFrame(1, -273, count), 273, count), 1u);
    }
}

TEST(PhotoSeek, SmallGifKeepsDirectoryAccessAndFrameControls) {
    for (const float s : {.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f, 4.f}) {
        const float h = 152.f * s; // minimum viewer height
        EXPECT_TRUE(PhotoSeek::HasRailSpace((86.f - 44.f) * s, h, s));
        EXPECT_FALSE(PhotoSeek::HasRailSpace(8.f * s, h, s));
        EXPECT_FALSE(PhotoSeek::HasRailSpace(90.f * s, 110.f * s, s));
        for (unsigned count : {2u, 15u, 380u, 999u}) {
            const float compact = PhotoSeek::FrameCounterWidth(count, true);
            const float capsule = (2 * 10 + 3 * 24 + 3 * 2 + compact) * s;
            EXPECT_LE(capsule, 152.f * s);
            EXPECT_TRUE(PhotoSeek::HasRailSpace(capsule - 44.f * s, h, s));
            EXPECT_EQ(PhotoSeek::FrameAt(PhotoSeek::FrameProgress((compact-1)*s, 0, compact*s, s), count), count - 1);
        }
    }
}

TEST(PhotoSeek, FrameCounterKeepsBothEndsReachableAndNumbersStable) {
    EXPECT_EQ(PhotoSeek::FrameCounterWidth(1), 0);
    for (unsigned count : {2u, 15u, 380u, 10000u}) {
        const float w = PhotoSeek::FrameCounterWidth(count);
        EXPECT_GE(w, 46);
        EXPECT_EQ(PhotoSeek::FrameAt(PhotoSeek::FrameProgress(-40, 0, w, 1), count), 0u);
        EXPECT_EQ(PhotoSeek::FrameAt(PhotoSeek::FrameProgress(w - 1, 0, w, 1), count), count - 1);
        EXPECT_EQ(PhotoSeek::FrameAt(PhotoSeek::FrameProgress(w / 2, 0, w, 1), count), count / 2);
        for (unsigned i = 0; i < count; ++i)
            EXPECT_EQ(PhotoSeek::FrameAt(float(i) / (count - 1), count), i);
    }
}

TEST(PhotoSeek, DragUpdatesImmediatelyThenCoalescesUntilTheNextRefresh) {
    PhotoSeek::DragPaint drag;
    EXPECT_FALSE(drag.Active());
    EXPECT_TRUE(drag.RequestImmediate());
    for (int frame = 0; frame < 40; ++frame) {
        for (int i = 0; i < 10; ++i) EXPECT_FALSE(drag.RequestImmediate());
        EXPECT_TRUE(drag.Advance());
        EXPECT_TRUE(drag.Active());
    }
    EXPECT_FALSE(drag.Advance());
    EXPECT_FALSE(drag.Active());
    EXPECT_TRUE(drag.RequestImmediate());
    EXPECT_FALSE(drag.RequestImmediate());
    drag = {}; // Releasing the pointer paints the final selection directly.
    EXPECT_FALSE(drag.Advance());
}

using QuickView::Motion::ToolbarSpring;

TEST(PhotoSeek, HoverTracksElapsedTimeWithoutRestartingAtEachPhoto) {
    for (int hz : {60, 120, 160, 165, 240}) {
        ToolbarSpring hover;
        hover.Set(true, 100, ToolbarSpring::PreviewIn);
        int frames = 0;
        while (hover.Active() && frames < 60) {
            const double now = 100 + ++frames / double(hz);
            hover.Set(true, now, ToolbarSpring::PreviewIn);
            const float previous = hover.Value();
            hover.Advance(now);
            EXPECT_GE(hover.Value(), previous);
        }
        EXPECT_EQ(frames, static_cast<int>(std::ceil(ToolbarSpring::PreviewIn * hz)));
        EXPECT_FLOAT_EQ(hover.Value(), 1.f);
        EXPECT_FALSE(hover.Advance(110));
    }
}

TEST(PhotoSeek, HoverCanReverseAtAnInputBetweenFramesAndSnap) {
    ToolbarSpring hover, ref;
    hover.Set(true, 5, ToolbarSpring::PreviewIn);
    ref = hover;
    hover.Advance(5.035);
    hover.Set(false, 5.050, ToolbarSpring::PreviewOut);
    ref.Advance(5.050);
    EXPECT_FLOAT_EQ(hover.Value(), ref.Value());
    hover.Advance(5.230);
    EXPECT_FALSE(hover.Active());
    EXPECT_FLOAT_EQ(hover.Value(), 0);
    hover.Set(true, 6, 0);
    EXPECT_FALSE(hover.Active());
    EXPECT_FLOAT_EQ(hover.Value(), 1);
    hover.Set(false, 7, ToolbarSpring::PreviewOut);
    hover.Set(false, 7.01, 0);
    EXPECT_FALSE(hover.Active());
    EXPECT_FLOAT_EQ(hover.Value(), 0);
}

TEST(ToolbarStyle, HoverTargetsChangeImmediatelyAndFadesComeToRest) {
    ToolbarSpring first, second;
    first.Set(true, 1., ToolbarSpring::ButtonIn);
    EXPECT_TRUE(first.Target());
    first.Advance(1.040);
    const auto partial = first.Value();
    EXPECT_GT(partial, 0.f);
    EXPECT_LT(partial, 1.f);
    first.Set(false, 1.040, ToolbarSpring::ButtonOut);
    second.Set(true, 1.040, ToolbarSpring::ButtonIn);
    EXPECT_FALSE(first.Target());
    EXPECT_TRUE(second.Target());
    EXPECT_FLOAT_EQ(first.Value(), partial);
    first.Advance(1.040 + ToolbarSpring::ButtonOut);
    EXPECT_FALSE(first.Active());
    EXPECT_EQ(first.Value(), 0.f);
    second.Advance(1.040 + ToolbarSpring::ButtonIn);
    EXPECT_FALSE(second.Active());
    EXPECT_EQ(second.Value(), 1.f);
    second.Set(false, 1.2, 0.);
    EXPECT_EQ(second.Value(), 0.f);
    EXPECT_FALSE(second.Active());
}

TEST(PhotoSeek, AccentRampRemainsBoundedAndNeutralThemesStayNeutral) {
    QuickView::UI::Theme::ThemePalette palette{};
    for (bool light : {true, false}) {
        palette.isLight = light;
        for (float r : {0.f, .35f, 1.f}) for (float g : {0.f, .35f, 1.f}) for (float b : {0.f, .35f, 1.f}) {
            palette.accentFill = palette.accentText = {r,g,b,1};
            const auto p = PhotoSeek::MaterialFor(palette);
            for (const auto c : {p.start, p.end, p.track, p.rim}) {
                EXPECT_TRUE(c.r >= 0 && c.r <= 1 && c.g >= 0 && c.g <= 1 && c.b >= 0 && c.b <= 1);
                EXPECT_LE((std::max)({c.r,c.g,c.b}) - (std::min)({c.r,c.g,c.b}), .911f);
                if (r == g && g == b) {
                    EXPECT_EQ(c.r, c.g);
                    EXPECT_EQ(c.g, c.b);
                }
            }
        }
    }
}

TEST(ToolbarStyle, ProgressAndHoverAreLegibleOverDarkAndBrightPhotos) {
    using namespace QuickView::UI;
    const auto luminance = [](D2D1_COLOR_F c) {
        const auto linear = [](float v) {
            return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f);
        };
        return .2126f * linear(c.r) + .7152f * linear(c.g) + .0722f * linear(c.b);
    };
    const auto contrast = [&](D2D1_COLOR_F a, D2D1_COLOR_F b) {
        const float x = luminance(a), y = luminance(b);
        return ((std::max)(x, y) + .05f) / ((std::min)(x, y) + .05f);
    };
    const auto over = [](D2D1_COLOR_F c, float gray) -> D2D1_COLOR_F {
        return {std::lerp(gray, c.r, c.a), std::lerp(gray, c.g, c.a), std::lerp(gray, c.b, c.a), 1.f};
    };
    for (bool light : {false, true}) for (bool hc : {false, true}) {
        Theme::ThemeResolveInput input{};
        input.isLight = light;
        input.accentMode = 1;
        for (uint32_t rgb : {0x1865C7u, 0x007D72u, 0x7952C6u, 0xBE416Du, 0xB65A10u,
                             0x000000u, 0xFFFFFFu, 0xE60000u, 0xFFFF00u, 0x0000FFu}) {
            SCOPED_TRACE(rgb);
            input.customAccent = {(rgb >> 16) / 255.f, ((rgb >> 8) & 255) / 255.f, (rgb & 255) / 255.f, 1.f};
            const auto palette = Theme::ResolveThemePalette(input);
            const auto rail = PhotoSeek::MaterialFor(palette, hc);
            const auto button = ToolbarStyle::ButtonHover(palette, hc);
            for (const float backdrop : {0.f, 1.f}) {
                const auto track = over(rail.track, backdrop);
                EXPECT_GE(contrast(rail.start, track), 3.f);
                EXPECT_GE(contrast(rail.end, track), 3.f);
                for (const auto glyph : {button.icon, button.active, button.warning})
                    EXPECT_GE(contrast(glyph, over(button.fill, backdrop)), 3.f);
            }
            EXPECT_GE(contrast(rail.rim, {1,1,1,1}), 4.5f);
            if (hc) {
                EXPECT_EQ(button.fill.a, 1.f);
                EXPECT_EQ(rail.track.a, 1.f);
                EXPECT_EQ(Theme::AccentRgb(rail.end), Theme::AccentRgb(palette.text));
            }
        }
    }
}
