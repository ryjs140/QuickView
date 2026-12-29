#include "pch.h"
#include "gtest/gtest.h"
#include "PhotoSeek.h"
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

TEST(PhotoSeek, PreviewReservesFullImageAndCaptionBeforeDecode) {
    const auto f = PhotoSeek::LayoutPreview(300, 800, 400, 1, 100);
    EXPECT_FLOAT_EQ(2 * f.halfWidth, 160);
    EXPECT_FLOAT_EQ(f.bottom - f.top, 124);
    EXPECT_FLOAT_EQ(f.imageWidth, 148);
    EXPECT_FLOAT_EQ(f.imageHeight, 96);
    EXPECT_FLOAT_EQ(f.imageCenterY - f.imageHeight / 2, f.top + 4);
    EXPECT_FLOAT_EQ(f.imageCenterY + f.imageHeight / 2, f.captionTop);
    EXPECT_FLOAT_EQ(f.bottom - f.captionTop, 24);
}

TEST(PhotoSeek, PreviewSizeStableWhileScrubbingAtDifferentScales) {
    for (float s : {0.75f, 1.f, 1.25f, 1.5f, 2.f, 3.f}) {
        for (float percent : {75.f, 100.f, 135.f, 200.f}) {
            const auto ref = PhotoSeek::LayoutPreview(0, 800*s, 500*s, s, percent);
            EXPECT_FLOAT_EQ(2 * ref.halfWidth, 160 * s * percent / 100);
            for (float x : {0.f, 0.03f, 0.5f, 0.91f, 1.f}) {
                const auto f = PhotoSeek::LayoutPreview(x * 800*s, 800*s, 500*s, s, percent);
                EXPECT_FLOAT_EQ(f.halfWidth, ref.halfWidth);
                EXPECT_FLOAT_EQ(f.top, ref.top);
                EXPECT_FLOAT_EQ(f.captionTop, ref.captionTop);
                EXPECT_GE(f.centerX - f.halfWidth, 4*s);
                EXPECT_LE(f.centerX + f.halfWidth, 796*s);
            }
        }
    }
}

TEST(PhotoSeek, SmallWindowAndInvalidPreferences) {
    const auto limited = PhotoSeek::LayoutPreview(220, 220, 45, 1, 200);
    EXPECT_GE(limited.top, 4);
    EXPECT_LE(limited.centerX + limited.halfWidth, 216);
    EXPECT_FLOAT_EQ(limited.bottom - limited.captionTop, 24);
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

TEST(PhotoSeek, CompactRailAtDesktopScales) {
    for (const float scale : {1.f, 1.25f, 1.5f, 1.75f, 2.f, 3.f}) {
        const float top = 12.5f * scale;
        const auto idle = PhotoSeek::RailAt(top, scale, false, false);
        const auto hover = PhotoSeek::RailAt(top, scale, true, false);
        const auto drag = PhotoSeek::RailAt(top, scale, false, true);
        EXPECT_LT(idle.thumbWidth, hover.thumbWidth);
        EXPECT_LT(hover.thumbWidth, drag.thumbWidth);
        for (const auto& rail : {idle, hover, drag}) {
            EXPECT_EQ(idle.centerY, rail.centerY);
            const float edge = rail.centerY - rail.thickness / 2;
            EXPECT_EQ(edge, std::round(edge));
            EXPECT_GT(rail.gapExtent, rail.thumbWidth / 2);
            EXPECT_LE(rail.thumbWidth / 2, PhotoSeek::ThumbHitRadius * scale);
            EXPECT_GT(rail.centerY - rail.thumbHeight / 2, top + 2 * scale);
            EXPECT_LT(rail.centerY + rail.thumbHeight / 2, top + 19 * scale);
        }
    }
}
