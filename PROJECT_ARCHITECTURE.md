# Project Architecture — Restaurant Kitchen System (B3)

## 1. Design Goal

Build the simplest technically correct multi-process architecture that genuinely implements every POSIX OS concept, IPC channel, synchronization primitive, scheduling/memory/deadlock algorithm, Qt 6 GUI requirement, and xv6 system call specified in `OS-Project_Proposal.pdf` (Project No. B3).

---

## 2. Process & Executable Topology

To guarantee genuine process isolation, independent module execution, and safe `SIGSTOP`/`SIGCONT` pausing (without freezing the Qt GUI), the system is organized into **7 simple executables**:

1. `restaurant_gui` — Single Qt 6 Main Window process (`QMainWindow`). Launches and monitors the three module coordinators via `fork()` + `exec()` and displays live state without blocking the GUI event loop.
2. `order_dispatcher` *(Member 1 Coordinator)* — Forks and execs `terminal_worker ×2`. Manages threads, bounded semaphore buffer, mutex-protected queue, `SIGALRM`, `SIGINT`, `/tmp/b3_orders` (writer), and `/tmp/b3_paid` (reader).
3. `terminal_worker` *(Member 1 Child ×2)* — Represents Terminal 1 and Terminal 2. Joins Orders worker process group (`setpgid`), validates orders against menu cache/lines, writes order lines to `order_dispatcher` over an unnamed `pipe()`.
4. `kitchen_manager` *(Member 2 Coordinator)* — Forks and execs `cook_station ×2` (`grill` and `salad`). Reads `/tmp/b3_orders`, splits orders into dish tickets, runs FCFS/SJF scheduling, dispatches tickets over unnamed `pipe()`s, handles `SIGCHLD` and `SIGINT`, writes completed orders to `/tmp/b3_ready`, and reads `/tmp/b3_ctl` to issue `killpg(SIGSTOP / SIGCONT)`.
5. `cook_station` *(Member 2 Child ×2)* — Represents Grill Station and Salad Station. Joins Kitchen worker process group (`setpgid`), receives dish tickets from pipe, simulates cooking work (`sleep`/`usleep` proportional to cook time), and reports completion back to `kitchen_manager` over a result pipe.
6. `biller` *(Member 3 Coordinator)* — Forks and execs `delivery_rider ×2`. Reads `/tmp/b3_ready`, generates itemized bills + tax, protects revenue/ledger with a mutex, assigns riders bounded by `sem_t` (2 riders), handles `SIGUSR1` (delivery completed) and `SIGINT`, writes payment confirmation to `/tmp/b3_paid`.
7. `delivery_rider` *(Member 3 Child ×2)* — Represents Rider 1 and Rider 2. Joins Delivery worker process group (`setpgid`), receives bill + delivery address over unnamed `pipe()`, performs delivery work, and sends `kill(getppid(), SIGUSR1)` on completion.

### Why Coordinator Processes + Child Worker Processes?
- Each module (`order_dispatcher`, `kitchen_manager`, `biller`) can be run **independently from the terminal** for isolated unit/module testing OR launched together by `restaurant_gui`.
- Each module owns its exact required signals (`SIGALRM` in Member 1, `SIGCHLD` in Member 2, `SIGUSR1` in Member 3, `SIGINT` cleanup) without signal handlers colliding inside one monolithic process.
- Worker children (`terminal_worker`, `cook_station`, `delivery_rider`) sit in dedicated worker process groups (`orders_pgid`, `kitchen_pgid`, `delivery_pgid`), so `killpg(..., SIGSTOP)` pauses **only the worker processes** while `restaurant_gui` and the coordinators remain responsive!

---

## 3. Process Hierarchy & Process Groups

```text
restaurant_gui (Qt 6 Main Window — PGID_GUI)
 ├── order_dispatcher (Member 1 parent)
 │    ├── terminal_worker #1  ──┐
 │    └── terminal_worker #2  ──┴─► Orders Worker PGID (setpgid)
 ├── kitchen_manager (Member 2 parent)
 │    ├── cook_station (grill) ──┐
 │    └── cook_station (salad) ──┴─► Kitchen Worker PGID (setpgid)
 └── biller (Member 3 parent)
      ├── delivery_rider #1   ──┐
      └── delivery_rider #2   ──┴─► Delivery Worker PGID (setpgid)
```

---

## 4. Inter-Process Communication (IPC) Map

### 4.1 Named FIFOs (Cross-Module)

| FIFO Path | Writer | Reader | Purpose |
|---|---|---|---|
| `/tmp/b3_orders` | `order_dispatcher` | `kitchen_manager` | Submitted customer orders (Order ID, table, items, quantities, dine-in/take-away, address) |
| `/tmp/b3_ready` | `kitchen_manager` | `biller` | Completed orders ready for billing (Order ID, table, dish count, prep time, subtotal) |
| `/tmp/b3_paid` | `biller` | `order_dispatcher` | Payment confirmation (`order_id`, `table_no`, `total_paid`, frees occupied table) |
| `/tmp/b3_ctl` | `restaurant_gui` | `kitchen_manager` | Rush-hour control commands (`PAUSE <pgid1> <pgid2> <pgid3>`, `RESUME <pgid1> <pgid2> <pgid3>`) |

