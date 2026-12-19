#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"
#include "orders/order_queue.h"
#include "orders/page_replacement.h"
#include "synchronization/mutex_utils.h"

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_set>

namespace {

volatile sig_atomic_t g_running = 1;
volatile sig_atomic_t g_alarm_fired = 0;

void handleSigint(int) {
    g_running = 0;
}

void handleSigalrm(int) {
    g_alarm_fired = 1;
}

struct TerminalWorkerProc {
    int id = 0;
    pid_t pid = -1;
    int write_to_worker_fd = -1;
    int read_from_worker_fd = -1;
    bool alive = false;
    int exit_status = 0;
    int64_t draft_created_ms = 0;
    bool has_draft = false;
};

struct DispatcherContext {
    int telemetry_fd = -1;
    int cmd_fd = -1;
    std::string worker_bin;
    pid_t orders_pgid = 0;
    TerminalWorkerProc workers[2];

    b3::BoundedOrderQueue order_queue;
    b3::PosixMutex state_mutex;
    b3::MenuCache menu_cache{4, b3::CachePolicy::LRU};
    std::unordered_set<int> seen_order_ids;
    std::unordered_set<int> occupied_tables;
    int next_order_id = 1001;

    std::atomic<bool> sender_done{false};
    std::atomic<bool> paid_done{false};
};

void emitQueueAndCache(DispatcherContext* ctx) {
    int hits = 0;
    int misses = 0;
    double hr = 0.0;
    int policy = 1;
    {
        b3::MutexGuard guard(ctx->state_mutex);
        hits = ctx->menu_cache.hits();
        misses = ctx->menu_cache.misses();
        hr = ctx->menu_cache.hitRatePercent();
        policy = static_cast<int>(ctx->menu_cache.policy());
    }
    b3::emitTelemetry(ctx->telemetry_fd,
                      "ORDER_STATS|" + std::to_string(ctx->order_queue.size()) + "|" +
                      std::to_string(ctx->order_queue.availableSlots()) + "|" +
                      std::to_string(policy) + "|" + std::to_string(hits) + "|" +
                      std::to_string(misses) + "|" + std::to_string(hr));
}

bool spawnTerminalWorker(DispatcherContext* ctx, int idx) {
    int to_worker[2];
    int from_worker[2];
    if (pipe(to_worker) != 0 || pipe(from_worker) != 0) {
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(to_worker[0]);
        close(to_worker[1]);
        close(from_worker[0]);
        close(from_worker[1]);
        return false;
    }

    if (pid == 0) {
        // Child process: place into Orders worker process group before exec().
        setpgid(0, ctx->orders_pgid);

        dup2(to_worker[0], STDIN_FILENO);
        dup2(from_worker[1], STDOUT_FILENO);

        close(to_worker[0]);
        close(to_worker[1]);
        close(from_worker[0]);
        close(from_worker[1]);
        if (ctx->telemetry_fd >= 0) close(ctx->telemetry_fd);
        if (ctx->cmd_fd >= 0) close(ctx->cmd_fd);

        std::string id_str = std::to_string(idx + 1);
        std::string pgid_str = std::to_string(ctx->orders_pgid);
        char* const argv[] = {
            const_cast<char*>(ctx->worker_bin.c_str()),
            const_cast<char*>("--id"),
            const_cast<char*>(id_str.c_str()),
            const_cast<char*>("--pgid"),
            const_cast<char*>(pgid_str.c_str()),
            nullptr
        };
        execv(ctx->worker_bin.c_str(), argv);
        _exit(127);
    }

    // Parent: setpgid() here too to eliminate the fork/exec race with child setpgid().
    if (ctx->orders_pgid == 0) {
        ctx->orders_pgid = pid;
    }
    setpgid(pid, ctx->orders_pgid);

    close(to_worker[0]);
    close(from_worker[1]);

    auto& w = ctx->workers[idx];
    w.id = idx + 1;
    w.pid = pid;
    w.write_to_worker_fd = to_worker[1];
    w.read_from_worker_fd = from_worker[0];
    w.alive = true;
    w.exit_status = 0;

    std::string proc_name = "terminal_worker_" + std::to_string(w.id);
    b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->orders_pgid,
                          proc_name.c_str(), "Orders", "RUNNING", 0);
    b3::emitLog(ctx->telemetry_fd, "Orders", "FORK_EXEC", pid, "INFO",
                "Started " + proc_name + " in Orders PGID " + std::to_string(ctx->orders_pgid));
    return true;
}

