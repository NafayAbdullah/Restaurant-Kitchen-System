# Restaurant Kitchen System (Project No. B3)

**Course:** Operating Systems (BSCS — Section V-B)  
**Project Title:** Restaurant Kitchen System  
**Specification Reference:** `OS-Project_Proposal.pdf` (B3, Section V-B, 29 November 2026)

## Team Members

| Member | Name | Reg. No. | Module Owned |
|---|---|---|---|
| Member 1 | Nafay Abdullah | 242734 | Order Terminals |
| Member 2 | Abdullah Tahir | 242677 | Kitchen |
| Member 3 | Muhammad Ahmad Hussain | 242830 | Billing & Delivery |

---

## Build & Run Instructions (Ubuntu Linux / VMware)

### 1. Install Dependencies
```bash
sudo apt update
sudo apt install -y build-essential cmake qt6-base-dev gcc-riscv64-linux-gnu qemu-system-misc perl
```
*(If your Ubuntu VM uses Qt 6 on Ubuntu 20.04 and `qt6-base-dev` is unavailable in the default apt repo, install Qt 6 via `qt6-base-dev` on Ubuntu 22.04/24.04 or Qt Online Installer; headless CLI/POSIX targets can also be built without Qt via `cmake -DBUILD_GUI=OFF`.)*

### 2. Build & Test Main Application
```bash
cd "OS Project"
chmod +x scripts/build.sh scripts/run.sh tests/integration_test.sh
./scripts/build.sh
ctest --test-dir build --output-on-failure
```

### 3. Run the Desktop GUI
```bash
./scripts/run.sh
```

### 4. Run End-to-End Headless POSIX Integration Test
```bash
./tests/integration_test.sh
```

### 5. Build & Run xv6 Kernel Modifications
```bash
cd xv6
make qemu
```
Inside the xv6 shell:
```text
$ test_childcount
$ test_runticks
$ test_syscount
```

---

## Implemented Repository Layout

- `CMakeLists.txt` — Builds `b3_core`, 7 executables (`restaurant_gui`, `order_dispatcher`, `terminal_worker`, `kitchen_manager`, `cook_station`, `biller`, `delivery_rider`), and automated tests (`test_algorithms`, `test_sync_ipc`).
- `src/common/` — `constants.h`, `messages.h`, `common_utils.h`, `common_utils.cpp`
- `src/synchronization/` — `mutex_utils.h/.cpp`, `semaphore_utils.h/.cpp`
- `src/orders/` — `terminal_worker.cpp`, `order_manager.cpp`, `order_queue.h/.cpp`, `page_replacement.h/.cpp`
- `src/kitchen/` — `cook_station.cpp`, `kitchen_manager.cpp`, `scheduling.h/.cpp`
- `src/billing/` — `delivery_rider.cpp`, `billing_manager.cpp`, `deadlock_algorithms.h/.cpp`, `pause_benchmark.h/.cpp`
- `src/gui/` — `main_window.h/.cpp`, `dashboard.h/.cpp`, `orders_panel.h/.cpp`, `kitchen_panel.h/.cpp`, `billing_panel.h/.cpp`, `analytics_panel.h/.cpp`, `process_monitor.h/.cpp`, `chart_widget.h/.cpp`, `theme.h`
- `xv6/` — MIT `xv6-riscv` with `getchildcount()`, `getrunticks()`, `getsyscount()`, and user tests `test_childcount`, `test_runticks`, `test_syscount`.
- `tests/` — `test_algorithms.cpp`, `test_sync_ipc.cpp`, `integration_test.sh`
- `scripts/` — `build.sh`, `run.sh`

---

## Documentation Index

- [PROJECT_ARCHITECTURE.md](PROJECT_ARCHITECTURE.md)
- [IMPLEMENTATION_PLAN.md](IMPLEMENTATION_PLAN.md)
- [REQUIREMENTS_TRACEABILITY.md](REQUIREMENTS_TRACEABILITY.md)
- [TESTING.md](TESTING.md)
- [CODE_WALKTHROUGH.md](CODE_WALKTHROUGH.md)
- [PRESENTATION_GUIDE.md](PRESENTATION_GUIDE.md)
- [VIVA_QUESTIONS.md](VIVA_QUESTIONS.md)
- [xv6/XV6_MODIFICATIONS.md](xv6/XV6_MODIFICATIONS.md)
