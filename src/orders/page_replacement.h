#pragma once

#include <vector>

namespace b3 {

enum class CachePolicy {
    FIFO = 0,
    LRU  = 1
};

struct PageReplacementResult {
    int frames;
    int total_requests;
    int fifo_faults;
    int lru_faults;
    double fifo_hit_rate;
    double lru_hit_rate;
};

// Live menu cache used by Order Terminals when validating item prices.
class MenuCache {
public:
    explicit MenuCache(int capacity = 4, CachePolicy policy = CachePolicy::LRU);

    void setPolicy(CachePolicy policy);
    CachePolicy policy() const { return policy_; }
    void setCapacity(int capacity);
    void resetStats();

    // Looks up item_id in cache. Returns true on cache hit, false on page fault (miss).
    bool access(int item_id);

    int hits() const { return hits_; }
    int misses() const { return misses_; }
    double hitRatePercent() const;

private:
    int capacity_;
    CachePolicy policy_;
    std::vector<int> frames_; // Front = oldest (FIFO) or least-recently-used (LRU)
    int hits_ = 0;
    int misses_ = 0;
};

// Simulate FIFO vs LRU page faults for a specific reference string and frame count.
int simulatePageFaults(const std::vector<int>& references, int frame_count, CachePolicy policy);

// Default restaurant menu access trace (item IDs 1..10) used for the frames 2..8 experiment.
std::vector<int> defaultMenuAccessTrace();

// Runs the Member 1 experiment across cache frames 2..8.
std::vector<PageReplacementResult> runPageReplacementExperiment(const std::vector<int>& trace);

} // namespace b3
