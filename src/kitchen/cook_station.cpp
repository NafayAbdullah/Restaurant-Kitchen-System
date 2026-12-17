#include "common/common_utils.h"
#include "common/constants.h"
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
    b3::StationType station = b3::STATION_GRILL;
    pid_t requested_pgid = 0;

    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--station") == 0) {
            if (std::strcmp(argv[i + 1], "salad") == 0) {
                station = b3::STATION_SALAD;
            }
        } else if (std::strcmp(argv[i], "--pgid") == 0) {
            requested_pgid = static_cast<pid_t>(std::atoi(argv[i + 1]));
        }
    }

    // Join the Kitchen worker process group for Rush-Hour SIGSTOP/SIGCONT control.
    setpgid(0, requested_pgid);

    b3::ignoreSigpipe();
    b3::installSignalHandler(SIGTERM, onShutdownSignal);
    b3::installSignalHandler(SIGINT, onShutdownSignal);

    b3::DishTicket ticket{};
    while (g_running) {
        int r = b3::readExact(STDIN_FILENO, &ticket, sizeof(ticket));
        if (r <= 0) {
            break;
        }

        b3::DishCompletion started{};
        started.order_id = ticket.order_id;
        started.dish_seq = ticket.dish_seq;
        started.station_type = station;
        started.cook_time_ms = ticket.cook_time_ms;
        started.worker_pid = getpid();
        started.status = 0; // started
        std::snprintf(started.item_name, sizeof(started.item_name), "%s", ticket.item_name);

        if (b3::writeExact(STDOUT_FILENO, &started, sizeof(started)) < 0) {
            break;
        }

        // Cook in small increments so SIGTERM or SIGSTOP responds naturally without losing work.
        int remaining_ms = ticket.cook_time_ms;
        while (g_running && remaining_ms > 0) {
            int step = remaining_ms > 100 ? 100 : remaining_ms;
            usleep(static_cast<useconds_t>(step * 1000));
            remaining_ms -= step;
        }

        if (!g_running) break;

        b3::DishCompletion done = started;
        done.status = 1; // completed
        if (b3::writeExact(STDOUT_FILENO, &done, sizeof(done)) < 0) {
            break;
        }
    }

    return 0;
}
