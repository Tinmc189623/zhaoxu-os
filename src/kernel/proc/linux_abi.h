#ifndef ZHAOXU_LINUX_ABI_H
#define ZHAOXU_LINUX_ABI_H

#include <types.h>

/* Linux ABI syscalls 118-146.  Each handler returns 0 or a positive value,
 * or -errno exactly like the kernel's other modern calls (86+).  The file
 * descriptor primitives they share with read/write/pipe/dup2 are declared
 * here because syscall.c implements them next to the legacy entry points. */
struct process;

long sys_openat(struct process *process, u64 dirfd, u64 path_pointer,
                u64 flags, u64 mode);
long sys_newfstatat(struct process *process, u64 dirfd, u64 path_pointer,
                    u64 stat_pointer, u64 flags);
long sys_fstat(struct process *process, u64 descriptor, u64 stat_pointer);
long sys_getdents64(struct process *process, u64 descriptor, u64 buffer,
                    u64 count);
long sys_readv(struct process *process, u64 descriptor, u64 iovec_pointer,
               u64 count);
long sys_writev(struct process *process, u64 descriptor, u64 iovec_pointer,
                u64 count);
long sys_ppoll(struct process *process, u64 fds_pointer, u64 count,
               u64 timeout_pointer, u64 sigmask_pointer, u64 sigsetsize);
long sys_getcwd(struct process *process, u64 buffer, u64 capacity);
long sys_chdir(struct process *process, u64 path_pointer);
long sys_nanosleep(struct process *process, u64 request_pointer,
                   u64 remain_pointer);
long sys_clock_getres(struct process *process, u64 clock_id, u64 pointer);
long sys_mremap(struct process *process, u64 old_address, u64 old_size,
                u64 new_size, u64 flags, u64 new_address);
long sys_prctl(struct process *process, u64 option, u64 arg2, u64 arg3,
               u64 arg4, u64 arg5);
long sys_sigaltstack(struct process *process, u64 new_stack, u64 old_stack);
long sys_unlinkat(struct process *process, u64 dirfd, u64 path_pointer,
                  u64 flags);
long sys_mkdirat(struct process *process, u64 dirfd, u64 path_pointer,
                 u64 mode);
long sys_renameat(struct process *process, u64 old_dirfd, u64 old_pointer,
                  u64 new_dirfd, u64 new_pointer);
long sys_faccessat(struct process *process, u64 dirfd, u64 path_pointer,
                   u64 mode, u64 flags);
long sys_dup3(struct process *process, u64 oldfd, u64 newfd, u64 flags);
long sys_pipe2(struct process *process, u64 fds_pointer, u64 flags);
long sys_wait4(struct process *process, u64 pid, u64 status_pointer,
               u64 options, u64 usage_pointer);
/* clone(flags, child_stack, parent_tid, child_tid, tls), CLONE_THREAD only. */
struct interrupt_frame;
long sys_clone(struct process *process, struct interrupt_frame *frame,
               u64 flags, u64 child_stack, u64 parent_tid, u64 child_tid,
               u64 tls);
/* Path resolution helper for the legacy open() path. */
long sys_resolve_user_path(struct process *process, i64 dirfd, u64 user_path,
                           char *out, usize capacity);

/* Implemented in syscall.c beside the legacy entry points. */
long sys_fd_read(struct process *process, u64 descriptor, u64 buffer,
                 u64 length);
long sys_fd_write(struct process *process, u64 descriptor, u64 buffer,
                  u64 length);
long sys_fd_pipe(struct process *process, u64 fds_pointer, u32 flags);
long sys_fd_dup2(struct process *process, int oldfd, int newfd);

#endif
