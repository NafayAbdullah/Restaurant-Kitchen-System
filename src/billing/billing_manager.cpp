#include "common/common_utils.h"
#include "common/constants.h"
#include "common/messages.h"
#include "synchronization/mutex_utils.h"
#include "synchronization/semaphore_utils.h"

#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <map>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

namespace {

volatile sig_atomic_t g_running = 1;
volatile sig_atomic_t g_sigusr1_count = 0;
int g_sigusr1_pipe[2] = {-1, -1};

void handleSigint(int) {
    g_running = 0;
}

void handleSigusr1(int) {
    ++g_sigusr1_count;
    if (g_sigusr1_pipe[1] >= 0) {
        char b = 1;
        ssize_t ignored = write(g_sigusr1_pipe[1], &b, 1);
        (void)ignored;
    }
}

struct RiderProc {
    int id = 0;
    pid_t pid = -1;
    int to_rider_fd = -1;
    int from_rider_fd = -1;
    bool alive = false;
    bool busy = false;
    int current_order_id = 0;
    int exit_status = 0;
};

struct BillRecord {
    int order_id = 0;
    int table_no = 0;
    int is_takeaway = 0;
    int subtotal_cents = 0;
    int tax_cents = 0;
    int total_cents = 0;
    bool paid = false;
    char address[64]{};
};

struct BillingContext {
    int telemetry_fd = -1;
    int cmd_fd = -1;
    bool auto_pay = false;
    std::string rider_bin;
    pid_t delivery_pgid = 0;
    RiderProc riders[2];

    b3::PosixMutex ledger_mutex;
    b3::PosixSemaphore available_riders{b3::RIDER_SLOTS}; // 2 available riders
    std::map<int, BillRecord> bills;
    int total_revenue_cents = 0;
    int delivered_count = 0;

    b3::PosixMutex delivery_queue_mutex;
    std::deque<b3::DeliveryTask> delivery_queue;
    bool waiting_logged = false;

    int paid_fifo_fd = -1;
    b3::PosixMutex paid_fifo_mutex;

    std::atomic<bool> tracker_done{false};
};

bool spawnRider(BillingContext* ctx, int idx) {
    int to_r[2];
    int from_r[2];
    if (pipe(to_r) != 0 || pipe(from_r) != 0) {
        return false;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(to_r[0]);
        close(to_r[1]);
        close(from_r[0]);
        close(from_r[1]);
        return false;
    }

    if (pid == 0) {
        setpgid(0, ctx->delivery_pgid);
        dup2(to_r[0], STDIN_FILENO);
        dup2(from_r[1], STDOUT_FILENO);

        close(to_r[0]);
        close(to_r[1]);
        close(from_r[0]);
        close(from_r[1]);
        if (ctx->telemetry_fd >= 0) close(ctx->telemetry_fd);
        if (ctx->cmd_fd >= 0) close(ctx->cmd_fd);
        if (g_sigusr1_pipe[0] >= 0) close(g_sigusr1_pipe[0]);
        if (g_sigusr1_pipe[1] >= 0) close(g_sigusr1_pipe[1]);

        std::string id_str = std::to_string(idx + 1);
        std::string pgid_str = std::to_string(ctx->delivery_pgid);
        char* const argv[] = {
            const_cast<char*>(ctx->rider_bin.c_str()),
            const_cast<char*>("--id"),
            const_cast<char*>(id_str.c_str()),
            const_cast<char*>("--pgid"),
            const_cast<char*>(pgid_str.c_str()),
            nullptr
        };
        execv(ctx->rider_bin.c_str(), argv);
        _exit(127);
    }

    if (ctx->delivery_pgid == 0) {
        ctx->delivery_pgid = pid;
    }
    setpgid(pid, ctx->delivery_pgid);

    close(to_r[0]);
    close(from_r[1]);

    auto& r = ctx->riders[idx];
    r.id = idx + 1;
    r.pid = pid;
    r.to_rider_fd = to_r[1];
    r.from_rider_fd = from_r[0];
    r.alive = true;
    r.busy = false;
    r.current_order_id = 0;

    std::string proc_name = "delivery_rider_" + std::to_string(r.id);
    b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->delivery_pgid,
                          proc_name.c_str(), "Billing", "RUNNING", 0);
    b3::emitTelemetry(ctx->telemetry_fd,
                      "RIDER|" + std::to_string(r.id) + "|IDLE|0|" +
                      std::to_string(ctx->available_riders.value()) + "|" +
                      std::to_string(ctx->delivered_count));
    b3::emitLog(ctx->telemetry_fd, "Billing", "FORK_EXEC", pid, "INFO",
                "Started " + proc_name + " in Delivery PGID " + std::to_string(ctx->delivery_pgid));
    return true;
}

