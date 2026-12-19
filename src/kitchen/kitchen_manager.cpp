#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"
#include "kitchen/scheduling.h"
#include "synchronization/mutex_utils.h"
#include "synchronization/semaphore_utils.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits.h>
#include <map>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace {

volatile sig_atomic_t g_running = 1;
volatile sig_atomic_t g_sigchld_received = 0;

void handleSigint(int) {
    g_running = 0;
}

void handleSigchld(int) {
    g_sigchld_received = 1;
}

struct StationProc {
    b3::StationType type = b3::STATION_GRILL;
    std::string name;
    pid_t pid = -1;
    int to_station_fd = -1;
    int from_station_fd = -1;
    bool alive = false;
    int exit_status = 0;
};

struct ActiveOrderState {
    int order_id = 0;
    int table_no = 0;
    int is_takeaway = 0;
    int total_dishes = 0;
    int completed_dishes = 0;
    int total_prep_ms = 0;
    int subtotal_cents = 0;
    int64_t arrived_ms = 0;
    char address[64]{};
};

struct KitchenContext {
    int telemetry_fd = -1;
    int cmd_fd = -1;
    std::string station_bin;
    pid_t kitchen_pgid = 0;
    StationProc stations[2];
    std::atomic<int> in_flight_on_station[2]{};

    b3::PosixMutex dish_mutex;
    b3::PosixSemaphore dish_avail_sem{0};
    b3::PosixSemaphore stove_sem{b3::STOVE_SLOTS}; // 2 free stove slots

    std::vector<b3::DishTicket> dish_queue;
    b3::SchedulingPolicy policy = b3::SchedulingPolicy::SJF;
    std::map<int, ActiveOrderState> orders;

    int ready_fifo_fd = -1;
    b3::PosixMutex ready_fifo_mutex;

    std::atomic<int> orders_pgid{0};
    std::atomic<int> delivery_pgid{0};
};

const char* stationLabel(int station_type) {
    return (station_type == b3::STATION_SALAD) ? "Salad" : "Grill";
}

bool spawnStation(KitchenContext* ctx, int idx, b3::StationType type, const char* arg_name) {
    int to_st[2];
    int from_st[2];
    if (pipe(to_st) != 0 || pipe(from_st) != 0) {
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(to_st[0]);
        close(to_st[1]);
        close(from_st[0]);
        close(from_st[1]);
        return false;
    }

    if (pid == 0) {
        setpgid(0, ctx->kitchen_pgid);
        dup2(to_st[0], STDIN_FILENO);
        dup2(from_st[1], STDOUT_FILENO);

        close(to_st[0]);
        close(to_st[1]);
        close(from_st[0]);
        close(from_st[1]);
        if (ctx->telemetry_fd >= 0) close(ctx->telemetry_fd);
        if (ctx->cmd_fd >= 0) close(ctx->cmd_fd);

        std::string pgid_str = std::to_string(ctx->kitchen_pgid);
        char* const argv[] = {
            const_cast<char*>(ctx->station_bin.c_str()),
            const_cast<char*>("--station"),
            const_cast<char*>(arg_name),
            const_cast<char*>("--pgid"),
            const_cast<char*>(pgid_str.c_str()),
            nullptr
        };
        execv(ctx->station_bin.c_str(), argv);
        _exit(127);
    }

    if (ctx->kitchen_pgid == 0) {
        ctx->kitchen_pgid = pid;
    }
    setpgid(pid, ctx->kitchen_pgid);

    close(to_st[0]);
    close(from_st[1]);

    auto& st = ctx->stations[idx];
    st.type = type;
    st.name = std::string("cook_station_") + arg_name;
    st.pid = pid;
    st.to_station_fd = to_st[1];
    st.from_station_fd = from_st[0];
    st.alive = true;
    st.exit_status = 0;

    b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->kitchen_pgid,
                          st.name.c_str(), "Kitchen", "RUNNING", 0);
    b3::emitLog(ctx->telemetry_fd, "Kitchen", "FORK_EXEC", pid, "INFO",
                "Started " + st.name + " in Kitchen PGID " + std::to_string(ctx->kitchen_pgid));
    return true;
}

int openFifoWriterNonBlockingRetry(const char* path) {
    while (g_running) {
        int fd = open(path, O_WRONLY | O_NONBLOCK);
        if (fd >= 0) {
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
            return fd;
        }
        if (errno != ENXIO && errno != EINTR) return -1;
        usleep(50000);
    }
    return -1;
}

