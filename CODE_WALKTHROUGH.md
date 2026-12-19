# Code Walkthrough — Restaurant Kitchen System (B3)

This guide walks through the actual implemented C++17, POSIX, Qt 6, and xv6 code for all three team members.

---

## 1. Shared Foundation (`src/common/`, `src/synchronization/`)

- [constants.h](src/common/constants.h): Defines the 4 FIFO paths (`/tmp/b3_orders`, `/tmp/b3_ready`, `/tmp/b3_paid`, `/tmp/b3_ctl`), capacities (`ORDER_BUFFER_SLOTS = 10`, `STOVE_SLOTS = 2`, `RIDER_SLOTS = 2`), `TAX_RATE = 0.10`, and the 10-item `MENU_CATALOG`.
- [messages.h](src/common/messages.h): Fixed-size C structs (`OrderMessage`, `DishTicket`, `DishCompletion`, `ReadyOrderMessage`, `PaidMessage`, `DeliveryTask`, `ControlCommand`) checked at compile time with `static_assert(sizeof(...) <= 4096)` so every Linux FIFO/pipe write fits within `PIPE_BUF` atomically.
- [common_utils.cpp](src/common/common_utils.cpp):
  - `ignoreSigpipe()`: sets `SIGPIPE` to `SIG_IGN` so closed readers return `errno == EPIPE` instead of crashing the writer.
  - `installSignalHandler()`: wraps `sigaction()` without `SA_RESTART` so `SIGINT` wakes blocking `open()`/`read()`/`poll()` calls immediately.
  - `readExact()` / `writeExact()`: loop across `EINTR` and detect clean `EOF` (`0`).
  - `writeWithSigintMasked()`: blocks `SIGINT` via `sigprocmask(SIG_BLOCK, ...)` around `writeExact()` and restores the mask afterward.
- [mutex_utils.cpp](src/synchronization/mutex_utils.cpp) & [semaphore_utils.cpp](src/synchronization/semaphore_utils.cpp): Thin wrappers around `pthread_mutex_t` (`PosixMutex`, `MutexGuard`) and `sem_t` (`PosixSemaphore`).

---

## 2. Module 1 — Order Terminals (`src/orders/`)

- [terminal_worker.cpp](src/orders/terminal_worker.cpp): Joins the Orders worker PGID (`setpgid(0, requested_pgid)`), reads `ORDER|...` lines on `STDIN_FILENO`, validates items against `findMenuItem()`, and writes `OrderMessage` structs over the pipe (`STDOUT_FILENO`).
- [order_queue.cpp](src/orders/order_queue.cpp): `BoundedOrderQueue` implements a 10-slot circular buffer using `empty_slots_(10)`, `full_slots_(0)`, and `mutex_`.
- [page_replacement.cpp](src/orders/page_replacement.cpp): Implements `MenuCache` (`FIFO` and `LRU`) and `runPageReplacementExperiment()` across frames `2..8`.
- [order_manager.cpp](src/orders/order_manager.cpp) (`order_dispatcher`):
  - `spawnTerminalWorker()`: calls `fork()` + `execv()` twice and sets `orders_pgid` in both parent and child.
  - `reapTerminalWorkers()`: calls `waitpid(-1, &status, WNOHANG)` so killed workers never become zombies.
  - `handleSigalrm()` + `alarm(5)`: expires idle order drafts older than 5 seconds.
  - `inputReaderThread()` (joinable): reads pipes, updates `MenuCache`, pushes into `BoundedOrderQueue`.
  - `senderThread()` (`PTHREAD_CREATE_DETACHED`): pops orders and calls `writeWithSigintMasked()` to `/tmp/b3_orders`.
  - `paidReaderThread()`: reads `/tmp/b3_paid` to free tables and notify the GUI.

---

## 3. Module 2 — Kitchen (`src/kitchen/`)