void* inputReaderThread(void* arg) {
    auto* ctx = static_cast<DispatcherContext*>(arg);
    b3::emitLog(ctx->telemetry_fd, "Orders", "THREAD_START", getpid(), "INFO",
                "input_reader_thread started (joinable)");

    while (g_running) {
        struct pollfd fds[2]{};
        int nfds = 0;
        int map_idx[2]{};

        for (int i = 0; i < 2; ++i) {
            if (ctx->workers[i].alive && ctx->workers[i].read_from_worker_fd >= 0) {
                fds[nfds].fd = ctx->workers[i].read_from_worker_fd;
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
            if (fds[p].revents & (POLLIN | POLLHUP)) {
                int widx = map_idx[p];
                b3::OrderMessage msg{};
                int r = b3::readExact(fds[p].fd, &msg, sizeof(msg));
                if (r == 1) {
                    bool duplicate = false;
                    {
                        b3::MutexGuard guard(ctx->state_mutex);
                        if (ctx->seen_order_ids.count(msg.order_id)) {
                            duplicate = true;
                        } else {
                            ctx->seen_order_ids.insert(msg.order_id);
                            if (!msg.is_takeaway) {
                                ctx->occupied_tables.insert(msg.table_no);
                            }
                            for (int i = 0; i < msg.item_count; ++i) {
                                ctx->menu_cache.access(msg.items[i].item_id);
                            }
                        }
                    }

                    if (duplicate) {
                        b3::emitLog(ctx->telemetry_fd, "Orders", "DUPLICATE_BLOCKED", getpid(), "WARN",
                                    "Ignored duplicate order #" + std::to_string(msg.order_id));
                        continue;
                    }

                    int total_cents = 0;
                    for (int i = 0; i < msg.item_count; ++i) {
                        total_cents += msg.items[i].qty * msg.items[i].unit_price_cents;
                    }

                    if (ctx->order_queue.push(msg)) {
                        b3::emitTelemetry(ctx->telemetry_fd,
                                          "ORDER|" + std::to_string(msg.order_id) + "|" +
                                          std::to_string(msg.table_no) + "|" +
                                          std::to_string(msg.terminal_id) + "|" +
                                          std::to_string(msg.is_takeaway) + "|" +
                                          std::to_string(msg.item_count) + "|" +
                                          std::to_string(total_cents) + "|QUEUED");
                        emitQueueAndCache(ctx);
                    }
                } else if (r == 0) {
                    close(ctx->workers[widx].read_from_worker_fd);
                    ctx->workers[widx].read_from_worker_fd = -1;
                }
            }
        }
    }

    return nullptr;
}

int openFifoWriterNonBlockingRetry(const char* path) {
    while (g_running) {
        int fd = open(path, O_WRONLY | O_NONBLOCK);
        if (fd >= 0) {
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
            }
            return fd;
        }
        if (errno != ENXIO && errno != EINTR) {
            return -1;
        }
        usleep(50000);
    }
    return -1;
}