void emitKitchenStats(KitchenContext* ctx) {
    int grill_q = 0;
    int salad_q = 0;
    {
        b3::MutexGuard guard(ctx->dish_mutex);
        for (const auto& t : ctx->dish_queue) {
            if (t.station_type == b3::STATION_SALAD) ++salad_q;
            else ++grill_q;
        }
    }
    b3::emitTelemetry(ctx->telemetry_fd,
                      "KITCHEN_STATS|" + std::to_string(grill_q) + "|" +
                      std::to_string(salad_q) + "|" +
                      std::to_string(ctx->stove_sem.value()) + "|" +
                      std::to_string(static_cast<int>(ctx->policy)));
}

void* dispatcherThread(void* arg) {
    auto* ctx = static_cast<KitchenContext*>(arg);
    b3::emitLog(ctx->telemetry_fd, "Kitchen", "THREAD_START", getpid(), "INFO",
                "dispatcher_thread started (reading /tmp/b3_orders)");

    int orders_fd = -1;
    while (g_running) {
        if (orders_fd < 0) {
            orders_fd = open(b3::FIFO_ORDERS, O_RDONLY);
            if (orders_fd < 0) {
                if (errno == EINTR && !g_running) break;
                usleep(50000);
                continue;
            }
        }

        b3::OrderMessage order{};
        int r = b3::readExact(orders_fd, &order, sizeof(order));
        if (r == 0) {
            close(orders_fd);
            orders_fd = -1;
            usleep(50000);
            continue;
        }
        if (r < 0) {
            if (!g_running) break;
            close(orders_fd);
            orders_fd = -1;
            usleep(50000);
            continue;
        }

        if (!b3::isValidOrder(order)) {
            b3::emitLog(ctx->telemetry_fd, "Kitchen", "INVALID_MSG", getpid(), "WARN",
                        "Dropped malformed OrderMessage from /tmp/b3_orders");
            continue;
        }

        ActiveOrderState st{};
        st.order_id = order.order_id;
        st.table_no = order.table_no;
        st.is_takeaway = order.is_takeaway;
        st.arrived_ms = b3::nowMs();
        std::snprintf(st.address, sizeof(st.address), "%s", order.address);

        std::vector<b3::DishTicket> new_tickets;
        int seq = 1;
        for (int i = 0; i < order.item_count; ++i) {
            const b3::MenuItem* item = b3::findMenuItem(order.items[i].item_id);
            if (!item) continue;
            st.subtotal_cents += order.items[i].qty * item->price_cents;

            for (int q = 0; q < order.items[i].qty; ++q) {
                b3::DishTicket ticket{};
                ticket.order_id = order.order_id;
                ticket.dish_seq = seq++;
                ticket.station_type = item->station;
                ticket.cook_time_ms = item->cook_time_ms;
                ticket.item_id = item->id;
                std::snprintf(ticket.item_name, sizeof(ticket.item_name), "%s", item->name);
                new_tickets.push_back(ticket);
            }
        }
        st.total_dishes = static_cast<int>(new_tickets.size());

        {
            b3::MutexGuard guard(ctx->dish_mutex);
            ctx->orders[order.order_id] = st;
            for (const auto& t : new_tickets) {
                ctx->dish_queue.push_back(t);
            }
        }

        for (size_t i = 0; i < new_tickets.size(); ++i) {
            ctx->dish_avail_sem.post();
        }

        b3::emitLog(ctx->telemetry_fd, "Kitchen", "ORDER_SPLIT", getpid(), "INFO",
                    "Order #" + std::to_string(order.order_id) + " split into " +
                    std::to_string(new_tickets.size()) + " dish ticket(s)");
        emitKitchenStats(ctx);
    }

    if (orders_fd >= 0) close(orders_fd);
    return nullptr;
}

