#pragma once

#include <array>
#include <vector>

namespace b3 {

// Resource vector: [Riders, Bikes, Delivery Boxes]
using ResourceVec = std::array<int, 3>;

struct DeadlockExperimentResult {
    int concurrent_requests;
    int bankers_granted;
    int bankers_deadlocks;
    int detection_granted;
    int detection_deadlocks;
};

// Banker's Algorithm safety check. Returns true if a safe sequence exists
// and stores it in safe_sequence (if non-null).
bool isBankersSafe(const std::vector<ResourceVec>& allocation,
                   const std::vector<ResourceVec>& max_need,
                   const ResourceVec& available,
                   std::vector<int>* safe_sequence = nullptr);

// Deadlock Detection algorithm given current Allocation and outstanding Request matrices.
// Returns indices of deadlocked processes.
std::vector<int> detectDeadlockedProcesses(const std::vector<ResourceVec>& allocation,
                                           const std::vector<ResourceVec>& request,
                                           const ResourceVec& available);

// Runs Member 3 experiment: Concurrent delivery requests (2..10) vs deadlocks / requests granted.
std::vector<DeadlockExperimentResult> runDeadlockExperiment();

} // namespace b3
