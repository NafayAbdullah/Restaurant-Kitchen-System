#pragma once

#include "common/messages.h"
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <string>

namespace b3 {

// Install SIG_IGN for SIGPIPE so broken pipes/FIFOs return errno=EPIPE instead of crashing.
void ignoreSigpipe();

// Install a signal handler using sigaction() (no SA_RESTART so blocking I/O wakes on SIGINT).
bool installSignalHandler(int signum, void (*handler)(int), int flags = 0);

// Create a named FIFO if it does not already exist.
bool ensureFifo(const char* path);

// Unlink all four project FIFOs during clean shutdown.
void unlinkAllFifos();

// Read exactly n bytes from fd, retrying across EINTR.
// Returns: 1 on success, 0 on clean EOF, -1 on error.
int readExact(int fd, void* buf, size_t n);

// Non-blocking FIFO poll + read helper that wakes every 100 ms to check *running.
// Returns: 1 = message read, 0 = writer closed (EOF), -1 = fatal error, -2 = timeout/retry.
int readFromFifoPoll(const char* path, int& fd, volatile sig_atomic_t* running,
                     void* buf, size_t n);

// Write exactly n bytes to fd, retrying across EINTR.
// Returns: 1 on success, -1 on error (including EPIPE).
int writeExact(int fd, const void* buf, size_t n);

// Write a message while masking SIGINT with sigprocmask() so a write cannot be half-interrupted.
int writeWithSigintMasked(int fd, const void* buf, size_t n);

// Validate an incoming OrderMessage before accepting it.
bool isValidOrder(const OrderMessage& msg);

// Validate an incoming ReadyOrderMessage.
bool isValidReadyOrder(const ReadyOrderMessage& msg);

// Monotonic millisecond clock for measuring waiting times and durations.
int64_t nowMs();

// Human-readable HH:MM:SS timestamp for system logs.
std::string formatTimeNow();

// Resolve sibling executable path next to argv[0] (e.g. build/terminal_worker).
std::string resolveSiblingBinary(const char* argv0, const char* binary_name);

// Emit a single-line telemetry event to telemetry_fd (thread-safe via internal mutex).
void emitTelemetry(int telemetry_fd, const std::string& line);

// Helper to format and emit a LOG telemetry line.
void emitLog(int telemetry_fd, const char* module, const char* event, int pid,
             const char* severity, const std::string& message);

// Helper to format and emit a PROC status telemetry line.
void emitProcessStatus(int telemetry_fd, int pid, int ppid, int pgid,
                       const char* name, const char* module,
                       const char* state, int exit_status);

} // namespace b3
