#include "orders/page_replacement.h"

#include <algorithm>

namespace b3 {

MenuCache::MenuCache(int capacity, CachePolicy policy)
    : capacity_(std::max(1, capacity)), policy_(policy) {}

void MenuCache::setPolicy(CachePolicy policy) {
    policy_ = policy;
    frames_.clear();
    resetStats();
}

void MenuCache::setCapacity(int capacity) {
    capacity_ = std::max(1, capacity);
    frames_.clear();
    resetStats();
}

void MenuCache::resetStats() {
    hits_ = 0;
    misses_ = 0;
}

bool MenuCache::access(int item_id) {
    auto it = std::find(frames_.begin(), frames_.end(), item_id);
    if (it != frames_.end()) {
        ++hits_;
        if (policy_ == CachePolicy::LRU) {
            // Move accessed item to the back (most recently used)
            int val = *it;
            frames_.erase(it);
            frames_.push_back(val);
        }
        return true;
    }

    ++misses_;
    if (static_cast<int>(frames_.size()) >= capacity_) {
        // Front holds oldest loaded page (FIFO) or least recently used page (LRU)
        frames_.erase(frames_.begin());
    }
    frames_.push_back(item_id);
    return false;
}

double MenuCache::hitRatePercent() const {
    int total = hits_ + misses_;
    if (total == 0) return 0.0;
    return (static_cast<double>(hits_) * 100.0) / static_cast<double>(total);
}

int simulatePageFaults(const std::vector<int>& references, int frame_count, CachePolicy policy) {
    MenuCache cache(frame_count, policy);
    for (int id : references) {
        cache.access(id);
    }
    return cache.misses();
}

std::vector<int> defaultMenuAccessTrace() {
    // Realistic restaurant rush sequence with popular items (1, 2, 5, 6) and occasional specials
    return {
        1, 2, 5, 6, 1, 2, 3, 1, 5, 6,
        7, 1, 2, 4, 5, 6, 1, 2, 8, 9,
        1, 5, 6, 2, 10, 1, 2, 5, 3, 6,
        1, 4, 2, 5, 6, 1
    };
}

std::vector<PageReplacementResult> runPageReplacementExperiment(const std::vector<int>& trace) {
    std::vector<PageReplacementResult> results;
    int total = static_cast<int>(trace.size());

    for (int f = 2; f <= 8; ++f) {
        int fifo_faults = simulatePageFaults(trace, f, CachePolicy::FIFO);
        int lru_faults  = simulatePageFaults(trace, f, CachePolicy::LRU);
        double fifo_hr  = total > 0 ? (static_cast<double>(total - fifo_faults) * 100.0 / total) : 0.0;
        double lru_hr   = total > 0 ? (static_cast<double>(total - lru_faults) * 100.0 / total) : 0.0;
        results.push_back({f, total, fifo_faults, lru_faults, fifo_hr, lru_hr});
    }
    return results;
}

} // namespace b3
