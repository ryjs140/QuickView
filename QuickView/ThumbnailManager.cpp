#include "pch.h"
#include "ThumbnailManager.h"

ThumbnailManager::ThumbnailManager() {}

ThumbnailManager::~ThumbnailManager() {
    Shutdown();
}

void ThumbnailManager::Initialize(HWND hwnd, CImageLoader* pLoader) {
    m_hwnd = hwnd;
    m_pLoader = pLoader;
    m_running = true;
    for (unsigned i = 0; i < QuickView::Gallery::FastWorkers(std::thread::hardware_concurrency()); ++i)
        m_workers.emplace_back(&ThumbnailManager::WorkerLoop, this, false);
    m_workers.emplace_back(&ThumbnailManager::WorkerLoop, this, true);
}

void ThumbnailManager::Shutdown() {
    {
        std::lock_guard lock(m_queueMutex);
        m_running = false;
        ++m_generation;
    }
    m_ready.notify_all();
    for (auto& worker : m_workers) worker.join();
    m_workers.clear();
    ClearCache();
}

void ThumbnailManager::InjectThumbnail(size_t imageId, CImageLoader::ThumbData data) {
    if (!data.isValid || data.pixels.empty() || data.isFailed) return;
    std::lock_guard<std::mutex> lock(m_cacheMutex);
    StoreLocked(imageId, std::move(data));
}

void ThumbnailManager::StoreLocked(size_t imageId, CImageLoader::ThumbData data) {
    // A sharper replacement invalidates the previous GPU bitmap.
    m_l2Cache.erase(imageId);
    auto itLru = m_lruMap.find(imageId);
    if (itLru != m_lruMap.end()) {
        m_lruList.erase(itLru->second);
        m_lruMap.erase(itLru);
    }
    auto it = m_l1Cache.find(imageId);
    if (it != m_l1Cache.end()) {
        if (m_currentCacheSize >= it->second.pixels.size()) {
            m_currentCacheSize -= it->second.pixels.size();
        } else {
            m_currentCacheSize = 0;
        }
    }
    const size_t size = data.pixels.size();
    m_l1Cache[imageId] = std::move(data);
    AddToLRU(imageId, size);
}

void ThumbnailManager::ClearCache() {
    std::lock_guard<std::mutex> lock(m_cacheMutex);
    m_l1Cache.clear();
    m_l2Cache.clear();
    m_lruList.clear();
    m_lruMap.clear();
    m_currentCacheSize = 0;
    
    ClearQueue();
}

void ThumbnailManager::Evict(size_t imageId) {
    std::lock_guard<std::mutex> lock(m_cacheMutex);
    auto itL1 = m_l1Cache.find(imageId);
    if (itL1 != m_l1Cache.end()) {
        if (m_currentCacheSize >= itL1->second.pixels.size()) {
            m_currentCacheSize -= itL1->second.pixels.size();
        } else {
            m_currentCacheSize = 0;
        }
        m_l1Cache.erase(itL1);
    }
    m_l2Cache.erase(imageId);
    auto itLru = m_lruMap.find(imageId);
    if (itLru != m_lruMap.end()) {
        m_lruList.erase(itLru->second);
        m_lruMap.erase(itLru);
    }
}

ComPtr<ID2D1Bitmap> ThumbnailManager::GetThumbnail(size_t imageId, ID2D1RenderTarget* pRT,
                                                        int target, bool& needsRequest) {
    std::lock_guard<std::mutex> lock(m_cacheMutex);

    auto itL1 = m_l1Cache.find(imageId);
    needsRequest = itL1 == m_l1Cache.end() ||
        (!itL1->second.isFailed && itL1->second.requestedPixels > 0 &&
         itL1->second.requestedPixels < target);

    // 1. Check L2 Cache (GPU Bitmap)
    auto itL2 = m_l2Cache.find(imageId);
    if (itL2 != m_l2Cache.end()) {
        TouchLRU(imageId);
        return itL2->second;
    }

    // 2. Check L1 Cache (Raw Data) - Promote to L2
    if (itL1 != m_l1Cache.end()) {
        TouchLRU(imageId);
        if (itL1->second.isFailed) return nullptr;

        ComPtr<ID2D1Bitmap> bmp;
        if (pRT && !itL1->second.pixels.empty()) {
            D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)
            );
            D2D1_SIZE_U size = D2D1::SizeU(itL1->second.width, itL1->second.height);
            HRESULT hr = pRT->CreateBitmap(size, itL1->second.pixels.data(), itL1->second.stride, &props, &bmp);
            if (SUCCEEDED(hr)) {
                m_l2Cache[imageId] = bmp;
            } else {
                itL1->second.isFailed = true;
                itL1->second.pixels.clear(); 
                itL1->second.pixels.shrink_to_fit();
            }
        }
        return bmp;
    }

    return nullptr;
}