- [cook_station.cpp](src/kitchen/cook_station.cpp): Joins Kitchen worker PGID (`setpgid`), reads `DishTicket` from pipe, emits `status=0` (started), cooks in 100 ms steps (so `SIGSTOP` pauses naturally), and emits `status=1` (completed).
- [scheduling.cpp](src/kitchen/scheduling.cpp): Implements `simulateAverageWaitSeconds()` for `FCFS` vs `SJF` across 2 stove slots and `runSchedulingExperiment()` for `5..30` orders.
- [kitchen_manager.cpp](src/kitchen/kitchen_manager.cpp):
  - `spawnStation()`: forks/execs `cook_station` for `grill` and `salad`.
  - `handleSigchld()` + `reapCookStations()`: sets `g_sigchld_received` and reaps exited/killed stations via `waitpid(-1, &status, WNOHANG)`.
  - `dispatcherThread()`: reads `OrderMessage` from `/tmp/b3_orders`, splits items into `DishTicket`s, pushes to `dish_queue`.
  - `cookWorkerThread()` (created with `pthread_attr_setstacksize` = `2 MB`): waits on `stove_sem(2)`, picks next ticket by `FCFS` or `SJF`, writes to target station pipe.
  - `stationReaderThread()`: collects completions, posts `stove_sem.post()` (and recovers leaked slots if a station dies mid-dish), and writes `ReadyOrderMessage` to `/tmp/b3_ready` when all dishes of an order finish.
  - `ctlListenerThread()`: reads `ControlCommand` from `/tmp/b3_ctl` and executes `killpg(pgid, SIGSTOP / SIGCONT)` across Orders, Kitchen, and Delivery worker PGIDs.

---

## 4. Module 3 — Billing & Delivery (`src/billing/`)

- [delivery_rider.cpp](src/billing/delivery_rider.cpp): Joins Delivery worker PGID (`setpgid`), reads `DeliveryTask` from pipe, simulates delivery, writes `{rider_id, order_id}`, and calls `kill(getppid(), SIGUSR1)`.
- [deadlock_algorithms.cpp](src/billing/deadlock_algorithms.cpp): Implements `isBankersSafe()` and `detectDeadlockedProcesses()` on `[Riders, Bikes, Delivery Boxes]` for `2..10` concurrent requests.
- [pause_benchmark.cpp](src/billing/pause_benchmark.cpp): Forks `2..16` temporary child processes and measures real `clock_gettime(CLOCK_MONOTONIC)` latency for `killpg()` vs looping `kill()`.
- [billing_manager.cpp](src/billing/billing_manager.cpp) (`biller`):
  - `billingThread()`: reads `/tmp/b3_ready`, handles `EOF` cleanly on writer close, computes 10% tax, stores bills under `ledger_mutex`.
  - `processPayment()`: blocks duplicate payments, updates `total_revenue_cents`, writes `PaidMessage` to `/tmp/b3_paid`, enqueues take-away deliveries.
  - `riderTrackerThread()` (`PTHREAD_CREATE_DETACHED`): polls `g_sigusr1_pipe` + rider pipes, posts `available_riders(2)` on `SIGUSR1` completion, and dispatches waiting take-away tasks when a rider semaphore slot is free.

---

## 5. Qt 6 GUI (`src/gui/`)

- [main_window.cpp](src/gui/main_window.cpp): Launches the 3 coordinators via `fork()` + `execv()`, reads telemetry pipes via `QSocketNotifier` on Qt's main event loop (never touching widgets from POSIX threads), sends `PAUSE`/`RESUME` over `/tmp/b3_ctl`, and executes clean `SIGINT`/`closeEvent` shutdown.
- [chart_widget.cpp](src/gui/chart_widget.cpp) & [analytics_panel.cpp](src/gui/analytics_panel.cpp): Render all 4 experiment graphs directly using `QPainter`.

---

## 6. xv6 System Calls (`xv6/`)

- `getchildcount()` (`kernel/proc.c:kfork`), `getrunticks()` (`kernel/proc.c:scheduler`), `getsyscount()` (`kernel/syscall.c:syscall`), exposed via `kernel/sysproc.c`, `user/user.h`, and `user/usys.pl`.