void* senderThread(void* arg) {
    auto* ctx = static_cast<DispatcherContext*>(arg);
    b3::emitLog(ctx->telemetry_fd, "Orders", "THREAD_START", getpid(), "INFO",
                "sender_thread started (PTHREAD_CREATE_DETACHED)");

    int orders_fd = openFifoWriterNonBlockingRetry(b3::FIFO_ORDERS);
    if (orders_fd < 0) {
        ctx->sender_done = true;
        return nullptr;
    }

    b3::OrderMessage msg{};
    while (g_running && ctx->order_queue.pop(msg)) {
        // Mask SIGINT with sigprocmask() while writing an order to /tmp/b3_orders.
        if (b3::writeWithSigintMasked(orders_fd, &msg, sizeof(msg)) < 0) {
            b3::emitLog(ctx->telemetry_fd, "Orders", "FIFO_ERROR", getpid(), "ERROR",
                        "Failed writing order #" + std::to_string(msg.order_id) +
                        " to /tmp/b3_orders (" + std::strerror(errno) + ")");
            if (errno == EPIPE) {
                close(orders_fd);
                orders_fd = openFifoWriterNonBlockingRetry(b3::FIFO_ORDERS);
                if (orders_fd < 0) break;
            }
            continue;
        }

        b3::emitTelemetry(ctx->telemetry_fd,
                          "ORDER_STATUS|" + std::to_string(msg.order_id) + "|SENT_TO_KITCHEN");
        b3::emitLog(ctx->telemetry_fd, "Orders", "FIFO_WRITE", getpid(), "INFO",
                    "Sent order #" + std::to_string(msg.order_id) + " to /tmp/b3_orders");
        emitQueueAndCache(ctx);
    }

    if (orders_fd >= 0) close(orders_fd);
    ctx->sender_done = true;
    return nullptr;
}

void* paidReaderThread(void* arg) {
    auto* ctx = static_cast<DispatcherContext*>(arg);
    int paid_fd = -1;

    while (g_running) {
        if (paid_fd < 0) {
            paid_fd = open(b3::FIFO_PAID, O_RDONLY);
            if (paid_fd < 0) {
                if (errno == EINTR && !g_running) break;
                usleep(50000);
                continue;
            }
        }

        b3::PaidMessage paid{};
        int r = b3::readExact(paid_fd, &paid, sizeof(paid));
        if (r == 1) {
            {
                b3::MutexGuard guard(ctx->state_mutex);
                ctx->occupied_tables.erase(paid.table_no);
            }
            b3::emitTelemetry(ctx->telemetry_fd,
                              "PAID_ACK|" + std::to_string(paid.order_id) + "|" +
                              std::to_string(paid.table_no) + "|" +
                              std::to_string(paid.total_paid_cents) + "|" +
                              std::to_string(paid.delivered));
            b3::emitLog(ctx->telemetry_fd, "Orders", "FIFO_READ", getpid(), "INFO",
                        "Payment confirmed for order #" + std::to_string(paid.order_id) +
                        " (table " + std::to_string(paid.table_no) + " freed)");
        } else if (r == 0) {
            close(paid_fd);
            paid_fd = -1;
            usleep(50000);
        } else {
            if (!g_running) break;
            close(paid_fd);
            paid_fd = -1;
            usleep(50000);
        }
    }

    if (paid_fd >= 0) close(paid_fd);
    ctx->paid_done = true;
    return nullptr;
}

