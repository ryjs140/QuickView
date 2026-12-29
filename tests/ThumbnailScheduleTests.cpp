#include "ThumbnailSchedule.h"
#include <cstdio>

#define CHECK(test)                                                                                          \
    do {                                                                                                     \
        if (!(test)) {                                                                                       \
            std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #test);                                \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)

int main() {
    using namespace QuickView::Gallery;
    CHECK(FastWorkers(0) == 1 && FastWorkers(8) == 2 && FastWorkers(64) == 3);
    CHECK(TargetPixels(165, true) == 80 && TargetPixels(165, false) == 192);
    CHECK(TargetPixels(330, false) == 384);
    CHECK(CanDecodeFast(1000, 24000000, L"JPEG"));
    CHECK(!CanDecodeFast(HeavyBytes, 24000000, L"JPEG"));
    CHECK(!CanDecodeFast(1000, 48000000, L"WebP"));
    CHECK(!CanDecodeFast(1000, 0, L"PNG"));
    CHECK(!CanDecodeFast(1000, 12000000, L"PNG"));
    CHECK(!CanDecodeFast(1000, 1000, L"RAW"));

    for (int cols : {1, 4, 12, 32}) {
        for (int offset = -50; offset < 8000; offset += 37) {
            auto range = Visible(100000, cols, static_cast<float>(offset), 900, 110);
            CHECK(range.begin >= 0 && range.end <= 100000);
            CHECK(range.end - range.begin <= 12 * cols);
            for (int row = 0; row < 85; ++row) {
                int top = row * 110 - offset;
                if (top <= 900 && top + 100 >= 0)
                    CHECK(range.begin <= row * cols && range.end >= (row + 1) * cols);
            }
        }
    }

    Schedule q;
    Request task{};
    q.Begin();
    q.Want({1, L"large", 0, 80, true, false, 0, 192});
    q.Want({2, L"edge", 100, 80, false, false, 0});
    q.Want({3, L"center", 1, 80, false, false, 0});
    q.End();
    CHECK(q.Take(true, task) && task.id == 1 && task.pixels == 192);
    CHECK(q.Take(false, task) && task.id == 3);
    q.Begin();
    q.Want({3, L"center", 5, 256, false, false, 0});
    q.End();
    CHECK(!q.Take(false, task)); // Edge dropped, center still decoding.
    CHECK(q.Finish(3, true));
    CHECK(!q.Finish(1, false));
    CHECK(q.Take(true, task) && task.id == 3 && task.pixels == 256);
    CHECK(!q.Finish(3, false));
    q.Begin();
    q.Want({4, L"a|99", 0, 128, true, true, 99});
    q.Want({5, L"a|10", 90, 128, true, true, 10});
    q.End();
    CHECK(q.Take(true, task) && task.id == 5);
    q.Clear();
    CHECK(!q.Take(true, task) && !q.Finish(5, true));
    // A toolbar hover and a gallery repaint must not cancel each other.
    q.Preview({6, L"stale", 0, 192, false, false, 0});
    q.Preview({7, L"hover", 0, 192, false, false, 0});
    q.Begin();
    q.Want({8, L"gallery", 0, 128, false, false, 0});
    q.End();
    CHECK(q.Take(false, task) && task.id == 7);
    CHECK(q.Finish(7, true));
    CHECK(q.Take(true, task) && task.id == 7);
    CHECK(q.Take(false, task) && task.id == 8);
    CHECK(!q.Take(false, task));
    std::puts("Thumbnail schedule checks passed");
}