void ThumbnailManager::EvictLRU() {
    // Must be called with m_cacheMutex locked
    while (!m_lruList.empty() && (m_currentCacheSize > MAX_CACHE_SIZE || m_lruMap.size() > MAX_CACHE_COUNT)) {
        size_t idxToRemove = m_lruList.back();
        
        // [Fix] Correctly track memory reduction before erasing
        auto itL1 = m_l1Cache.find(idxToRemove);
        if (itL1 != m_l1Cache.end()) {
            size_t size = itL1->second.pixels.size();
            if (m_currentCacheSize >= size) m_currentCacheSize -= size;
            else m_currentCacheSize = 0;
            m_l1Cache.erase(itL1);
        }
        
        m_l2Cache.erase(idxToRemove);
        m_lruMap.erase(idxToRemove);
        m_lruList.pop_back();
    }
}

void ThumbnailManager::AddToLRU(size_t imageId, size_t size) {
    auto it = m_lruMap.find(imageId);
    if (it != m_lruMap.end()) {
        // [Fix] If exists, just move to front. 
        // We assume size doesn't change significantly for the same ID once in L1.
        m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
        return;
    }
    
    m_currentCacheSize += size;
    m_lruList.push_front(imageId);
    m_lruMap[imageId] = m_lruList.begin();
    
    EvictLRU();
}

void ThumbnailManager::TouchLRU(size_t imageId) {
    auto it = m_lruMap.find(imageId);
    if (it != m_lruMap.end()) {
        m_lruList.splice(m_lruList.begin(), m_lruList, it->second);
    }
}

void ThumbnailManager::SubmitVisible(std::vector<QuickView::Gallery::Request>& requests) {
    {
        std::scoped_lock lock(m_cacheMutex, m_queueMutex);
        m_schedule.Begin();
        for (auto& r : requests) {
            // A decode may have completed since the UI looked up this cell.
            auto it = m_l1Cache.find(r.id);
            if (it != m_l1Cache.end() && (it->second.isFailed ||
                !it->second.requestedPixels || it->second.requestedPixels >= r.pixels)) continue;
            m_schedule.Want(std::move(r));
        }
        m_schedule.End();
    }
    if (!requests.empty()) m_ready.notify_all();
}

void ThumbnailManager::SubmitPreview(size_t id, const std::wstring& path) {
    bool needed = false;
    GetThumbnail(id, nullptr, PreviewPixels, needed);
    if (!needed) return;
    {
        std::lock_guard lock(m_queueMutex);
        m_schedule.Preview({id, path, 0, PreviewPixels, false, false, 0});
    }
    m_ready.notify_all();
}

void ThumbnailManager::WorkerLoop(bool slow) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    for (;;) {
        QuickView::Gallery::Request task{};
        uint64_t generation;
        {
            std::unique_lock lock(m_queueMutex);
            m_ready.wait(lock, [&] { return !m_running || m_schedule.Take(slow, task); });
            if (!m_running) break;
            generation = m_generation;
        }

        CImageLoader::ThumbData data{};
        const HRESULT hr = m_pLoader->LoadThumbnail(task.path.c_str(), task.pixels, &data, slow);
        const bool failed = FAILED(hr) || !data.isValid || data.pixels.empty();
        {
            std::scoped_lock lock(m_cacheMutex, m_queueMutex);
            if (generation != m_generation) continue;
            if (m_schedule.Finish(task.id, failed && !slow)) {
                m_ready.notify_all();
                continue;
            }
            if (failed && !slow) continue; // No longer visible.
            auto it = m_l1Cache.find(task.id);
            if (it != m_l1Cache.end()) {
                auto& previous = it->second;
                if (!previous.requestedPixels || previous.requestedPixels >= task.pixels) continue;
                if (failed) {
                    // Keep a working preview and avoid retrying every frame.
                    previous.requestedPixels = task.pixels;
                    continue;
                }
            }
            if (failed) {
                data = {};
                data.isFailed = true;
            }
            data.requestedPixels = task.pixels;
            StoreLocked(task.id, std::move(data));
        }
        PostMessage(m_hwnd, WM_THUMB_KEY_READY, static_cast<WPARAM>(task.id), 0);
    }
    if (SUCCEEDED(com)) CoUninitialize();
}

void ThumbnailManager::ClearQueue() {
    std::lock_guard lock(m_queueMutex);
    ++m_generation;
    m_schedule.Clear();
}

ThumbnailManager::ImageInfo ThumbnailManager::GetImageInfo(size_t imageId) {
    std::lock_guard<std::mutex> lock(m_cacheMutex);
    auto it = m_l1Cache.find(imageId);
    if (it != m_l1Cache.end()) {
        ImageInfo info;
        info.origWidth = it->second.origWidth;
        info.origHeight = it->second.origHeight;
        info.fileSize = it->second.fileSize;
        info.isValid = true;
        info.isFailed = it->second.isFailed;
        return info;
    }
    return { 0, 0, 0, false, false };
}

