#include "ThumbnailManager.h"
#include <chrono>
#include <cstdio>
using namespace std::chrono_literals;
std::atomic<bool> releaseHeavy{}, started{}, failedUpgrade{};
std::atomic<int> slowAttempts{};
HRESULT CImageLoader::LoadThumbnail(LPCWSTR path, int size, ThumbData *data, bool slow) {
    if (*path == L'H') {
        started = true;
        while (!releaseHeavy)
            std::this_thread::sleep_for(1ms);
    }
    if (*path == L'R') {
        if (!slow)
            return E_ABORT;
        ++slowAttempts;
    }
    if (*path == L'F') {
        if (slow)
            failedUpgrade = true;
        return E_FAIL;
    }
    data->pixels = {0, 0, 0, 255};
    data->width = data->height = 1;
    data->stride = 4;
    data->origWidth = size;
    data->isValid = true;
    return S_OK;
}
template <typename F> bool waitFor(F pred) {
    for (int i = 0; i < 2500; ++i) {
        if (pred())
            return true;
        std::this_thread::sleep_for(1ms);
    }
    return false;
}
#define REQUIRE(expr)                                                                                        \
    do {                                                                                                     \
        if (!(expr)) {                                                                                       \
            releaseHeavy = true;                                                                             \
            std::printf("failed %d\n", __LINE__);                                                            \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)
int main() {
    CImageLoader loader;
    ThumbnailManager mgr;
    mgr.Initialize(nullptr, &loader);
    std::vector<QuickView::Gallery::Request> req{{1, L"Heavy", 0, 80, true, false, 0},
                                                 {2, L"small", 1, 80, false, false, 0}};
    mgr.SubmitVisible(req);
    REQUIRE(waitFor([&] { return started && mgr.GetImageInfo(2).origWidth == 80; }));
    mgr.ClearCache();
    req = {{1, L"new", 0, 192, false, false, 0}, {2, L"Retry", 1, 80, false, false, 0}};
    mgr.SubmitVisible(req);
    REQUIRE(waitFor([&] { return mgr.GetImageInfo(1).origWidth == 192; }));
    releaseHeavy = true;
    REQUIRE(waitFor([&] { return mgr.GetImageInfo(2).origWidth == 80; }));
    REQUIRE(mgr.GetImageInfo(1).origWidth == 192 && slowAttempts == 1);
    bool need = false;
    mgr.GetThumbnail(2, nullptr, 256, need);
    REQUIRE(need);
    req = {{2, L"small", 0, 256, false, false, 0}};
    mgr.SubmitVisible(req);
    REQUIRE(waitFor([&] { return mgr.GetImageInfo(2).origWidth == 256; }));
    req = {{2, L"Fail", 0, 384, false, false, 0}};
    mgr.SubmitVisible(req);
    REQUIRE(waitFor([&] {
        mgr.GetThumbnail(2, nullptr, 384, need);
        return failedUpgrade && !need;
    }));
    REQUIRE(!mgr.GetImageInfo(2).isFailed && mgr.GetImageInfo(2).origWidth == 256);
    mgr.Shutdown();
    std::puts("Worker isolation, stale generation, retry, promotion, failure retention passed");
}
