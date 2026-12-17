#include "billing/pause_benchmark.h"

#include <signal.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vector>

namespace b3 {

namespace {

double elapsedMs(const struct timespec& start, const struct timespec& end) {
    double sec = static_cast<double>(end.tv_sec - start.tv_sec);
    double nsec = static_cast<double>(end.tv_nsec - start.tv_nsec);
    return (sec * 1000.0) + (nsec / 1000000.0);
}

} // namespace

std::vector<PauseBenchmarkResult> runPauseBenchmark() {
    std::vector<PauseBenchmarkResult> results;
    constexpr int kTrials = 10;

    for (int count : {2, 4, 6, 8, 10, 12, 14, 16}) {
        std::vector<pid_t> pids;
        pids.reserve(static_cast<size_t>(count));
        pid_t group_pgid = 0;

        for (int i = 0; i < count; ++i) {
            pid_t pid = fork();
            if (pid == 0) {
                setpgid(0, group_pgid);
                // Dummy worker sleeps until terminated after benchmark
                while (true) {
                    pause();
                }
                _exit(0);
            }
            if (pid > 0) {
                if (group_pgid == 0) group_pgid = pid;
                setpgid(pid, group_pgid);
                pids.push_back(pid);
            }
        }

        // Small settle time so all children enter pause()
        usleep(5000);

        // Measure killpg() approach (averaged over kTrials for accurate sub-ms precision)
        struct timespec t0{}, t1{};
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int t = 0; t < kTrials; ++t) {
            killpg(group_pgid, SIGSTOP);
            killpg(group_pgid, SIGCONT);
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double killpg_avg_ms = elapsedMs(t0, t1) / static_cast<double>(kTrials * 2);

        // Measure individual kill() loop approach
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int t = 0; t < kTrials; ++t) {
            for (pid_t p : pids) {
                kill(p, SIGSTOP);
            }
            for (pid_t p : pids) {
                kill(p, SIGCONT);
            }
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        double loop_kill_avg_ms = elapsedMs(t0, t1) / static_cast<double>(kTrials * 2);

        // Clean up benchmark child processes (reap all with zero zombies)
        for (pid_t p : pids) {
            kill(p, SIGCONT);
            kill(p, SIGKILL);
        }
        for (pid_t p : pids) {
            int status = 0;
            waitpid(p, &status, 0);
        }

        results.push_back({count, killpg_avg_ms, loop_kill_avg_ms});
    }

    return results;
}

} // namespace b3
