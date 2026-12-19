#include "billing/deadlock_algorithms.h"
#include "billing/pause_benchmark.h"
#include "kitchen/scheduling.h"
#include "orders/page_replacement.h"

#include <cassert>
#include <iostream>

int main() {
    // 1. Page replacement (FIFO vs LRU, frames 2..8)
    auto cache_res = b3::runPageReplacementExperiment(b3::defaultMenuAccessTrace());
    assert(cache_res.size() == 7); // frames 2..8
    assert(cache_res.front().frames == 2);
    assert(cache_res.back().frames == 8);
    assert(cache_res.back().lru_faults <= cache_res.front().lru_faults);
    std::cout << "[PASS] FIFO vs LRU page replacement experiment (" << cache_res.size() << " points)\n";

    // 2. Kitchen scheduling (FCFS vs SJF, orders 5..30)
    auto sched_res = b3::runSchedulingExperiment();
    assert(sched_res.size() == 6); // 5, 10, 15, 20, 25, 30
    for (const auto& r : sched_res) {
        assert(r.sjf_avg_wait_s <= r.fcfs_avg_wait_s + 1e-9);
    }
    std::cout << "[PASS] FCFS vs SJF scheduling experiment (SJF <= FCFS verified)\n";

    // 3. Banker's Algorithm vs Deadlock Detection (2..10 concurrent requests)
    auto dl_res = b3::runDeadlockExperiment();
    assert(dl_res.size() == 9); // 2..10
    for (const auto& r : dl_res) {
        assert(r.bankers_deadlocks == 0);
    }
    assert(dl_res.back().detection_deadlocks > 0);
    std::cout << "[PASS] Banker's vs Deadlock Detection verified\n";

    // 4. Real killpg() vs kill() pause benchmark (2..16 processes)
    auto pause_res = b3::runPauseBenchmark();
    assert(pause_res.size() == 8); // 2..16 step 2
    for (const auto& r : pause_res) {
        assert(r.killpg_ms >= 0.0 && r.loop_kill_ms >= 0.0);
    }
    std::cout << "[PASS] Real killpg() vs kill() benchmark verified\n";
    return 0;
}