### 4.2 Unnamed Pipes (Intra-Module & GUI Telemetry)

| Pipe | Direction | Purpose |
|---|---|---|
| Order input pipe | `restaurant_gui` → `terminal_worker[i]` | Sends GUI waiter order input into the terminal worker process |
| Terminal order pipe | `terminal_worker[i]` → `order_dispatcher` | Sends formatted order lines from terminal worker to dispatcher |
| Station ticket pipe | `kitchen_manager` → `cook_station[i]` | Sends individual dish tickets (Grill / Salad) |
| Station status pipe | `cook_station[i]` → `kitchen_manager` | Sends dish progress / completion notifications back to manager |
| Delivery dispatch pipe | `biller` → `delivery_rider[i]` | Sends bill ID + delivery address to rider |
| GUI command & telemetry pipes | `restaurant_gui` ↔ each coordinator | Non-blocking JSON/line-based status updates (process PIDs, states, queue lengths, active dishes, bills, logs) so Qt widgets never touch POSIX worker threads directly |

### 4.3 Shared Fixed-Size Message Formats

Using plain fixed-size C structs (`#pragma pack` avoided; fixed `int` and `char[]` arrays) makes `read()`/`write()` over `PIPE_BUF` atomic (for messages ≤ 4096 bytes on Linux) and trivial for students to explain:

- `OrderMessage`: `order_id`, `table_no`, `terminal_id`, `is_takeaway`, `item_count`, `items[MAX_ITEMS]` (`item_id`, `qty`, `unit_price_cents`), `address[64]`, `created_ts_ms`
- `DishTicket`: `order_id`, `dish_id`, `station_type` (`GRILL` / `SALAD`), `cook_time_ms`, `item_name[32]`
- `ReadyOrderMessage`: `order_id`, `table_no`, `is_takeaway`, `dishes_ready`, `total_prep_time_ms`, `subtotal_cents`, `address[64]`
- `PaidMessage`: `order_id`, `table_no`, `total_paid_cents`, `delivered`
- `DeliveryTask`: `order_id`, `table_no`, `total_paid_cents`, `address[64]`
- `ControlCommand`: `action` (`PAUSE` / `RESUME`), `orders_pgid`, `kitchen_pgid`, `delivery_pgid`

All message readers handle partial reads (`readExact` loop), `EINTR` retries, `EOF` (`0` bytes), and `EPIPE` (`SIGPIPE` ignored with `SIG_IGN` so `write()` returns `-1, errno=EPIPE` cleanly instead of crashing).

---

## 5. Signals, Threads & Synchronization per Module

### Member 1 — Order Terminals (`order_dispatcher` + `terminal_worker`)
- **Processes:** `terminal_worker ×2` via `fork()+exec()`, reaped with `waitpid(-1, &status, WNOHANG)` / shutdown `waitpid()`.
- **Signals:**
  - `SIGALRM` (5-second `alarm(5)` / `setitimer`): clears stale/idle order drafts older than timeout.
  - `SIGINT`: sets atomic shutdown flag, terminates `terminal_worker` children, reaps them, unlinks `/tmp/b3_orders`.
  - `sigprocmask(SIG_BLOCK, &sigint_set, &old_set)`: blocks `SIGINT` during the critical FIFO write to `/tmp/b3_orders` so an order is never half-written.
- **Threads:**
  - `input_reader_thread` (joinable): reads order lines from `terminal_worker` pipes, checks prices against menu cache (FIFO/LRU), pushes into bounded order buffer.
  - `sender_thread` (**detached** via `pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED)`): pops orders from bounded buffer and writes to `/tmp/b3_orders`.
- **Synchronization:**
  - `sem_t empty_slots` (initialized to `10`) and `sem_t full_slots` (initialized to `0`) for the 10-slot bounded order buffer.
  - `pthread_mutex_t queue_mutex` protecting the shared order queue and menu cache.

### Member 2 — Kitchen (`kitchen_manager` + `cook_station`)
- **Processes:** `cook_station ×2` (`grill`, `salad`) via `fork()+exec()`.
- **Signals:**
  - `SIGCHLD`: async-signal-safe handler sets `sig_atomic_t child_exited = 1` (or reaps via `waitpid(-1, &status, WNOHANG)`), updating station status to `DOWN` without leaving zombies.
  - `SIGINT`: clean shutdown, terminates stations, reaps all children, unlinks `/tmp/b3_orders`, `/tmp/b3_ready`, `/tmp/b3_ctl`.