void* cookWorkerThread(void* arg) {
    auto* ctx = static_cast<KitchenContext*>(arg);
    size_t stack_sz = 0;
    pthread_attr_t cur_attr{};
    if (pthread_getattr_np(pthread_self(), &cur_attr) == 0) {
        pthread_attr_getstacksize(&cur_attr, &stack_sz);
        pthread_attr_destroy(&cur_attr);
    }
    b3::emitLog(ctx->telemetry_fd, "Kitchen", "THREAD_START", getpid(), "INFO",
                "cook_worker_thread started (custom stack=" +
                std::to_string(stack_sz / 1024) + " KB)");

    while (g_running) {
        if (!ctx->dish_avail_sem.wait()) break;
        if (!g_running) break;

        // Limit concurrent active dishes to 2 stove slots via POSIX semaphore.
        if (!ctx->stove_sem.wait()) break;
        if (!g_running) {
            ctx->stove_sem.post();
            break;
        }

        b3::DishTicket chosen{};
        bool found = false;
        {
            b3::MutexGuard guard(ctx->dish_mutex);
            if (!ctx->dish_queue.empty()) {
                auto it = ctx->dish_queue.begin();
                if (ctx->policy == b3::SchedulingPolicy::SJF) {
                    it = std::min_element(ctx->dish_queue.begin(), ctx->dish_queue.end(),
                                          [](const b3::DishTicket& a, const b3::DishTicket& b) {
                                              return a.cook_time_ms < b.cook_time_ms;
                                          });
                }
                chosen = *it;
                ctx->dish_queue.erase(it);
                found = true;
            }
        }

        if (!found) {
            ctx->stove_sem.post();
            continue;
        }

        int st_idx = (chosen.station_type == b3::STATION_SALAD) ? 1 : 0;
        if (!ctx->stations[st_idx].alive || ctx->stations[st_idx].to_station_fd < 0) {
            // Fallback to the other station if one station was killed with kill -9
            int alt = 1 - st_idx;
            if (ctx->stations[alt].alive && ctx->stations[alt].to_station_fd >= 0) {
                st_idx = alt;
                b3::emitLog(ctx->telemetry_fd, "Kitchen", "REROUTE", getpid(), "WARN",
                            "Primary station down; rerouted dish from order #" +
                            std::to_string(chosen.order_id));
            } else {
                ctx->stove_sem.post();
                b3::emitLog(ctx->telemetry_fd, "Kitchen", "STATION_DOWN", getpid(), "ERROR",
                            "All cooking stations down; dropped dish from order #" +
                            std::to_string(chosen.order_id));
                continue;
            }
        }

        ctx->in_flight_on_station[st_idx].fetch_add(1);
        if (b3::writeExact(ctx->stations[st_idx].to_station_fd, &chosen, sizeof(chosen)) < 0) {
            ctx->in_flight_on_station[st_idx].fetch_sub(1);
            ctx->stove_sem.post();
            continue;
        }

        b3::emitLog(ctx->telemetry_fd, "Kitchen", "DISPATCH_DISH", getpid(), "INFO",
                    "Scheduled (" + std::string(ctx->policy == b3::SchedulingPolicy::SJF ? "SJF" : "FCFS") +
                    ") " + chosen.item_name + " [Order #" + std::to_string(chosen.order_id) +
                    "] -> " + stationLabel(st_idx));
        emitKitchenStats(ctx);
    }

    return nullptr;
}

