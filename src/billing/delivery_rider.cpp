#include "common/common_utils.h"
#include "common/messages.h"

#include <cstdlib>
#include <cstring>
#include <signal.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_running = 1;

void onShutdownSignal(int) {
    g_running = 0;
}

} // namespace

int main(int argc, char* argv[]) {
    int rider_id = 1;
    pid_t requested_pgid = 0;

    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--id") == 0) {
            rider_id = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--pgid") == 0) {
            requested_pgid = static_cast<pid_t>(std::atoi(argv[i + 1]));
        }
    }

    // Join Delivery worker process group so Rush-Hour Pause/Resume affects riders.
    setpgid(0, requested_pgid);

    b3::ignoreSigpipe();
    b3::installSignalHandler(SIGTERM, onShutdownSignal);
    b3::installSignalHandler(SIGINT, onShutdownSignal);

    b3::DeliveryTask task{};
    while (g_running) {
        int r = b3::readExact(STDIN_FILENO, &task, sizeof(task));
        if (r <= 0) {
            break;
        }

        // Simulate delivery travel time (~2.4 s) in 100 ms steps so SIGSTOP pauses cleanly.
        int remaining_ms = 2400;
        while (g_running && remaining_ms > 0) {
            usleep(100000);
            remaining_ms -= 100;
        }
        if (!g_running) break;

        int32_t report[2] = {rider_id, task.order_id};
        if (b3::writeExact(STDOUT_FILENO, report, sizeof(report)) < 0) {
            break;
        }

        // Notify parent biller via SIGUSR1 that delivery is done.
        kill(getppid(), SIGUSR1);
    }

    return 0;
}
