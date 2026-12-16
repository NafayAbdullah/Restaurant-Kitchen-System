# Implementation Plan — Restaurant Kitchen System (B3)

## Current Discovery Findings & Blockers

Before starting Phase 2, repository and environment inspection identified two essential prerequisites on the current Windows host:
1. **Linux / Qt 6 Build Environment Missing:** This machine currently runs Windows without WSL2 Ubuntu, CMake, or Qt 6. POSIX process/IPC/signal/thread APIs (`fork`, `exec`, `waitpid`, `mkfifo`, `killpg`, `setpgid`, `sigprocmask`, `pthread`, `sem_t`) and Qt 6 Widgets require **Ubuntu Linux** (native, VMware Ubuntu VM, or WSL2 Ubuntu).
2. **xv6 Source Tree Missing:** No `xv6/` directory is present in the workspace. The supplied course `xv6` source (to identify whether it is `xv6-public` x86 or `xv6-riscv`) and QEMU (`qemu-system-x86_64` or `qemu-system-riscv64`) are required to implement and run Phase 10.

---

## Phased Execution Plan

### Phase 1 — Discovery and Architecture *(Current Phase)*
- Inspect repository and `OS-Project_Proposal.pdf`.
- Define simplest valid 7-executable architecture.
- Create initial documentation suite (`README.md`, `PROJECT_ARCHITECTURE.md`, `IMPLEMENTATION_PLAN.md`, `REQUIREMENTS_TRACEABILITY.md`, `TESTING.md`, `PRESENTATION_GUIDE.md`, `VIVA_QUESTIONS.md`, `CODE_WALKTHROUGH.md`).
- **Exit Gate:** Architecture reviewed and environment/xv6 blockers confirmed.

### Phase 2 — Development Environment & CMake Skeleton
- Set up Ubuntu Linux environment (`g++`, `cmake`, `qt6-base-dev`, `make`).
- Create `CMakeLists.txt`, `scripts/build.sh`, `scripts/run.sh`, and minimal entrypoints for all 7 executables (`restaurant_gui`, `order_dispatcher`, `terminal_worker`, `kitchen_manager`, `cook_station`, `biller`, `delivery_rider`).
- **Exit Gate:** `cmake --build` succeeds cleanly with zero warnings on all 7 targets.

### Phase 3 — Shared OS Infrastructure (`src/common/`, `src/synchronization/`)
- Define fixed-size IPC message structs (`messages.h`, `constants.h`) and safe I/O helpers (`readExact`, `writeExact`, `EINTR`/`EPIPE` handling, `mkfifo` creation/cleanup).
- Implement thin, student-readable RAII wrappers for `pthread_mutex_t` and POSIX `sem_t`.
- Implement process-group and signal helpers (`setpgid`, `killpg`, `sigaction`, `sigprocmask`).
- **Exit Gate:** Unit tests verify FIFO creation/cleanup, exact struct serialization, mutex locking, and semaphore counting.

### Phase 4 — Module 1: Order Terminals (Nafay Abdullah)
- Build `terminal_worker` (`setpgid` to Orders group, menu price check, pipe output).
- Build `order_dispatcher` (`fork+exec` ×2, `waitpid`, `SIGALRM` 5s draft expiry, `SIGINT` cleanup, `sigprocmask` during FIFO write, input reader thread + detached sender thread, 10-slot semaphore, queue mutex).
- Implement FIFO vs. LRU page replacement (`page_replacement.cpp`) and experiment runner (frames 2–8).
- **Exit Gate:** Standalone test passes 5 concurrent orders across 2 terminals with 0 loss/duplication and clean `kill -9` reaping.

### Phase 5 — Module 2: Kitchen (Abdullah Tahir)
- Build `cook_station` (`grill`, `salad`, `setpgid` to Kitchen group, pipe ticket loop).
- Build `kitchen_manager` (`fork+exec` ×2, `SIGCHLD` + `waitpid`, `SIGINT`, dispatcher + explicit-stack-size cook worker thread, 2-slot stove semaphore, dish queue mutex, `/tmp/b3_orders` reader, `/tmp/b3_ready` writer).
- Implement FCFS vs. SJF scheduling (`scheduling.cpp`) and experiment runner (5–30 orders).
- **Exit Gate:** Standalone test cooks 6 dishes with FCFS vs. SJF metrics and reaps a `kill -9` station via `SIGCHLD`.

### Phase 6 — Module 3: Billing & Delivery (Muhammad Ahmad Hussain)
- Build `delivery_rider` (`setpgid` to Delivery group, pipe task reader, `SIGUSR1` completion signal).
- Build `biller` (`fork+exec` ×2, `waitpid`, `SIGUSR1` handler, `SIGINT`, billing + detached tracker threads, 2-rider semaphore, ledger mutex, duplicate-payment guard, `/tmp/b3_ready` reader, `/tmp/b3_paid` writer).
- Implement Banker's Algorithm vs. Deadlock Detection (`deadlock_algorithms.cpp`) and experiment runner (2–10 requests).
- **Exit Gate:** Standalone test processes 3 bills with 2 riders (3rd waits on semaphore), handles premature FIFO EOF/`EPIPE`, and computes exact revenue.

### Phase 7 — End-to-End IPC Integration
- Connect `order_dispatcher` → `/tmp/b3_orders` → `kitchen_manager` → `/tmp/b3_ready` → `biller` → `/tmp/b3_paid` → `order_dispatcher`.
- Verify full order-to-delivery-to-table-free lifecycle and clean `Ctrl+C` shutdown across all processes.

### Phase 8 — Group Feature: Rush-Hour Pause / Resume
- Implement `/tmp/b3_ctl` listener in `kitchen_manager` issuing `killpg(SIGSTOP)` and `killpg(SIGCONT)` across Orders, Kitchen, and Delivery worker PGIDs.
- Implement `killpg()` vs. `kill()` loop timing experiment (2–16 worker processes, measured in ms).
- **Exit Gate:** Pausing stops all 6 workers without freezing managers/GUI or corrupting/dropping in-flight orders; resuming completes all orders.

### Phase 9 — Qt 6 Desktop GUI
- Implement `MainWindow` with dark charcoal/amber theme, top Rush-Hour Control Bar, and 7 tabs (`Dashboard`, `Orders`, `Kitchen`, `Billing & Delivery`, `Analytics` with `QPainter` experiment graphs, `Process Monitor`, `System Logs`).
- Connect coordinator telemetry pipes via `QSocketNotifier` / queued signals so the GUI stays 100% responsive and displays genuine OS state.

### Phase 10 — xv6 Kernel Modifications
- Inspect supplied `xv6` source tree (`xv6-public` or `xv6-riscv`).
- Implement `getchildcount()`, `getrunticks()`, and `getsyscount()` in `proc.h`, `proc.c`, `syscall.h`, `syscall.c`, `sysproc.c`, `user.h`, `usys.S`/`usys.pl`.
- Add user-space test programs and verify execution in QEMU.

### Phase 11 — Full Verification & Testing
- Execute all 17 required test scenarios on Ubuntu Linux.
- Verify zero zombie processes (`ps -ef`), clean `/tmp/b3_*` removal, and accurate experiment plots.

### Phase 12 & 13 — Documentation Sync & Final Audit
- Update `REQUIREMENTS_TRACEABILITY.md` with verified results, finalize `CODE_WALKTHROUGH.md`, `PRESENTATION_GUIDE.md`, `VIVA_QUESTIONS.md`, capture application screenshots, and perform final requirement/code quality audit.
