#include "common/common_utils.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <libgen.h>
#include <mutex>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace b3 {

namespace {
std::mutex g_telemetry_mutex;
}

void ignoreSigpipe() {
    struct sigaction sa{};
    sa.sa_handler = SIG_IGN;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGPIPE, &sa, nullptr);
}

bool installSignalHandler(int signum, void (*handler)(int), int flags) {
    struct sigaction sa{};
    sa.sa_handler = handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = flags;
    return sigaction(signum, &sa, nullptr) == 0;
}

bool ensureFifo(const char* path) {
    if (mkfifo(path, 0666) == 0) {
        return true;
    }
    return errno == EEXIST;
}

void unlinkAllFifos() {
    unlink(FIFO_ORDERS);
    unlink(FIFO_READY);
    unlink(FIFO_PAID);
    unlink(FIFO_CTL);
}

int readExact(int fd, void* buf, size_t n) {
    auto* ptr = static_cast<uint8_t*>(buf);
    size_t total = 0;
    while (total < n) {
        ssize_t r = ::read(fd, ptr + total, n - total);
        if (r == 0) {
            // Clean EOF if nothing was read yet; unexpected EOF if mid-struct
            return (total == 0) ? 0 : -1;
        }
        if (r < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        total += static_cast<size_t>(r);
    }
    return 1;
}

int readFromFifoPoll(const char* path, int& fd, volatile sig_atomic_t* running,
                     void* buf, size_t n) {
    if (fd < 0) {
        fd = ::open(path, O_RDONLY | O_NONBLOCK);
        if (fd < 0) {
            if (!*running) return -1;
            usleep(50000);
            return -2;
        }
    }

    struct pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLIN;
    int rc = ::poll(&pfd, 1, 100);
    if (rc == 0) {
        return -2; // 100ms timeout -> caller checks *running
    }
    if (rc < 0) {
        if (errno == EINTR) {
            return -2;
        }
        ::close(fd);
        fd = -1;
        return -1;
    }

    if (pfd.revents & POLLIN) {
        // Switch fd to blocking briefly so readExact finishes the full struct cleanly
        int flags = ::fcntl(fd, F_GETFL, 0);
        if (flags >= 0 && (flags & O_NONBLOCK)) {
            ::fcntl(fd, F_SETFL, flags & ~O_NONBLOCK);
        }
        int r = readExact(fd, buf, n);
        if (flags >= 0 && (flags & O_NONBLOCK)) {
            ::fcntl(fd, F_SETFL, flags);
        }
        if (r == 0) {
            ::close(fd);
            fd = -1;
            return 0;
        }
        if (r < 0) {
            ::close(fd);
            fd = -1;
            return -1;
        }
        return 1;
    }

    if (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)) {
        ::close(fd);
        fd = -1;
        return 0;
    }

    return -2;
}

int writeExact(int fd, const void* buf, size_t n) {
    const auto* ptr = static_cast<const uint8_t*>(buf);
    size_t total = 0;
    while (total < n) {
        ssize_t w = ::write(fd, ptr + total, n - total);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        total += static_cast<size_t>(w);
    }
    return 1;
}

int writeWithSigintMasked(int fd, const void* buf, size_t n) {
    sigset_t block_set;
    sigset_t old_set;
    sigemptyset(&block_set);
    sigaddset(&block_set, SIGINT);

    // Block SIGINT while writing the order struct to the FIFO so writes stay atomic.
    sigprocmask(SIG_BLOCK, &block_set, &old_set);
    int rc = writeExact(fd, buf, n);
    sigprocmask(SIG_SETMASK, &old_set, nullptr);
    return rc;
}

bool isValidOrder(const OrderMessage& msg) {
    if (msg.order_id <= 0) return false;
    if (msg.terminal_id < 1 || msg.terminal_id > 2) return false;
    if (msg.item_count <= 0 || msg.item_count > MAX_ORDER_ITEMS) return false;
    if (msg.is_takeaway == 0 && (msg.table_no < 1 || msg.table_no > MAX_TABLES)) {
        return false;
    }
    for (int i = 0; i < msg.item_count; ++i) {
        if (findMenuItem(msg.items[i].item_id) == nullptr) return false;
        if (msg.items[i].qty <= 0 || msg.items[i].qty > 50) return false;
    }
    return true;
}

bool isValidReadyOrder(const ReadyOrderMessage& msg) {
    if (msg.order_id <= 0) return false;
    if (msg.dishes_ready <= 0) return false;
    if (msg.subtotal_cents <= 0) return false;
    return true;
}

int64_t nowMs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000LL +
           static_cast<int64_t>(ts.tv_nsec) / 1000000LL;
}

std::string formatTimeNow() {
    std::time_t now = std::time(nullptr);
    std::tm tm_buf{};
    localtime_r(&now, &tm_buf);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d",
                  tm_buf.tm_hour, tm_buf.tm_min, tm_buf.tm_sec);
    return std::string(buf);
}

std::string resolveSiblingBinary(const char* argv0, const char* binary_name) {
    if (!argv0 || std::strchr(argv0, '/') == nullptr) {
        return std::string("./") + binary_name;
    }
    std::vector<char> copy(argv0, argv0 + std::strlen(argv0) + 1);
    char* dir = dirname(copy.data());
    return std::string(dir) + "/" + binary_name;
}

void emitTelemetry(int telemetry_fd, const std::string& line) {
    if (telemetry_fd < 0) return;
    std::lock_guard<std::mutex> lock(g_telemetry_mutex);
    std::string framed = line + "\n";
    (void)writeExact(telemetry_fd, framed.data(), framed.size());
}

void emitLog(int telemetry_fd, const char* module, const char* event, int pid,
             const char* severity, const std::string& message) {
    std::string clean = message;
    for (char& ch : clean) {
        if (ch == '|' || ch == '\n' || ch == '\r') ch = ' ';
    }
    if (telemetry_fd >= 0) {
        std::string line = "LOG|" + formatTimeNow() + "|" + module + "|" +
                           event + "|" + std::to_string(pid) + "|" +
                           severity + "|" + clean;
        emitTelemetry(telemetry_fd, line);
    } else {
        std::fprintf(stderr, "[%s] [%s] [%s] pid=%d %s: %s\n",
                     formatTimeNow().c_str(), module, severity, pid, event, clean.c_str());
    }
}

void emitProcessStatus(int telemetry_fd, int pid, int ppid, int pgid,
                       const char* name, const char* module,
                       const char* state, int exit_status) {
    if (telemetry_fd < 0) return;
    std::string line = "PROC|" + std::to_string(pid) + "|" +
                       std::to_string(ppid) + "|" + std::to_string(pgid) + "|" +
                       name + "|" + module + "|" + state + "|" +
                       std::to_string(exit_status);
    emitTelemetry(telemetry_fd, line);
}

} // namespace b3