void* stationReaderThread(void* arg) {
    auto* ctx = static_cast<KitchenContext*>(arg);

    while (g_running) {
        struct pollfd fds[2]{};
        int nfds = 0;
        int map_idx[2]{};
        for (int i = 0; i < 2; ++i) {
            if (ctx->stations[i].alive && ctx->stations[i].from_station_fd >= 0) {
                fds[nfds].fd = ctx->stations[i].from_station_fd;
                fds[nfds].events = POLLIN;
                map_idx[nfds] = i;
                ++nfds;
            }
        }
        if (nfds == 0) {
            usleep(50000);
            continue;
        }

        int rc = poll(fds, nfds, 100);
        if (rc <= 0) continue;

        for (int p = 0; p < nfds; ++p) {
            if (!(fds[p].revents & (POLLIN | POLLHUP))) continue;
            int idx = map_idx[p];
            b3::DishCompletion comp{};
            int r = b3::readExact(fds[p].fd, &comp, sizeof(comp));
            if (r == 0) {
                close(ctx->stations[idx].from_station_fd);
                ctx->stations[idx].from_station_fd = -1;
                // Release any stove slot held by a killed station so capacity isn't leaked
                int leaked = ctx->in_flight_on_station[idx].exchange(0);
                for (int k = 0; k < leaked; ++k) {
                    ctx->stove_sem.post();
                }
                continue;
            }
            if (r < 0) continue;

            if (comp.status == 0) {
                b3::emitTelemetry(ctx->telemetry_fd,
                                  "DISH|" + std::to_string(comp.order_id) + "|" +
                                  std::to_string(comp.dish_seq) + "|" +
                                  stationLabel(comp.station_type) + "|" +
                                  comp.item_name + "|" +
                                  std::to_string(comp.cook_time_ms) + "|COOKING");
                continue;
            }

            // Dish finished: release stove slot semaphore!
            if (ctx->in_flight_on_station[idx].load() > 0) {
                ctx->in_flight_on_station[idx].fetch_sub(1);
            }
            ctx->stove_sem.post();

            b3::emitTelemetry(ctx->telemetry_fd,
                              "DISH|" + std::to_string(comp.order_id) + "|" +
                              std::to_string(comp.dish_seq) + "|" +
                              stationLabel(comp.station_type) + "|" +
                              comp.item_name + "|" +
                              std::to_string(comp.cook_time_ms) + "|DONE");

            bool order_ready = false;
            b3::ReadyOrderMessage ready_msg{};
            int wait_ms = 0;
            {
                b3::MutexGuard guard(ctx->dish_mutex);
                auto it = ctx->orders.find(comp.order_id);
                if (it != ctx->orders.end()) {
                    it->second.completed_dishes++;
                    it->second.total_prep_ms += comp.cook_time_ms;
                    if (it->second.completed_dishes >= it->second.total_dishes) {
                        order_ready = true;
                        wait_ms = static_cast<int>(b3::nowMs() - it->second.arrived_ms);
                        ready_msg.order_id = it->second.order_id;
                        ready_msg.table_no = it->second.table_no;
                        ready_msg.is_takeaway = it->second.is_takeaway;
                        ready_msg.dishes_ready = it->second.total_dishes;
                        ready_msg.total_prep_ms = it->second.total_prep_ms;
                        ready_msg.subtotal_cents = it->second.subtotal_cents;
                        std::snprintf(ready_msg.address, sizeof(ready_msg.address),
                                      "%s", it->second.address);
                        ctx->orders.erase(it);
                    }
                }
            }

            emitKitchenStats(ctx);

            if (order_ready) {
                b3::MutexGuard fguard(ctx->ready_fifo_mutex);
                if (ctx->ready_fifo_fd < 0) {
                    ctx->ready_fifo_fd = openFifoWriterNonBlockingRetry(b3::FIFO_READY);
                }
                if (ctx->ready_fifo_fd >= 0) {
                    if (b3::writeExact(ctx->ready_fifo_fd, &ready_msg, sizeof(ready_msg)) < 0) {
                        b3::emitLog(ctx->telemetry_fd, "Kitchen", "FIFO_ERROR", getpid(), "ERROR",
                                    "Failed writing ready order #" +
                                    std::to_string(ready_msg.order_id) + " to /tmp/b3_ready");
                        close(ctx->ready_fifo_fd);
                        ctx->ready_fifo_fd = -1;
                    } else {
                        b3::emitTelemetry(ctx->telemetry_fd,
                                          "ORDER_READY|" + std::to_string(ready_msg.order_id) + "|" +
                                          std::to_string(ready_msg.table_no) + "|" +
                                          std::to_string(wait_ms));
                        b3::emitLog(ctx->telemetry_fd, "Kitchen", "FIFO_WRITE", getpid(), "INFO",
                                    "Order #" + std::to_string(ready_msg.order_id) +
                                    " ready (wait=" + std::to_string(wait_ms) + " ms) -> /tmp/b3_ready");
                    }
                }
            }
        }
    }

    return nullptr;
}

