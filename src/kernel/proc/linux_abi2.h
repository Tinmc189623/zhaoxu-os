#ifndef ZHAOXU_LINUX_ABI2_H
#define ZHAOXU_LINUX_ABI2_H

#include <types.h>

/* Linux ABI syscalls 148-190: statx, timestamps, positional I/O, file
 * system statistics, CPU affinity, real-time signal waiting, the session
 * helpers and sysinfo.  Each handler returns 0 or a positive value, or
 * -errno, like the 86+ convention. */
struct process;

long sys_statx(struct process *process, u64 dirfd, u64 path_pointer, u64 flags,
               u64 mask, u64 buffer);
long sys_utimensat(struct process *process, u64 dirfd, u64 path_pointer,
                   u64 times_pointer, u64 flags);
long sys_fchmod(struct process *process, u64 descriptor, u64 mode);
long sys_fchmodat(struct process *process, u64 dirfd, u64 path_pointer,
                  u64 mode, u64 flags);
long sys_readlinkat(struct process *process, u64 dirfd, u64 path_pointer,
                    u64 buffer, u64 capacity);
long sys_symlinkat(struct process *process, u64 target_pointer, u64 dirfd,
                   u64 link_pointer);
long sys_sendfile(struct process *process, u64 out_fd, u64 in_fd,
                  u64 offset_pointer, u64 count);
long sys_gettimeofday(struct process *process, u64 timeval_pointer,
                      u64 timezone_pointer);
long sys_getrusage(struct process *process, u64 who, u64 usage_pointer);
long sys_sched_getaffinity(struct process *process, u64 pid, u64 size,
                           u64 mask_pointer);
long sys_sched_setaffinity(struct process *process, u64 pid, u64 size,
                           u64 mask_pointer);
long sys_epoll_pwait(struct process *process, u64 epfd, u64 events,
                     u64 max_events, u64 timeout, u64 sigmask_pointer,
                     u64 sigsetsize);
long sys_rt_sigpending(struct process *process, u64 set_pointer, u64 size);
long sys_rt_sigsuspend(struct process *process, u64 set_pointer, u64 size);
long sys_rt_sigtimedwait(struct process *process, u64 set_pointer,
                         u64 info_pointer, u64 timeout_pointer, u64 size);
long sys_fallocate(struct process *process, u64 descriptor, u64 mode,
                   u64 offset, u64 length);
long sys_openat2(struct process *process, u64 dirfd, u64 path_pointer,
                 u64 how_pointer, u64 how_size);
long sys_fstatfs(struct process *process, u64 descriptor, u64 buffer);
long sys_statfs(struct process *process, u64 path_pointer, u64 buffer);
long sys_umask(struct process *process, u64 mask);
long sys_fchdir(struct process *process, u64 descriptor);
long sys_fsync(struct process *process, u64 descriptor);
long sys_msync(struct process *process, u64 address, u64 length, u64 flags);
long sys_mlock(struct process *process, u64 address, u64 length);
long sys_mincore(struct process *process, u64 address, u64 length,
                 u64 vector);
long sys_pread64(struct process *process, u64 descriptor, u64 buffer,
                 u64 count, u64 offset);
long sys_pwrite64(struct process *process, u64 descriptor, u64 buffer,
                  u64 count, u64 offset);
long sys_preadv(struct process *process, u64 descriptor, u64 iovec_pointer,
                u64 count, u64 offset);
long sys_pwritev(struct process *process, u64 descriptor, u64 iovec_pointer,
                 u64 count, u64 offset);
long sys_times(struct process *process, u64 tms_pointer);
long sys_getcpu(struct process *process, u64 cpu_pointer, u64 node_pointer,
                u64 cache_pointer);
long sys_sched_getparam(struct process *process, u64 pid, u64 param_pointer);
long sys_sched_getscheduler(struct process *process, u64 pid);
long sys_getpriority(struct process *process, u64 which, u64 who);
long sys_setpriority(struct process *process, u64 which, u64 who, u64 value);
long sys_clock_nanosleep(struct process *process, u64 clock_id, u64 flags,
                         u64 request_pointer, u64 remain_pointer);
long sys_sysinfo(struct process *process, u64 info_pointer);
long sys_rt_tgsigqueueinfo(struct process *process, u64 tgid, u64 tid,
                           u64 signal, u64 info_pointer);
/* Linux 6-register mmap for glibc; the native 54 takes a struct pointer. */
long sys_linux_mmap(struct process *process, u64 address, u64 length,
                    u64 protection, u64 flags, u64 descriptor, u64 offset);

#endif
