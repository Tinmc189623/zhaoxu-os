# clone()/threads milestone

Status: implemented 2026-11-29 (`kernel/proc/clone.c`, `SYS_CLONE` 147,
`user/clone_test.c`); QEMU boot test `CLONE_TEST exit 0`.  `exit_group()` with
live threads is still the documented gap below.
Prerequisite for: glibc NPTL, Mesa (llvmpipe/softpipe workers), Wayland clients
with event threads.

## Current model

`struct process` owns one address space and a per-process descriptor table;
each process has an `int 0x80` kernel thread that returns to Ring3.  The
scheduler already supports several `struct thread` objects that share
`space`, `cr3` and `proc` (`kthread_create_ctx`), switches CR3 per thread and
restores each thread's FS base, so the scheduler is ready; what is missing is
the lifetime accounting and the user-visible call.

## Kernel work

1. `struct process`: add `int thread_count` and `int exiting`.
   `process_alloc` starts it at 0; the first kernel thread of a process
   increments it, and `clone` increments it again.
2. `SYS_CLONE` (number 147) in `kernel/proc/clone.c`:
   - flags accepted: `CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|
     CLONE_SYSVSEM|CLONE_SETTLS|CLONE_PARENT_SETTID|CLONE_CHILD_SETTID|
     CLONE_CHILD_CLEARTID`; anything else returns `ENOSYS` unchanged.
   - child context = caller's `interrupt_frame` (return address after
     `int 0x80`), `rsp = child_stack`, `rax = 0`; `user_enter_context()`
     already does exactly this.
   - `fs_base = tls` when `CLONE_SETTLS` is set, otherwise inherited.
   - write the new tid to `parent_tid`/`child_tid` and remember
     `child_tid` for `CLONE_CHILD_CLEARTID`.
3. Thread exit: `SYS_EXIT` decrements `thread_count`; when it reaches zero it
   falls through to `process_exit_current()`, otherwise the thread clears its
   `clear_child_tid` word, marks itself dead and `yuanshuo_kthread_exit()`.
   `exit_group()` keeps ending the whole process.
4. `process_thread_reaped()` may destroy the address space only for the last
   thread of a process; earlier reaps just release the thread.
5. Per-thread `tid` already exists (`thread->tid`); `gettid()` returns it.

## Test

`user/clone_test.c` with a raw `int 0x80` wrapper (no glibc yet): clone two
threads that increment an atomic word, each calls `SYS_EXIT`; the main thread
spins on the futex word, then `SYS_EXIT` as the last thread.  Wire it into the
ABI boot-test list as `CLONE_TEST`.

## Known gap

`exit_group()` while other threads still run is not solved by this slice:
blocked threads are left dead-but-unreaped until a scheduler kill path exists.
The plan is a `sched_kill_thread()` that removes a non-running thread from the
run queue and reaps it, then `exit_group` can walk `proc` threads safely.  Do
not give Mesa a multi-threaded path before that is in.