- **Threads:**
  - `dispatcher_thread` (joinable): reads `/tmp/b3_orders`, splits each order into `DishTicket`s, schedules via FCFS/SJF, pushes into station queue.
  - `cook_worker_thread` (**explicit non-default stack size** via `pthread_attr_setstacksize(&attr, 2 * 1024 * 1024)`): acquires stove semaphore slot, sends ticket over pipe to `cook_station`, waits for completion, tracks order readiness, writes `ReadyOrderMessage` to `/tmp/b3_ready`.
  - `ctl_listener_thread`: reads `/tmp/b3_ctl` and calls `killpg(pgid, SIGSTOP)` / `killpg(pgid, SIGCONT)` on all three worker PGIDs.
- **Synchronization:**
  - `sem_t stove_slots` (initialized to `2`) ensuring at most 2 dishes actively occupy stoves concurrently.
  - `pthread_mutex_t dish_queue_mutex` protecting the dish-ticket queue and order completion map.

### Member 3 — Billing & Delivery (`biller` + `delivery_rider`)
- **Processes:** `delivery_rider ×2` via `fork()+exec()`.
- **Signals:**
  - `SIGUSR1`: sent by `delivery_rider` upon finishing delivery; handler sets flag / increments atomic `delivered_count`.
  - `SIGINT`: clean shutdown, reaps riders, cleans up `/tmp/b3_paid` if owner.
- **Threads:**
  - `billing_thread` (joinable): reads `/tmp/b3_ready`, calculates subtotal + tax, prevents duplicate bills (`paid_order_ids` set under mutex), writes confirmation to `/tmp/b3_paid`, enqueues take-away deliveries.
  - `rider_tracker_thread` (**detached** via `pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED)`): waits on `sem_t available_riders` (initialized to `2`), dispatches delivery over pipe to an idle `delivery_rider`, and posts semaphore when `SIGUSR1` signals completion.
- **Synchronization:**
  - `sem_t available_riders` (initialized to `2`) ensuring 3rd concurrent delivery waits until a rider finishes.
  - `pthread_mutex_t ledger_mutex` protecting the bill ledger, duplicate-payment check, and total revenue.

---

## 6. Algorithms & Experiments

| Module | Algorithm A vs. Algorithm B | Experiment X-Axis | Experiment Y-Axis |
|---|---|---|---|
| Member 1 (Orders) | **FIFO** vs. **LRU** Page Replacement on menu cache | Cache frames (`2..8`) | Page-fault count |
| Member 2 (Kitchen) | **FCFS** vs. **SJF** CPU/Dish Scheduling (using dish cook times) | Number of orders (`5..30`) | Average waiting time (s) |
| Member 3 (Billing) | **Banker's Algorithm** vs. **Deadlock Detection** (`riders`, `bikes`, `boxes` matrix) | Concurrent delivery requests (`2..10`) | Deadlocks / requests granted |
| Group Feature | `killpg()` vs. looping `kill()` per process | Worker processes (`2..16`) | Time to pause all (ms) |

All graphs will be drawn cleanly using `QPainter` (zero external chart dependency issues) from real algorithm runs and real `clock_gettime(CLOCK_MONOTONIC)` measurements.

---

## 7. Qt 6 GUI Architecture (Thread-Safe & Non-Blocking)

- `restaurant_gui` runs Qt's event loop on the main thread **only**.
- POSIX child processes and worker threads **never** call Qt widgets directly.
- Each coordinator communicates with `restaurant_gui` via dedicated stdout/telemetry pipes monitored by `QSocketNotifier` (or a lightweight `QThread` emitting Qt queued signals).
- **Theme:** Modern dark charcoal UI (`#181A1F` / `#22252C`) with warm orange/amber accents (`#F97316` / `#F59E0B`), crisp cards, status pills (`RUNNING`, `PAUSED`, `DOWN`), progress bars, and tables.
- **Layout:**
  - **Top Control Bar:** Branding, Live Clock, System State badge, **`PAUSE RESTAURANT`** and **`RESUME RESTAURANT`** buttons.
  - **Tabs:** `Dashboard`, `Orders`, `Kitchen`, `Billing & Delivery`, `Analytics`, `Process Monitor`, `System Logs`.

---

## 8. xv6 Kernel Modifications (Separate from Qt App)

Placed under `xv6/` once the course xv6 source tree is supplied:
1. **`getchildcount(void)` (Member 1):** Add `int child_count` to `struct proc`; initialize to `0` in `allocproc()`; increment `p->child_count++` in `fork()`; expose syscall + user test `test_childcount`.
2. **`getrunticks(void)` (Member 2):** Add `int run_ticks` to `struct proc`; initialize to `0` in `allocproc()`; increment `p->run_ticks++` in `scheduler()` when selecting process `p`; expose syscall + user test `test_runticks`.
3. **`getsyscount(void)` (Member 3):** Add `int sys_count` to `struct proc`; initialize to `0` in `allocproc()`; increment `p->sys_count++` in `syscall()`; expose syscall + user test `test_syscount`.
