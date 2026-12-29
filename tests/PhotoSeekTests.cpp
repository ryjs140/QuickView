#include "pch.h"
#include "gtest/gtest.h"
#include "PhotoSeek.h"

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
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewCenter(20, 640, 1), 84);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewCenter(320, 640, 1), 320);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewCenter(630, 640, 1), 556);
    EXPECT_FLOAT_EQ(PhotoSeek::PreviewCenter(10, 640, 2), 168);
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