void* ctlListenerThread(void* arg) {
    auto* ctx = static_cast<KitchenContext*>(arg);
    int ctl_fd = -1;

    while (g_running) {
        if (ctl_fd < 0) {
            ctl_fd = open(b3::FIFO_CTL, O_RDONLY);
            if (ctl_fd < 0) {
                if (errno == EINTR && !g_running) break;
                usleep(50000);
                continue;
            }
        }

        b3::ControlCommand cmd{};
        int r = b3::readExact(ctl_fd, &cmd, sizeof(cmd));
        if (r == 0) {
            close(ctl_fd);
            ctl_fd = -1;
            usleep(50000);
            continue;
        }
        if (r < 0) {
            if (!g_running) break;
            close(ctl_fd);
            ctl_fd = -1;
            continue;
        }

        int sig = (cmd.action == b3::CTL_PAUSE) ? SIGSTOP
                : (cmd.action == b3::CTL_RESUME) ? SIGCONT
                : 0;
        if (sig != 0) {
            int opg = cmd.orders_pgid > 0 ? cmd.orders_pgid : ctx->orders_pgid.load();
            int kpg = cmd.kitchen_pgid > 0 ? cmd.kitchen_pgid : static_cast<int>(ctx->kitchen_pgid);
            int dpg = cmd.delivery_pgid > 0 ? cmd.delivery_pgid : ctx->delivery_pgid.load();

            if (opg > 0) killpg(opg, sig);
            if (kpg > 0) killpg(kpg, sig);
            if (dpg > 0) killpg(dpg, sig);

            const char* state_str = (sig == SIGSTOP) ? "PAUSED" : "RUNNING";
            b3::emitTelemetry(ctx->telemetry_fd, std::string("PAUSE_STATE|") + state_str);
            b3::emitLog(ctx->telemetry_fd, "Kitchen", "KILLPG", getpid(), "INFO",
                        std::string("Sent ") + (sig == SIGSTOP ? "SIGSTOP" : "SIGCONT") +
                        " via killpg() to PGIDs [" + std::to_string(opg) + ", " +
                        std::to_string(kpg) + ", " + std::to_string(dpg) + "]");
        } else if (cmd.action == b3::CTL_SHUTDOWN) {
            g_running = 0;
        }
    }

    if (ctl_fd >= 0) close(ctl_fd);
    return nullptr;
}

void reapCookStations(KitchenContext* ctx) {
    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i = 0; i < 2; ++i) {
            if (ctx->stations[i].pid == pid && ctx->stations[i].alive) {
                ctx->stations[i].alive = false;
                ctx->stations[i].exit_status = WIFEXITED(status) ? WEXITSTATUS(status)
                                                                 : (128 + WTERMSIG(status));
                if (ctx->stations[i].to_station_fd >= 0) {
                    close(ctx->stations[i].to_station_fd);
                    ctx->stations[i].to_station_fd = -1;
                }
                b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->kitchen_pgid,
                                      ctx->stations[i].name.c_str(), "Kitchen", "DOWN",
                                      ctx->stations[i].exit_status);
                b3::emitLog(ctx->telemetry_fd, "Kitchen", "SIGCHLD_REAP", pid, "WARN",
                            "SIGCHLD reaped " + ctx->stations[i].name + " (status=" +
                            std::to_string(ctx->stations[i].exit_status) + ")");
            }
        }
    }
}

