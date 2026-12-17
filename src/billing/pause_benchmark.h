#pragma once

#include <vector>

namespace b3 {

struct PauseBenchmarkResult {
    int process_count;
    double killpg_ms;
    double loop_kill_ms;
};

// Runs the Group Feature experiment:
// Forks N real sleeping child processes (N = 2..16), places them in a process group,
// and measures actual wall-clock time to pause/resume via killpg() vs looping kill().
std::vector<PauseBenchmarkResult> runPauseBenchmark();

} // namespace b3
