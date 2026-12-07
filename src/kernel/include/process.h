#ifndef ZHAOXU_PROCESS_H
#define ZHAOXU_PROCESS_H

#include <idt.h>
#include <types.h>

/* Rule 60 puts every driver in its own process; 16 slots could not hold the
 * driver set plus the desktop, setup and their children. */
#define MAX_PROCESSES 64

struct thread;
struct address_space;
struct process;
struct zxe_ld_module;

struct process_info {
    int active;
    u64 pid;
    u64 entry;
    u64 kernel_stack;
    u64 user_pages;
};

void process_init(void);
u64 process_spawn(const char *path, int argc, char **argv);
int process_wait(u64 pid, int *status);
/* wait4(): reap a child of `parent_pid`, any child when pid is -1.  Returns
 * the reaped pid, 0 when WNOHANG found nothing, -1 when there is no child. */
long process_wait4(u64 parent_pid, i64 pid, int options, int *status);
int process_run(const char *path, int argc, char **argv);
int process_run_image(const u8 *image, u64 size, const char *name,
                      int argc, char **argv);
/* POSIX fork/exec: fork copies the caller and resumes the child after the
 * syscall with rax=0; exec replaces the caller's image and rewrites the
 * interrupt frame so the syscall returns at the new entry point. */
long process_fork(struct interrupt_frame *frame);
long process_exec(struct interrupt_frame *frame, const char *path,
                  int argc, char **argv);
/* ZXE v1.1 runtime loading used by the dlopen()/dlclose() syscalls. */
int zxe_dlopen(struct process *process, const char *path,
               struct zxe_ld_module *out);
int zxe_dlclose(struct process *process, u32 handle);

struct process *process_current(void);
u64 process_self_pid(void);
struct address_space *process_current_space(void);
int process_active(void);
int process_block_capable(void);
const struct process_info *process_get_info(void);
void process_thread_reaped(struct thread *thread);

void syscall_dispatch(struct interrupt_frame *frame);
/* Deliver a fault to a handler when one is installed; otherwise report the
 * exception and terminate the process.  Returns only after delivery. */
void process_handle_exception(struct interrupt_frame *frame);

#endif