void handleCmdLine(KitchenContext* ctx, const std::string& line) {
    if (line.rfind("SCHED|", 0) == 0) {
        std::string pol = line.substr(6);
        {
            b3::MutexGuard guard(ctx->dish_mutex);
            ctx->policy = (pol == "FCFS") ? b3::SchedulingPolicy::FCFS
                                          : b3::SchedulingPolicy::SJF;
        }
        b3::emitLog(ctx->telemetry_fd, "Kitchen", "SCHED_POLICY", getpid(), "INFO",
                    "Switched kitchen scheduling algorithm to " + pol);
        emitKitchenStats(ctx);
    } else if (line == "SHUTDOWN") {
        g_running = 0;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    KitchenContext ctx;
    ctx.station_bin = b3::resolveSiblingBinary(argv[0], "cook_station");

    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], "--telemetry-fd") == 0) {
            ctx.telemetry_fd = std::atoi(argv[i + 1]);
        } else if (std::strcmp(argv[i], "--cmd-fd") == 0) {
            ctx.cmd_fd = std::atoi(argv[i + 1]);
        }
    }

    b3::ignoreSigpipe();
    b3::installSignalHandler(SIGINT, handleSigint);
    b3::installSignalHandler(SIGTERM, handleSigint);
    b3::installSignalHandler(SIGCHLD, handleSigchld);

    b3::ensureFifo(b3::FIFO_ORDERS);
    b3::ensureFifo(b3::FIFO_READY);
    b3::ensureFifo(b3::FIFO_CTL);

    b3::emitProcessStatus(ctx.telemetry_fd, getpid(), getppid(), getpgrp(),
                          "kitchen_manager", "Kitchen", "RUNNING", 0);

    if (!spawnStation(&ctx, 0, b3::STATION_GRILL, "grill") ||
        !spawnStation(&ctx, 1, b3::STATION_SALAD, "salad")) {
        b3::emitLog(ctx.telemetry_fd, "Kitchen", "ERROR", getpid(), "ERROR",
                    "Failed to fork+exec cook_station processes");
        return 1;
    }

    b3::emitTelemetry(ctx.telemetry_fd, "PGID|KITCHEN|" + std::to_string(ctx.kitchen_pgid));

    pthread_t disp_tid{};
    pthread_t cook_tid{};
    pthread_t station_tid{};
    pthread_t ctl_tid{};

    pthread_create(&disp_tid, nullptr, dispatcherThread, &ctx);
    pthread_create(&station_tid, nullptr, stationReaderThread, &ctx);
    pthread_create(&ctl_tid, nullptr, ctlListenerThread, &ctx);

    // Cook worker thread uses explicit non-default stack size (2 MB) per Member 2 spec.
    pthread_attr_t cook_attr{};
    pthread_attr_init(&cook_attr);
    size_t custom_stack = 2 * 1024 * 1024;
    if (custom_stack < static_cast<size_t>(PTHREAD_STACK_MIN)) {
        custom_stack = static_cast<size_t>(PTHREAD_STACK_MIN);
    }
    pthread_attr_setstacksize(&cook_attr, custom_stack);
    pthread_create(&cook_tid, &cook_attr, cookWorkerThread, &ctx);
    pthread_attr_destroy(&cook_attr);

    int input_fd = (ctx.cmd_fd >= 0) ? ctx.cmd_fd : STDIN_FILENO;
    std::string pending;

    while (g_running) {
        if (g_sigchld_received) {
            g_sigchld_received = 0;
            reapCookStations(&ctx);
        }

        struct pollfd pfd{};
        pfd.fd = input_fd;
        pfd.events = POLLIN;
        int rc = poll(&pfd, 1, 100);
        if (rc > 0 && (pfd.revents & POLLIN)) {
            char buf[256];
            ssize_t n = read(input_fd, buf, sizeof(buf));
            if (n > 0) {
                pending.append(buf, static_cast<size_t>(n));
                size_t pos;
                while ((pos = pending.find('\n')) != std::string::npos) {
                    std::string line = pending.substr(0, pos);
                    pending.erase(0, pos + 1);
                    if (!line.empty()) handleCmdLine(&ctx, line);
                }
            } else if (n == 0 && ctx.cmd_fd >= 0) {
                g_running = 0;
            }
        } else if (rc > 0 && (pfd.revents & POLLHUP) && ctx.cmd_fd >= 0) {
            g_running = 0;
        }
    }

    // Wake blocked semaphores & terminate children
    ctx.dish_avail_sem.post();
    ctx.stove_sem.post();

    for (int i = 0; i < 2; ++i) {
        if (ctx.stations[i].to_station_fd >= 0) {
            close(ctx->stations[i].to_station_fd);
            ctx.stations[i].to_station_fd = -1;
        }
        if (ctx.stations[i].alive && ctx->stations[i].pid > 0) {
            kill(ctx.stations[i].pid, SIGCONT);
            kill(ctx.stations[i].pid, SIGTERM);
        }
    }

    for (int i = 0; i < 2; ++i) {
        if (ctx.stations[i].pid > 0) {
            int st = 0;
            waitpid(ctx.stations[i].pid, &st, 0);
        }
    }

    pthread_kill(disp_tid, SIGINT);
    pthread_kill(cook_tid, SIGINT);
    pthread_kill(station_tid, SIGINT);
    pthread_kill(ctl_tid, SIGINT);

    pthread_join(disp_tid, nullptr);
    pthread_join(cook_tid, nullptr);
    pthread_join(station_tid, nullptr);
    pthread_join(ctl_tid, nullptr);

    {
        b3::MutexGuard fguard(ctx.ready_fifo_mutex);
        if (ctx.ready_fifo_fd >= 0) close(ctx.ready_fifo_fd);
    }

    unlink(b3::FIFO_ORDERS);
    unlink(b3::FIFO_READY);
    unlink(b3::FIFO_CTL);
    b3::emitLog(ctx.telemetry_fd, "Kitchen", "SHUTDOWN", getpid(), "INFO",
                "kitchen_manager exited cleanly; FIFOs unlinked");
    return 0;
}
