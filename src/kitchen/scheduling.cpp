#include "kitchen/scheduling.h"
#include "common/constants.h"

#include <algorithm>
#include <limits>

namespace b3 {

double simulateAverageWaitSeconds(std::vector<DishJobSpec> jobs,
                                  SchedulingPolicy policy,
                                  int stove_slots) {
    if (jobs.empty()) return 0.0;
    if (stove_slots < 1) stove_slots = 1;

    std::sort(jobs.begin(), jobs.end(), [](const DishJobSpec& a, const DishJobSpec& b) {
        if (a.arrival_ms != b.arrival_ms) return a.arrival_ms < b.arrival_ms;
        return a.id < b.id;
    });

    const int n = static_cast<int>(jobs.size());
    std::vector<bool> done(n, false);
    std::vector<int> stove_free_at(stove_slots, 0);
    double total_wait_ms = 0.0;
    int completed = 0;

    while (completed < n) {
        // Pick earliest available stove
        auto min_stove = std::min_element(stove_free_at.begin(), stove_free_at.end());
        int current_time = *min_stove;

        // If no job has arrived by current_time, advance to earliest uncompleted arrival
        int earliest_arrival = std::numeric_limits<int>::max();
        bool any_arrived = false;
        for (int i = 0; i < n; ++i) {
            if (!done[i]) {
                earliest_arrival = std::min(earliest_arrival, jobs[i].arrival_ms);
                if (jobs[i].arrival_ms <= current_time) {
                    any_arrived = true;
                }
            }
        }
        if (!any_arrived) {
            current_time = earliest_arrival;
        }

        // Choose next dish among arrived jobs
        int chosen = -1;
        for (int i = 0; i < n; ++i) {
            if (done[i] || jobs[i].arrival_ms > current_time) continue;
            if (chosen < 0) {
                chosen = i;
            } else if (policy == SchedulingPolicy::SJF) {
                if (jobs[i].cook_time_ms < jobs[chosen].cook_time_ms) {
                    chosen = i;
                }
            }
            // For FCFS, jobs are already sorted by arrival_ms then id, so first match wins.
        }

        int start_time = std::max(current_time, jobs[chosen].arrival_ms);
        int wait_ms = start_time - jobs[chosen].arrival_ms;
        total_wait_ms += static_cast<double>(wait_ms);
        *min_stove = start_time + jobs[chosen].cook_time_ms;
        done[chosen] = true;
        ++completed;
    }

    return (total_wait_ms / static_cast<double>(n)) / 1000.0;
}

std::vector<DishJobSpec> generateOrderWorkload(int order_count) {
    std::vector<DishJobSpec> jobs;
    int id = 1;
    // Deterministic bursty arrival pattern with alternating slow grill & fast salad dishes
    for (int o = 0; o < order_count; ++o) {
        int arrival_ms = (o / 3) * 900; // 3 orders arrive per rush burst
        const MenuItem& item1 = MENU_CATALOG[(o * 3) % MENU_CATALOG.size()];
        const MenuItem& item2 = MENU_CATALOG[(o * 5 + 2) % MENU_CATALOG.size()];
        jobs.push_back({id++, arrival_ms, item1.cook_time_ms});
        jobs.push_back({id++, arrival_ms, item2.cook_time_ms});
    }
    return jobs;
}

std::vector<SchedulingResult> runSchedulingExperiment() {
    std::vector<SchedulingResult> results;
    for (int orders : {5, 10, 15, 20, 25, 30}) {
        auto workload = generateOrderWorkload(orders);
        double fcfs = simulateAverageWaitSeconds(workload, SchedulingPolicy::FCFS, STOVE_SLOTS);
        double sjf  = simulateAverageWaitSeconds(workload, SchedulingPolicy::SJF, STOVE_SLOTS);
        results.push_back({orders, static_cast<int>(workload.size()), fcfs, sjf});
    }
    return results;
}

} // namespace b3
