# xv6-riscv Kernel Modifications (Project B3)

This directory contains the standard MIT `xv6-riscv` source tree with all three required kernel system calls implemented.

## Modified Kernel & User Files

1. **`kernel/proc.h`**
   - Added three per-process integer counters inside `struct proc`:
     - `int child_count;` *(Member 1 — Nafay Abdullah)*
     - `int run_ticks;` *(Member 2 — Abdullah Tahir)*
     - `int sys_count;` *(Member 3 — Muhammad Ahmad Hussain)*

2. **`kernel/proc.c`**
   - `allocproc()` & `freeproc()`: reset `child_count`, `run_ticks`, and `sys_count` to `0`.
   - `kfork()`: increments `p->child_count++` under `p->lock` whenever the parent successfully forks a child process.
   - `scheduler()`: increments `p->run_ticks++` right after setting `p->state = RUNNING` when picking process `p`.

3. **`kernel/syscall.h` & `kernel/syscall.c`**
   - Assigned syscall numbers `SYS_getchildcount` (23), `SYS_getrunticks` (24), and `SYS_getsyscount` (25).
   - Registered `sys_getchildcount`, `sys_getrunticks`, and `sys_getsyscount` in the `syscalls[]` dispatch table.
   - In `syscall()`, incremented `p->sys_count++` for every valid system call dispatched.

4. **`kernel/sysproc.c`**
   - Implemented `sys_getchildcount()`, `sys_getrunticks()`, and `sys_getsyscount()` returning the counters from `myproc()`.

5. **`user/user.h`, `user/usys.pl`, `Makefile`**
   - Exposed `getchildcount(void)`, `getrunticks(void)`, and `getsyscount(void)` to user programs.
   - Added user-space verification programs:
     - `user/test_childcount.c` (`test_childcount`)
     - `user/test_runticks.c` (`test_runticks`)
     - `user/test_syscount.c` (`test_syscount`)

## How to Build & Run in Ubuntu (VMware)

```bash
sudo apt update
sudo apt install -y gcc-riscv64-linux-gnu qemu-system-misc make perl
cd xv6
make qemu
```

Inside the xv6 shell, run:
```text
$ test_childcount
$ test_runticks
$ test_syscount
```
Exit QEMU with `Ctrl+A` then `X`.