void handleGuiOrCliLine(DispatcherContext* ctx, const std::string& line) {
    if (line.rfind("SUBMIT|", 0) == 0) {
        // Format: SUBMIT|<terminal_id>|<table>|<takeaway>|<items>|<address>
        std::stringstream ss(line);
        std::string cmd, s_term, s_table, s_takeaway, s_items, s_addr;
        std::getline(ss, cmd, '|');
        std::getline(ss, s_term, '|');
        std::getline(ss, s_table, '|');
        std::getline(ss, s_takeaway, '|');
        std::getline(ss, s_items, '|');
        std::getline(ss, s_addr);

        int term_id = std::atoi(s_term.c_str());
        int idx = (term_id == 2) ? 1 : 0;

        if (!ctx->workers[idx].alive || ctx->workers[idx].write_to_worker_fd < 0) {
            b3::emitLog(ctx->telemetry_fd, "Orders", "WORKER_DOWN", getpid(), "ERROR",
                        "Cannot submit: terminal_worker_" + std::to_string(idx + 1) + " is DOWN");
            return;
        }

        int oid = 0;
        {
            b3::MutexGuard guard(ctx->state_mutex);
            oid = ctx->next_order_id++;
            ctx->workers[idx].has_draft = false;
        }

        std::string worker_line = "ORDER|" + std::to_string(oid) + "|" + s_table + "|" +
                                  s_takeaway + "|" + s_items + "|" + s_addr + "\n";
        if (b3::writeExact(ctx->workers[idx].write_to_worker_fd,
                           worker_line.data(), worker_line.size()) < 0) {
            b3::emitLog(ctx->telemetry_fd, "Orders", "PIPE_ERROR", getpid(), "ERROR",
                        "Broken pipe writing to terminal_worker_" + std::to_string(idx + 1));
        }
    } else if (line.rfind("DRAFT|", 0) == 0) {
        int term_id = std::atoi(line.c_str() + 6);
        int idx = (term_id == 2) ? 1 : 0;
        ctx->workers[idx].has_draft = true;
        ctx->workers[idx].draft_created_ms = b3::nowMs();
    } else if (line.rfind("POLICY|", 0) == 0) {
        std::string pol = line.substr(7);
        {
            b3::MutexGuard guard(ctx->state_mutex);
            ctx->menu_cache.setPolicy(pol == "FIFO" ? b3::CachePolicy::FIFO : b3::CachePolicy::LRU);
        }
        b3::emitLog(ctx->telemetry_fd, "Orders", "CACHE_POLICY", getpid(), "INFO",
                    "Switched menu cache policy to " + pol);
        emitQueueAndCache(ctx);
    } else if (line == "SHUTDOWN") {
        g_running = 0;
    }
}

void reapTerminalWorkers(DispatcherContext* ctx) {
    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i = 0; i < 2; ++i) {
            if (ctx->workers[i].pid == pid && ctx->workers[i].alive) {
                ctx->workers[i].alive = false;
                ctx->workers[i].exit_status = WIFEXITED(status) ? WEXITSTATUS(status)
                                                                : (128 + WTERMSIG(status));
                if (ctx->workers[i].write_to_worker_fd >= 0) {
                    close(ctx->workers[i].write_to_worker_fd);
                    ctx->workers[i].write_to_worker_fd = -1;
                }
                std::string proc_name = "terminal_worker_" + std::to_string(i + 1);
                b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->orders_pgid,
                                      proc_name.c_str(), "Orders", "DOWN",
                                      ctx->workers[i].exit_status);
                b3::emitLog(ctx->telemetry_fd, "Orders", "WAITPID_REAP", pid, "WARN",
                            "Reaped " + proc_name + " (exit/sig=" +
                            std::to_string(ctx->workers[i].exit_status) + ")");
            }
        }
    }
}

} // namespace

