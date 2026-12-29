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