int openPaidFifoNonBlockingRetry(const char* path) {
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

void sendPaidConfirmation(BillingContext* ctx, const BillRecord& bill, int delivered) {
    b3::PaidMessage paid{};
    paid.order_id = bill.order_id;
    paid.table_no = bill.table_no;
    paid.total_paid_cents = bill.total_cents;
    paid.is_takeaway = bill.is_takeaway;
    paid.delivered = delivered;

    b3::MutexGuard fguard(ctx->paid_fifo_mutex);
    if (ctx->paid_fifo_fd < 0) {
        ctx->paid_fifo_fd = openPaidFifoNonBlockingRetry(b3::FIFO_PAID);
    }
    if (ctx->paid_fifo_fd >= 0) {
        if (b3::writeExact(ctx->paid_fifo_fd, &paid, sizeof(paid)) < 0) {
            b3::emitLog(ctx->telemetry_fd, "Billing", "FIFO_ERROR", getpid(), "WARN",
                        "EPIPE writing payment confirmation to /tmp/b3_paid");
            close(ctx->paid_fifo_fd);
            ctx->paid_fifo_fd = -1;
        } else {
            b3::emitLog(ctx->telemetry_fd, "Billing", "FIFO_WRITE", getpid(), "INFO",
                        "Sent payment confirmation for order #" + std::to_string(bill.order_id) +
                        " to /tmp/b3_paid");
        }
    }
}

void processPayment(BillingContext* ctx, int order_id) {
    BillRecord copy{};
    int rev = 0;
    bool already_paid = false;
    bool not_found = false;

    {
        b3::MutexGuard guard(ctx->ledger_mutex);
        auto it = ctx->bills.find(order_id);
        if (it == ctx->bills.end()) {
            not_found = true;
        } else if (it->second.paid) {
            already_paid = true;
        } else {
            it->second.paid = true;
            ctx->total_revenue_cents += it->second.total_cents;
            rev = ctx->total_revenue_cents;
            copy = it->second;
        }
    }

    if (not_found) {
        b3::emitLog(ctx->telemetry_fd, "Billing", "PAY_ERROR", getpid(), "WARN",
                    "Bill #" + std::to_string(order_id) + " not found");
        return;
    }
    if (already_paid) {
        b3::emitLog(ctx->telemetry_fd, "Billing", "DUPLICATE_PAY", getpid(), "WARN",
                    "Blocked duplicate payment attempt for order #" + std::to_string(order_id));
        return;
    }

    b3::emitTelemetry(ctx->telemetry_fd,
                      "BILL_PAID|" + std::to_string(copy.order_id) + "|" +
                      std::to_string(rev));
    b3::emitLog(ctx->telemetry_fd, "Billing", "PAYMENT", getpid(), "INFO",
                "Paid order #" + std::to_string(copy.order_id) + " ($" +
                std::to_string(copy.total_cents / 100) + "." +
                (copy.total_cents % 100 < 10 ? "0" : "") +
                std::to_string(copy.total_cents % 100) + ")");

    if (!copy.is_takeaway) {
        sendPaidConfirmation(ctx, copy, 1);
    } else {
        b3::DeliveryTask task{};
        task.order_id = copy.order_id;
        task.table_no = copy.table_no;
        task.total_paid_cents = copy.total_cents;
        std::snprintf(task.address, sizeof(task.address), "%s", copy.address);

        {
            b3::MutexGuard qguard(ctx->delivery_queue_mutex);
            ctx->delivery_queue.push_back(task);
        }
        sendPaidConfirmation(ctx, copy, 0);
    }
}

void* billingThread(void* arg) {
    auto* ctx = static_cast<BillingContext*>(arg);
    b3::emitLog(ctx->telemetry_fd, "Billing", "THREAD_START", getpid(), "INFO",
                "billing_thread started (reading /tmp/b3_ready)");

    int ready_fd = open(b3::FIFO_READY, O_RDONLY);
    if (ready_fd < 0) {
        if (g_running) {
            b3::emitLog(ctx->telemetry_fd, "Billing", "FIFO_ERROR", getpid(), "ERROR",
                        std::string("Failed opening /tmp/b3_ready: ") + std::strerror(errno));
        }
        return nullptr;
    }

    while (g_running) {
        b3::ReadyOrderMessage ready{};
        int r = b3::readExact(ready_fd, &ready, sizeof(ready));
        if (r == 0) {
            // Kitchen closed /tmp/b3_ready cleanly -> log EOF and exit without crashing.
            b3::emitLog(ctx->telemetry_fd, "Billing", "FIFO_EOF", getpid(), "WARN",
                        "EOF on /tmp/b3_ready (writer closed FIFO); stopping billing cleanly");
            g_running = 0;
            break;
        }
        if (r < 0) {
            if (!g_running) break;
            b3::emitLog(ctx->telemetry_fd, "Billing", "FIFO_ERROR", getpid(), "ERROR",
                        std::string("Read error on /tmp/b3_ready: ") + std::strerror(errno));
            g_running = 0;
            break;
        }

        if (!b3::isValidReadyOrder(ready)) {
            b3::emitLog(ctx->telemetry_fd, "Billing", "INVALID_MSG", getpid(), "WARN",
                        "Dropped malformed ReadyOrderMessage");
            continue;
        }

        int tax_cents = static_cast<int>(std::lround(ready.subtotal_cents * b3::TAX_RATE));
        int total_cents = ready.subtotal_cents + tax_cents;

        bool inserted = false;
        {
            b3::MutexGuard guard(ctx->ledger_mutex);
            if (ctx->bills.find(ready.order_id) == ctx->bills.end()) {
                BillRecord rec{};
                rec.order_id = ready.order_id;
                rec.table_no = ready.table_no;
                rec.is_takeaway = ready.is_takeaway;
                rec.subtotal_cents = ready.subtotal_cents;
                rec.tax_cents = tax_cents;
                rec.total_cents = total_cents;
                rec.paid = false;
                std::snprintf(rec.address, sizeof(rec.address), "%s", ready.address);
                ctx->bills[ready.order_id] = rec;
                inserted = true;
            }
        }

        if (inserted) {
            b3::emitTelemetry(ctx->telemetry_fd,
                              "BILL|" + std::to_string(ready.order_id) + "|" +
                              std::to_string(ready.table_no) + "|" +
                              std::to_string(ready.is_takeaway) + "|" +
                              std::to_string(ready.subtotal_cents) + "|" +
                              std::to_string(tax_cents) + "|" +
                              std::to_string(total_cents) + "|OPEN|" +
                              std::string(ready.address));
            b3::emitLog(ctx->telemetry_fd, "Billing", "BILL_CREATED", getpid(), "INFO",
                        "Generated bill #" + std::to_string(ready.order_id) +
                        " (total=$" + std::to_string(total_cents / 100) + "." +
                        (total_cents % 100 < 10 ? "0" : "") +
                        std::to_string(total_cents % 100) + ")");
            if (ctx->auto_pay) {
                processPayment(ctx, ready.order_id);
            }
        }
    }

    close(ready_fd);
    return nullptr;
}

void* riderTrackerThread(void* arg) {
    auto* ctx = static_cast<BillingContext*>(arg);
    b3::emitLog(ctx->telemetry_fd, "Billing", "THREAD_START", getpid(), "INFO",
                "rider_tracker_thread started (PTHREAD_CREATE_DETACHED)");

    while (g_running) {
        // 1. Poll SIGUSR1 self-pipe and rider completion pipes
        struct pollfd fds[3]{};
        int nfds = 0;
        int tags[3]{}; // -1 = sigusr1_pipe, 0/1 = rider index

        if (g_sigusr1_pipe[0] >= 0) {
            fds[nfds].fd = g_sigusr1_pipe[0];
            fds[nfds].events = POLLIN;
            tags[nfds++] = -1;
        }
        for (int i = 0; i < 2; ++i) {
            if (ctx->riders[i].alive && ctx->riders[i].from_rider_fd >= 0) {
                fds[nfds].fd = ctx->riders[i].from_rider_fd;
                fds[nfds].events = POLLIN;
                tags[nfds++] = i;
            }
        }

        if (nfds > 0) {
            int rc = poll(fds, nfds, 50);
            if (rc > 0) {
                for (int p = 0; p < nfds; ++p) {
                    if (!(fds[p].revents & (POLLIN | POLLHUP))) continue;
                    if (tags[p] == -1) {
                        char drain[32];
                        ssize_t r = read(g_sigusr1_pipe[0], drain, sizeof(drain));
                        (void)r;
                    } else {
                        int idx = tags[p];
                        int32_t report[2]{};
                        int r = b3::readExact(fds[p].fd, report, sizeof(report));
                        if (r == 1) {
                            ctx->riders[idx].busy = false;
                            ctx->riders[idx].current_order_id = 0;
                            ctx->available_riders.post();

                            int delivered = 0;
                            {
                                b3::MutexGuard guard(ctx->ledger_mutex);
                                ++ctx->delivered_count;
                                delivered = ctx->delivered_count;
                            }

                            b3::emitTelemetry(ctx->telemetry_fd,
                                              "RIDER|" + std::to_string(idx + 1) + "|IDLE|0|" +
                                              std::to_string(ctx->available_riders.value()) + "|" +
                                              std::to_string(delivered));
                            b3::emitLog(ctx->telemetry_fd, "Billing", "SIGUSR1", getpid(), "INFO",
                                        "Rider " + std::to_string(idx + 1) + " delivered order #" +
                                        std::to_string(report[1]) + " (SIGUSR1 count=" +
                                        std::to_string(g_sigusr1_count) + ")");
                            ctx->waiting_logged = false;
                        } else if (r == 0) {
                            close(ctx->riders[idx].from_rider_fd);
                            ctx->riders[idx].from_rider_fd = -1;
                            if (ctx->riders[idx].busy) {
                                ctx->riders[idx].busy = false;
                                ctx->riders[idx].current_order_id = 0;
                                ctx->available_riders.post();
                            }
                        }
                    }
                }
            }
        } else {
            usleep(50000);
        }

        // 2. Dispatch pending take-away deliveries if a rider semaphore slot is available
        bool has_pending = false;
        {
            b3::MutexGuard qguard(ctx->delivery_queue_mutex);
            has_pending = !ctx->delivery_queue.empty();
        }
        if (!has_pending) continue;

        if (!ctx->available_riders.tryWait()) {
            if (!ctx->waiting_logged) {
                ctx->waiting_logged = true;
                b3::emitLog(ctx->telemetry_fd, "Billing", "SEM_WAIT", getpid(), "WARN",
                            "All 2 riders busy (semaphore=0); next delivery waiting");
            }
            continue;
        }

        int idle_idx = -1;
        for (int i = 0; i < 2; ++i) {
            if (ctx->riders[i].alive && !ctx->riders[i].busy && ctx->riders[i].to_rider_fd >= 0) {
                idle_idx = i;
                break;
            }
        }
        if (idle_idx < 0) {
            ctx->available_riders.post();
            continue;
        }

        b3::DeliveryTask task{};
        {
            b3::MutexGuard qguard(ctx->delivery_queue_mutex);
            if (ctx->delivery_queue.empty()) {
                ctx->available_riders.post();
                continue;
            }
            task = ctx->delivery_queue.front();
            ctx->delivery_queue.pop_front();
        }

        if (b3::writeExact(ctx->riders[idle_idx].to_rider_fd, &task, sizeof(task)) < 0) {
            ctx->available_riders.post();
            continue;
        }

        ctx->riders[idle_idx].busy = true;
        ctx->riders[idle_idx].current_order_id = task.order_id;
        int delivered = 0;
        {
            b3::MutexGuard guard(ctx->ledger_mutex);
            delivered = ctx->delivered_count;
        }

        b3::emitTelemetry(ctx->telemetry_fd,
                          "RIDER|" + std::to_string(idle_idx + 1) + "|ON_DELIVERY|" +
                          std::to_string(task.order_id) + "|" +
                          std::to_string(ctx->available_riders.value()) + "|" +
                          std::to_string(delivered));
        b3::emitLog(ctx->telemetry_fd, "Billing", "DISPATCH_RIDER", getpid(), "INFO",
                    "Assigned Rider " + std::to_string(idle_idx + 1) + " to order #" +
                    std::to_string(task.order_id) + " -> " + std::string(task.address));
    }

    ctx->tracker_done = true;
    return nullptr;
}

void reapRiders(BillingContext* ctx) {
    int status = 0;
    pid_t pid;
    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        for (int i = 0; i < 2; ++i) {
            if (ctx->riders[i].pid == pid && ctx->riders[i].alive) {
                ctx->riders[i].alive = false;
                ctx->riders[i].exit_status = WIFEXITED(status) ? WEXITSTATUS(status)
                                                               : (128 + WTERMSIG(status));
                if (ctx->riders[i].to_rider_fd >= 0) {
                    close(ctx->riders[i].to_rider_fd);
                    ctx->riders[i].to_rider_fd = -1;
                }
                std::string proc_name = "delivery_rider_" + std::to_string(i + 1);
                b3::emitProcessStatus(ctx->telemetry_fd, pid, getpid(), ctx->delivery_pgid,
                                      proc_name.c_str(), "Billing", "DOWN",
                                      ctx->riders[i].exit_status);
                b3::emitLog(ctx->telemetry_fd, "Billing", "WAITPID_REAP", pid, "WARN",
                            "Reaped " + proc_name);
            }
        }
    }
}