int main(int argc, char* argv[]) {
    DispatcherContext ctx;
    ctx.worker_bin = b3::resolveSiblingBinary(argv[0], "terminal_worker");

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
    b3::installSignalHandler(SIGALRM, handleSigalrm);

    b3::ensureFifo(b3::FIFO_ORDERS);
    b3::ensureFifo(b3::FIFO_PAID);

    b3::emitProcessStatus(ctx.telemetry_fd, getpid(), getppid(), getpgrp(),
                          "order_dispatcher", "Orders", "RUNNING", 0);

    if (!spawnTerminalWorker(&ctx, 0) || !spawnTerminalWorker(&ctx, 1)) {
        b3::emitLog(ctx.telemetry_fd, "Orders", "ERROR", getpid(), "ERROR",
                    "Failed to fork+exec terminal_worker processes");
        return 1;
    }

    // Tell GUI the Orders worker PGID so global Pause/Resume can target it.
    b3::emitTelemetry(ctx.telemetry_fd, "PGID|ORDERS|" + std::to_string(ctx.orders_pgid));

    pthread_t reader_tid{};
    pthread_t paid_tid{};
    pthread_t sender_tid{};

    pthread_create(&reader_tid, nullptr, inputReaderThread, &ctx);
    pthread_create(&paid_tid, nullptr, paidReaderThread, &ctx);

    // Sender thread uses PTHREAD_CREATE_DETACHED as required by Member 1 spec.
    pthread_attr_t detached_attr{};
    pthread_attr_init(&detached_attr);
    pthread_attr_setdetachstate(&detached_attr, PTHREAD_CREATE_DETACHED);
    pthread_create(&sender_tid, &detached_attr, senderThread, &ctx);
    pthread_attr_destroy(&detached_attr);

    // Arm 5-second periodic SIGALRM for clearing idle order drafts.
    alarm(b3::DRAFT_IDLE_TIMEOUT_SEC);

    int input_fd = (ctx.cmd_fd >= 0) ? ctx.cmd_fd : STDIN_FILENO;
    std::string pending_line;

    while (g_running) {
        reapTerminalWorkers(&ctx);

        if (g_alarm_fired) {
            g_alarm_fired = 0;
            int64_t now = b3::nowMs();
            for (int i = 0; i < 2; ++i) {
                if (ctx.workers[i].has_draft &&
                    (now - ctx.workers[i].draft_created_ms) >= b3::DRAFT_IDLE_TIMEOUT_SEC * 1000LL) {
                    ctx.workers[i].has_draft = false;
                    b3::emitTelemetry(ctx.telemetry_fd,
                                      "DRAFT_CLEARED|" + std::to_string(i + 1));
                    b3::emitLog(ctx.telemetry_fd, "Orders", "SIGALRM", getpid(), "INFO",
                                "Cleared idle order draft on Terminal " + std::to_string(i + 1));
                }
            }
            alarm(b3::DRAFT_IDLE_TIMEOUT_SEC);
        }

        struct pollfd pfd{};
        pfd.fd = input_fd;
        pfd.events = POLLIN;
        int rc = poll(&pfd, 1, 100);
        if (rc > 0 && (pfd.revents & POLLIN)) {
            char buf[512];
            ssize_t n = read(input_fd, buf, sizeof(buf));
            if (n > 0) {
                pending_line.append(buf, static_cast<size_t>(n));
                size_t pos;
                while ((pos = pending_line.find('\n')) != std::string::npos) {
                    std::string line = pending_line.substr(0, pos);
                    pending_line.erase(0, pos + 1);
                    if (!line.empty()) {
                        handleGuiOrCliLine(&ctx, line);
                    }
                }
            } else if (n == 0) {
                if (ctx.cmd_fd >= 0) {
                    g_running = 0;
                }
            }
        } else if (rc > 0 && (pfd.revents & POLLHUP)) {
            if (ctx.cmd_fd >= 0) {
                g_running = 0;
            }
        }
    }

    // Clean shutdown: terminate children, wake threads, reap children, unlink FIFOs.
    ctx.order_queue.close();
    for (int i = 0; i < 2; ++i) {
        if (ctx.workers[i].write_to_worker_fd >= 0) {
            const char* quit_cmd = "QUIT\n";
            (void)b3::writeExact(ctx.workers[i].write_to_worker_fd, quit_cmd, 5);
            close(ctx.workers[i].write_to_worker_fd);
            ctx.workers[i].write_to_worker_fd = -1;
        }
        if (ctx.workers[i].alive && ctx.workers[i].pid > 0) {
            kill(ctx.workers[i].pid, SIGCONT); // Ensure paused worker can exit
            kill(ctx.workers[i].pid, SIGTERM);
        }
    }

    for (int i = 0; i < 2; ++i) {
        if (ctx.workers[i].pid > 0) {
            int st = 0;
            waitpid(ctx.workers[i].pid, &st, 0);
        }
    }

    // Interrupt blocking reads in joinable threads before joining
    pthread_kill(reader_tid, SIGINT);
    pthread_kill(paid_tid, SIGINT);
    pthread_join(reader_tid, nullptr);
    pthread_join(paid_tid, nullptr);

    for (int wait_i = 0; wait_i < 20 && !ctx.sender_done; ++wait_i) {
        usleep(25000);
    }

    unlink(b3::FIFO_ORDERS);
    b3::emitLog(ctx.telemetry_fd, "Orders", "SHUTDOWN", getpid(), "INFO",
                "order_dispatcher exited cleanly; /tmp/b3_orders unlinked");
    return 0;
}
