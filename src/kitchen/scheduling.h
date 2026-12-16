#pragma once

#include <vector>

namespace b3 {

enum class SchedulingPolicy {
    FCFS = 0,
    SJF  = 1
};

struct DishJobSpec {
    int id;
    int arrival_ms;
    int cook_time_ms;
};

struct SchedulingResult {
    int order_count;
    int dish_count;
    double fcfs_avg_wait_s;
    double sjf_avg_wait_s;
};

// Simulates FCFS or non-preemptive SJF across 2 parallel stove slots and returns
// average waiting time in seconds.
double simulateAverageWaitSeconds(std::vector<DishJobSpec> jobs,
                                  SchedulingPolicy policy,
                                  int stove_slots = 2);

// Generates realistic dish workload for N orders (5..30) using MENU_CATALOG cook times.
std::vector<DishJobSpec> generateOrderWorkload(int order_count);

// Runs Member 2 experiment: Number of orders (5..30) vs average waiting time (s).
std::vector<SchedulingResult> runSchedulingExperiment();

} // namespace b3
