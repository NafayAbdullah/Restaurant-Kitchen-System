#include "billing/deadlock_algorithms.h"

namespace b3 {

namespace {

bool lessOrEqual(const ResourceVec& a, const ResourceVec& b) {
    return a[0] <= b[0] && a[1] <= b[1] && a[2] <= b[2];
}

} // namespace

bool isBankersSafe(const std::vector<ResourceVec>& allocation,
                   const std::vector<ResourceVec>& max_need,
                   const ResourceVec& available,
                   std::vector<int>* safe_sequence) {
    const int n = static_cast<int>(allocation.size());
    ResourceVec work = available;
    std::vector<bool> finish(n, false);
    if (safe_sequence) safe_sequence->clear();

    int completed = 0;
    while (completed < n) {
        bool progressed = false;
        for (int i = 0; i < n; ++i) {
            if (finish[i]) continue;
            ResourceVec need{
                max_need[i][0] - allocation[i][0],
                max_need[i][1] - allocation[i][1],
                max_need[i][2] - allocation[i][2]
            };
            if (lessOrEqual(need, work)) {
                work[0] += allocation[i][0];
                work[1] += allocation[i][1];
                work[2] += allocation[i][2];
                finish[i] = true;
                if (safe_sequence) safe_sequence->push_back(i);
                ++completed;
                progressed = true;
            }
        }
        if (!progressed) {
            return false;
        }
    }
    return true;
}

std::vector<int> detectDeadlockedProcesses(const std::vector<ResourceVec>& allocation,
                                           const std::vector<ResourceVec>& request,
                                           const ResourceVec& available) {
    const int n = static_cast<int>(allocation.size());
    ResourceVec work = available;
    std::vector<bool> finish(n, false);

    // Processes holding zero resources cannot participate in a circular wait
    for (int i = 0; i < n; ++i) {
        if (allocation[i][0] == 0 && allocation[i][1] == 0 && allocation[i][2] == 0) {
            finish[i] = true;
        }
    }

    bool progressed = true;
    while (progressed) {
        progressed = false;
        for (int i = 0; i < n; ++i) {
            if (finish[i]) continue;
            if (lessOrEqual(request[i], work)) {
                work[0] += allocation[i][0];
                work[1] += allocation[i][1];
                work[2] += allocation[i][2];
                finish[i] = true;
                progressed = true;
            }
        }
    }

    std::vector<int> deadlocked;
    for (int i = 0; i < n; ++i) {
        if (!finish[i]) {
            deadlocked.push_back(i);
        }
    }
    return deadlocked;
}

std::vector<DeadlockExperimentResult> runDeadlockExperiment() {
    std::vector<DeadlockExperimentResult> results;
    // Pool: 4 Riders, 4 Bikes, 5 Delivery Boxes
    const ResourceVec total_pool{4, 4, 5};

    for (int req_count = 2; req_count <= 10; ++req_count) {
        // Part A: Banker's Algorithm (checks safety before granting each step)
        ResourceVec avail_banker = total_pool;
        std::vector<ResourceVec> alloc_banker(req_count, {0, 0, 0});
        std::vector<ResourceVec> max_banker(req_count);
        for (int i = 0; i < req_count; ++i) {
            max_banker[i] = {
                1 + (i % 2),       // 1..2 riders
                1 + ((i + 1) % 2), // 1..2 bikes
                1 + (i % 3)        // 1..3 boxes
            };
        }

        int bankers_granted = 0;
        // Phase 1 & Phase 2 request steps per delivery
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < req_count; ++i) {
                ResourceVec req{
                    pass == 0 ? 1 : (max_banker[i][0] - alloc_banker[i][0]),
                    pass == 0 ? 1 : (max_banker[i][1] - alloc_banker[i][1]),
                    pass == 0 ? 1 : (max_banker[i][2] - alloc_banker[i][2])
                };
                if (req[0] == 0 && req[1] == 0 && req[2] == 0) continue;
                if (!lessOrEqual(req, avail_banker)) continue;

                // Tentatively allocate and run Banker's safety check
                ResourceVec next_avail{
                    avail_banker[0] - req[0],
                    avail_banker[1] - req[1],
                    avail_banker[2] - req[2]
                };
                alloc_banker[i][0] += req[0];
                alloc_banker[i][1] += req[1];
                alloc_banker[i][2] += req[2];

                if (isBankersSafe(alloc_banker, max_banker, next_avail)) {
                    avail_banker = next_avail;
                    ++bankers_granted;
                } else {
                    // Roll back unsafe allocation
                    alloc_banker[i][0] -= req[0];
                    alloc_banker[i][1] -= req[1];
                    alloc_banker[i][2] -= req[2];
                }
            }
        }

        // Part B: Greedy allocation + Deadlock Detection (grants initial step without safety check)
        ResourceVec avail_det = total_pool;
        std::vector<ResourceVec> alloc_det(req_count, {0, 0, 0});
        std::vector<ResourceVec> pending_det(req_count, {0, 0, 0});
        int detection_granted = 0;

        for (int i = 0; i < req_count; ++i) {
            ResourceVec step1{1, 1, 1};
            if (lessOrEqual(step1, avail_det)) {
                avail_det[0] -= step1[0];
                avail_det[1] -= step1[1];
                avail_det[2] -= step1[2];
                alloc_det[i] = step1;
                ++detection_granted;
            }
            pending_det[i] = {
                max_banker[i][0] - alloc_det[i][0],
                max_banker[i][1] - alloc_det[i][1],
                max_banker[i][2] - alloc_det[i][2]
            };
        }

        auto deadlocked = detectDeadlockedProcesses(alloc_det, pending_det, avail_det);

        results.push_back({
            req_count,
            bankers_granted,
            0, // Banker's algorithm prevents unsafe states -> 0 deadlocks
            detection_granted,
            static_cast<int>(deadlocked.size())
        });
    }

    return results;
}

} // namespace b3