void handleCmdLine(BillingContext* ctx, const std::string& line) {
    if (line.rfind("PAY|", 0) == 0) {
        int order_id = std::atoi(line.c_str() + 4);
        processPayment(ctx, order_id);
    } else if (line == "SHUTDOWN") {
        g_running = 0;
    }
}

} // namespace

int main(int argc, char* argv[]) {
    BillingContext ctx;
    ctx.rider_bin = b3::resolveSiblingBinary(argv[0], "delivery_rider");

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--telemetry-fd") == 0 && i + 1 < argc) {
            ctx.telemetry_fd = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--cmd-fd") == 0 && i + 1 < argc) {
            ctx.cmd_fd = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--auto-pay") == 0) {
            ctx.auto_pay = true;
        }
    }

    if (pipe(g_sigusr1_pipe) == 0) {
        int flags = fcntl(g_sigusr1_pipe[1], F_GETFL, 0);
        if (flags >= 0) fcntl(g_sigusr1_pipe[1], F_SETFL, flags | O_NONBLOCK);
    }

    b3::ignoreSigpipe();
    b3::installSignalHandler(SIGINT, handleSigint);
    b3::installSignalHandler(SIGTERM, handleSigint);
    b3::installSignalHandler(SIGUSR1, handleSigusr1);

    b3::ensureFifo(b3::FIFO_READY);
    b3::ensureFifo(b3::FIFO_PAID);

    b3::emitProcessStatus(ctx.telemetry_fd, getpid(), getppid(), getpgrp(),
                          "biller", "Billing", "RUNNING", 0);

    if (!spawnRider(&ctx, 0) || !spawnRider(&ctx, 1)) {
        b3::emitLog(ctx.telemetry_fd, "Billing", "ERROR", getpid(), "ERROR",
                    "Failed to fork+exec delivery_rider processes");
        return 1;
    }

    b3::emitTelemetry(ctx.telemetry_fd, "PGID|DELIVERY|" + std::to_string(ctx.delivery_pgid));

    pthread_t billing_tid{};
    pthread_t tracker_tid{};

    pthread_create(&billing_tid, nullptr, billingThread, &ctx);

    // Rider tracker thread uses PTHREAD_CREATE_DETACHED per Member 3 spec.
    pthread_attr_t detached_attr{};
    pthread_attr_init(&detached_attr);
    pthread_attr_setdetachstate(&detached_attr, PTHREAD_CREATE_DETACHED);
    pthread_create(&tracker_tid, &detached_attr, riderTrackerThread, &ctx);
    pthread_attr_destroy(&detached_attr);

    int input_fd = (ctx.cmd_fd >= 0) ? ctx.cmd_fd : STDIN_FILENO;
    std::string pending;

    while (g_running) {
        reapRiders(&ctx);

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

    for (int i = 0; i < 2; ++i) {
        if (ctx.riders[i].to_rider_fd >= 0) {
            close(ctx.riders[i].to_rider_fd);
            ctx.riders[i].to_rider_fd = -1;
        }
        if (ctx.riders[i].alive && ctx.riders[i].pid > 0) {
            kill(ctx.riders[i].pid, SIGCONT);
            kill(ctx.riders[i].pid, SIGTERM);
        }
    }

    for (int i = 0; i < 2; ++i) {
        if (ctx.riders[i].pid > 0) {
            int st = 0;
            waitpid(ctx.riders[i].pid, &st, 0);
        }
    }

    pthread_kill(billing_tid, SIGINT);
    pthread_join(billing_tid, nullptr);

    for (int i = 0; i < 20 && !ctx.tracker_done; ++i) {
        usleep(25000);
    }

    {
        b3::MutexGuard fguard(ctx.paid_fifo_mutex);
        if (ctx.paid_fifo_fd >= 0) close(ctx.paid_fifo_fd);
    }
    if (g_sigusr1_pipe[0] >= 0) close(g_sigusr1_pipe[0]);
    if (g_sigusr1_pipe[1] >= 0) close(g_sigusr1_pipe[1]);

    unlink(b3::FIFO_PAID);
    b3::emitLog(ctx.telemetry_fd, "Billing", "SHUTDOWN", getpid(), "INFO",
                "biller exited cleanly");
    return 0;
}
