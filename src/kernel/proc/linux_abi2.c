/*
 * Zhaoxu OS - Linux ABI syscalls 148-190.
 *
 * The second batch fills the surface a stock glibc and the Mesa/OpenGL
 * loaders still ask for after 118-146: statx(), timestamp updates, positional
 * I/O, sendfile(), file-system statistics, CPU affinity, epoll_pwait(),
 * real-time signal waiting, openat2(), sysinfo(), the nice/scheduler queries
 * and the remaining session helpers.  Every handler returns -errno exactly
 * like the 86+ convention.
 */
#include <dev.h>
#include <kprintf.h>
#include <mem.h>
#include <memfd.h>
#include <percpu.h>
#include <rtc.h>
#include <string.h>
#include <thread.h>
#include <time.h>
#include <timer.h>
#include <types.h>
#include <vfs.h>
#include <zfd.h>
#include <zsignal.h>

#include "io_syscall.h"
#include "linux_abi.h"
#include "linux_abi2.h"
#include "process_internal.h"

#define AT_FDCWD            (-100)
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_REMOVEDIR        0x200
#define AT_EMPTY_PATH       0x1000
#define AT_NO_AUTOMOUNT     0x800

#define O_ACCMODE       0x3
#define O_RDONLY        0
#define O_CLOEXEC       0x80000

#define EPERM_CODE    1
#define ENOENT_CODE   2
#define EINTR_CODE    4
#define EIO_CODE      5
#define EBADF_CODE    9
#define EAGAIN_CODE   11
#define ENOMEM_CODE   12
#define EACCES_CODE   13
#define EFAULT_CODE   14
#define EEXIST_CODE   17
#define ENOTDIR_CODE  20
#define EINVAL_CODE   22
#define ESPIPE_CODE   29
#define ENOSYS_CODE   38
#define ENOTSUP_CODE  95
#define ENODEV_CODE   19

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

#define TIMER_ABSTIME 1

#define UTIME_NOW  0x3fffffff
#define UTIME_OMIT 0x3ffffffe

#define STATX_TYPE        0x0001u
#define STATX_MODE        0x0002u
#define STATX_NLINK       0x0004u
#define STATX_UID         0x0008u
#define STATX_GID         0x0010u
#define STATX_ATIME       0x0020u
#define STATX_MTIME       0x0040u
#define STATX_CTIME       0x0080u
#define STATX_INO         0x0100u
#define STATX_SIZE        0x0200u
#define STATX_BLOCKS      0x0400u
#define STATX_BASIC_STATS 0x07ffu

#define AGENT_CPUS 64

struct linux_timespec2 {
    i64 seconds;
    i64 nanoseconds;
};

struct linux_timeval2 {
    i64 seconds;
    i64 microseconds;
};

struct linux_statx_timestamp {
    i64 seconds;
    u32 nanoseconds;
    i32 reserved;
};

/* Linux x86_64 struct statx, 256 bytes. */
struct linux_statx {
    u32 mask;
    u32 blksize;
    u64 attributes;
    u32 nlink;
    u32 uid;
    u32 gid;
    u16 mode;
    u16 spare0;
    u64 inode;
    u64 size;
    u64 blocks;
    u64 attributes_mask;
    struct linux_statx_timestamp atime;
    struct linux_statx_timestamp btime;
    struct linux_statx_timestamp ctime;
    struct linux_statx_timestamp mtime;
    u32 rdev_major;
    u32 rdev_minor;
    u32 dev_major;
    u32 dev_minor;
    u64 spare2[14];
};

struct linux_open_how {
    u64 flags;
    u64 mode;
    u64 resolve;
};

struct linux_statfs {
    i64 type;
    i64 block_size;
    u64 blocks;
    u64 blocks_free;
    u64 blocks_available;
    u64 files;
    u64 files_free;
    i32 fsid[2];
    i64 name_length;
    i64 fragment_size;
    i64 flags;
    i64 spare[4];
};

struct linux_sysinfo {
    i64 uptime;
    u64 loads[3];
    u64 totalram;
    u64 freeram;
    u64 sharedram;
    u64 bufferram;
    u64 totalswap;
    u64 freeswap;
    u16 procs;
    u16 pad;
    u64 totalhigh;
    u64 freehigh;
    u32 mem_unit;
};

struct linux_iovec2 {
    u64 base;
    u64 length;
};

/* FNV-1a inode identity, matching the stat/newfstatat scheme. */
static u64 statx_path_hash(const char *path)
{
    u64 hash = 1469598103934665603ULL;
    for (const unsigned char *cursor = (const unsigned char *)path; *cursor;
         cursor++) {
        hash ^= *cursor;
        hash *= 1099511628211ULL;
    }
    return hash ? hash : 1;
}

/* Realtime split from the RTC plus the monotonic nanosecond phase. */
static int realtime_now(struct linux_timespec2 *out)
{
    struct rtc_time clock;
    if (dev_rtc_read(&clock) != 0)
        return -1;
    u64 now = timer_now_ns();
    out->seconds = time_epoch_seconds(&clock);
    out->nanoseconds = (i64)(now % 1000000000ULL);
    return 0;
}

static long write_bytes(struct process *process, u64 pointer, const void *data,
                        u64 length)
{
    if (user_range_ok(process, pointer, length) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, pointer, data, length) == 0
               ? 0 : -EFAULT_CODE;
}

static int read_bytes(struct process *process, u64 pointer, void *data,
                      u64 length)
{
    if (user_range_ok(process, pointer, length) != 1)
        return -EFAULT_CODE;
    memcpy(data, (const void *)(uintptr_t)pointer, (usize)length);
    return 0;
}

long sys_statx(struct process *process, u64 dirfd, u64 path_pointer,
               u64 flags, u64 mask, u64 buffer)
{
    if (flags & ~(u64)(AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH |
                       AT_NO_AUTOMOUNT))
        return -EINVAL_CODE;

    int is_dir = 0;
    u64 size = 0;
    int status;
    char path[VFS_PATH_MAX];
    int from_fd = 0;

    if (flags & AT_EMPTY_PATH) {
        char raw[2];
        if (read_bytes(process, path_pointer, raw, 1) == 0 && raw[0] == 0) {
            if ((i64)dirfd >= ZFD_BASE) {
                struct zfd_entry *entry = zfd_get(process, (int)dirfd);
                if (!entry)
                    return -EBADF_CODE;
                from_fd = 0;
                is_dir = 0;
                size = 0;
                if (entry->type == ZFD_TYPE_MEMFD) {
                    u64 end = 0;
                    if (memfd_seek((struct memfd *)entry->object, &end, 0,
                                   SEEK_END) >= 0)
                        size = end;
                }
                path[0] = 0;
                status = 0;
            } else {
                status = vfs_fstat(process, (int)dirfd, &is_dir, &size, path,
                                   sizeof(path));
                from_fd = 1;
            }
        } else {
            status = -EINVAL_CODE;
        }
    } else {
        long resolved = sys_resolve_user_path(process, (i64)dirfd,
                                              path_pointer, path,
                                              sizeof(path));
        if (resolved != 0)
            return resolved;
        status = vfs_stat(path, &is_dir, &size);
        from_fd = 1;
    }
    if (status != 0 && !from_fd)
        return status;
    if (status != 0)
        return -ENOENT_CODE;

    (void)mask;
    struct linux_statx stx;
    memset(&stx, 0, sizeof(stx));
    stx.mask = STATX_BASIC_STATS;
    stx.blksize = 4096;
    stx.nlink = is_dir ? 2 : 1;
    stx.uid = 0;
    stx.gid = 0;
    stx.mode = is_dir ? (0040000u | 0755u) : (0100000u | 0755u);
    stx.inode = path[0] ? statx_path_hash(path) : 1;
    stx.size = size;
    stx.blocks = (size + 511) / 512;
    stx.attributes_mask = 0;
    stx.dev_major = 0;
    stx.dev_minor = 1;
    if (user_range_ok(process, buffer, sizeof(stx)) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, buffer, &stx, sizeof(stx)) == 0
               ? 0 : -EFAULT_CODE;
}

long sys_utimensat(struct process *process, u64 dirfd, u64 path_pointer,
                   u64 times_pointer, u64 flags)
{
    if (flags & ~(u64)(AT_SYMLINK_NOFOLLOW | AT_EMPTY_PATH))
        return -EINVAL_CODE;
    char path[VFS_PATH_MAX];
    long resolved = sys_resolve_user_path(process, (i64)dirfd, path_pointer,
                                          path, sizeof(path));
    if (resolved != 0)
        return resolved;
    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -ENOENT_CODE;

    if (times_pointer) {
        struct linux_timespec2 times[2];
        if (user_range_ok(process, times_pointer, sizeof(times)) != 1)
            return -EFAULT_CODE;
        memcpy(times, (const void *)(uintptr_t)times_pointer, sizeof(times));
        for (int i = 0; i < 2; i++) {
            i64 ns = times[i].nanoseconds;
            if (ns == UTIME_NOW || ns == UTIME_OMIT)
                continue;
            if (times[i].seconds < 0 || ns < 0 || ns >= 1000000000)
                return -EINVAL_CODE;
        }
    }
    /* The VFS does not store timestamps yet; the call validates and
     * succeeds so build tools that touch output files keep working. */
    return 0;
}

long sys_fchmod(struct process *process, u64 descriptor, u64 mode)
{
    (void)mode;
    if ((i64)descriptor >= ZFD_BASE)
        return zfd_get(process, (int)descriptor) ? 0 : -EBADF_CODE;
    int is_dir = 0;
    u64 size = 0;
    return vfs_fstat(process, (int)descriptor, &is_dir, &size, NULL, 0) == 0
               ? 0 : -EBADF_CODE;
}

long sys_fchmodat(struct process *process, u64 dirfd, u64 path_pointer,
                  u64 mode, u64 flags)
{
    (void)mode;
    if (flags & ~(u64)AT_SYMLINK_NOFOLLOW)
        return -EINVAL_CODE;
    char path[VFS_PATH_MAX];
    long resolved = sys_resolve_user_path(process, (i64)dirfd, path_pointer,
                                          path, sizeof(path));
    if (resolved != 0)
        return resolved;
    int is_dir = 0;
    u64 size = 0;
    return vfs_stat(path, &is_dir, &size) == 0 ? 0 : -ENOENT_CODE;
}

long sys_readlinkat(struct process *process, u64 dirfd, u64 path_pointer,
                    u64 buffer, u64 capacity)
{
    if (capacity == 0)
        return -EINVAL_CODE;
    char path[VFS_PATH_MAX];
    long resolved = sys_resolve_user_path(process, (i64)dirfd, path_pointer,
                                          path, sizeof(path));
    if (resolved != 0)
        return resolved;
    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -ENOENT_CODE;
    /* The transitional VFS has no symlink nodes; a regular path is EINVAL
     * exactly like readlink(2) on a non-symlink. */
    return -EINVAL_CODE;
}

long sys_symlinkat(struct process *process, u64 target_pointer, u64 dirfd,
                   u64 link_pointer)
{
    (void)process;
    (void)target_pointer;
    (void)dirfd;
    (void)link_pointer;
    /* Symlink nodes are a BSD-vnode feature; the transitional provider
     * reports ENOSYS instead of pretending the link exists. */
    return -ENOSYS_CODE;
}

/* Copy `count` bytes from in_fd to out_fd, optionally at a fixed input
 * offset.  Advances the input position when `offset_pointer` is NULL. */
long sys_sendfile(struct process *process, u64 out_fd, u64 in_fd,
                  u64 offset_pointer, u64 count)
{
    if (count == 0)
        return 0;
    if (count > 64u * 1024u * 1024u)
        count = 64u * 1024u * 1024u;

    u64 position = 0;
    int fixed = 0;
    if (offset_pointer) {
        if (read_bytes(process, offset_pointer, &position,
                       sizeof(position)) != 0)
            return -EFAULT_CODE;
        fixed = 1;
    }

    u8 chunk[8192];
    u64 total = 0;
    while (total < count) {
        u64 want = count - total;
        if (want > sizeof(chunk))
            want = sizeof(chunk);
        long got;
        if ((i64)in_fd >= ZFD_BASE) {
            if (fixed) {
                long saved = sys_ipc_lseek(process, in_fd, 0, SEEK_CUR);
                if (saved < 0)
                    return total > 0 ? (long)total : -ESPIPE_CODE;
                if (sys_ipc_lseek(process, in_fd, position, SEEK_SET) < 0)
                    return total > 0 ? (long)total : -ESPIPE_CODE;
                got = sys_fd_read(process, in_fd, (u64)(uintptr_t)chunk,
                                  want);
                sys_ipc_lseek(process, in_fd, (u64)saved, SEEK_SET);
            } else {
                got = sys_fd_read(process, in_fd, (u64)(uintptr_t)chunk,
                                  want);
            }
        } else if ((i64)in_fd >= VFS_FD_BASE) {
            if (fixed)
                got = vfs_pread(process, (int)in_fd, chunk, want, position);
            else
                got = vfs_read(process, (int)in_fd, chunk, want);
        } else {
            return -EBADF_CODE;
        }
        if (got < 0)
            return total > 0 ? (long)total : -EIO_CODE;
        if (got == 0)
            break;
        /* The chunk lives on the kernel stack, so the output descriptor's
         * kernel-side write is used instead of the user-pointer syscall. */
        long sent;
        if ((i64)out_fd >= ZFD_BASE)
            sent = zfd_write(process, (int)out_fd, chunk, (u64)got);
        else if ((i64)out_fd >= VFS_FD_BASE)
            sent = vfs_write(process, (int)out_fd, chunk, (u64)got);
        else
            sent = -EBADF_CODE;
        if (sent <= 0)
            return total > 0 ? (long)total : -EIO_CODE;
        total += (u64)sent;
        if (fixed) {
            position += (u64)sent;
        }
        if ((u64)sent < (u64)got)
            break;
    }
    if (fixed && write_bytes(process, offset_pointer, &position,
                             sizeof(position)) != 0)
        return total > 0 ? (long)total : -EFAULT_CODE;
    return (long)total;
}

long sys_gettimeofday(struct process *process, u64 timeval_pointer,
                      u64 timezone_pointer)
{
    if (timezone_pointer) {
        /* struct timezone { int minuteswest; int dsttime; } */
        i32 zone[2] = { 0, 0 };
        if (write_bytes(process, timezone_pointer, zone, sizeof(zone)) != 0)
            return -EFAULT_CODE;
    }
    if (timeval_pointer) {
        struct linux_timespec2 now;
        if (realtime_now(&now) != 0)
            return -EINVAL_CODE;
        struct linux_timeval2 value;
        value.seconds = now.seconds;
        value.microseconds = now.nanoseconds / 1000;
        if (write_bytes(process, timeval_pointer, &value, sizeof(value)) != 0)
            return -EFAULT_CODE;
    }
    return 0;
}

long sys_getrusage(struct process *process, u64 who, u64 usage_pointer)
{
    if (who > 2)                        /* RUSAGE_SELF/CHILDREN/THREAD */
        return -EINVAL_CODE;
    if (!usage_pointer)
        return -EFAULT_CODE;
    u8 usage[144];
    memset(usage, 0, sizeof(usage));
    u64 ticks = timer_ticks();
    u32 hz = timer_hz() ? timer_hz() : 1;
    i64 seconds = (i64)(ticks / hz);
    i64 micros = (i64)((ticks % hz) * 1000000u / hz);
    memcpy(usage + 0, &seconds, sizeof(seconds));       /* ru_utime */
    memcpy(usage + 8, &micros, sizeof(micros));
    memcpy(usage + 16, &seconds, sizeof(seconds));      /* ru_stime */
    memcpy(usage + 24, &micros, sizeof(micros));
    return write_bytes(process, usage_pointer, usage, sizeof(usage));
}

long sys_sched_getaffinity(struct process *process, u64 pid, u64 size,
                           u64 mask_pointer)
{
    (void)pid;
    u32 cpus = g_cpu_count ? g_cpu_count : 1;
    if (cpus > AGENT_CPUS)
        cpus = AGENT_CPUS;
    u64 mask = cpus >= 64 ? ~0ULL : ((1ULL << cpus) - 1ULL);
    if (size < sizeof(mask))
        return -EINVAL_CODE;
    if (user_range_ok(process, mask_pointer, sizeof(mask)) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, mask_pointer, &mask, sizeof(mask)) == 0
               ? (long)sizeof(mask) : -EFAULT_CODE;
}

long sys_sched_setaffinity(struct process *process, u64 pid, u64 size,
                           u64 mask_pointer)
{
    (void)pid;
    u64 mask = 0;
    if (size < sizeof(mask))
        return -EINVAL_CODE;
    if (read_bytes(process, mask_pointer, &mask, sizeof(mask)) != 0)
        return -EFAULT_CODE;
    if (mask == 0)
        return -EINVAL_CODE;
    /* The scheduler accepts the call but keeps its own CPU placement. */
    return 0;
}

long sys_epoll_pwait(struct process *process, u64 epfd, u64 events,
                     u64 max_events, u64 timeout, u64 sigmask_pointer,
                     u64 sigsetsize)
{
    u64 saved = process->sig_blocked;
    if (sigmask_pointer) {
        if (sigsetsize != sizeof(u64))
            return -EINVAL_CODE;
        if (read_bytes(process, sigmask_pointer, &process->sig_blocked,
                       sizeof(u64)) != 0) {
            process->sig_blocked = saved;
            return -EFAULT_CODE;
        }
    }
    long result = sys_ipc_epoll_wait(process, epfd, events, max_events,
                                     timeout);
    if (sigmask_pointer)
        process->sig_blocked = saved;
    return result;
}

long sys_rt_sigpending(struct process *process, u64 set_pointer, u64 size)
{
    if (size != sizeof(u64))
        return -EINVAL_CODE;
    u64 pending = process->sig_pending;
    return write_bytes(process, set_pointer, &pending, sizeof(pending));
}

/* Take the lowest deliverable bit out of the pending mask. */
static int take_pending_signal(struct process *process, u64 set)
{
    u64 deliverable = process->sig_pending & set;
    if (!deliverable)
        return 0;
    for (int signo = 1; signo < ZOS_NSIG; signo++) {
        u64 bit = 1ULL << (signo - 1);
        if (deliverable & bit) {
            process->sig_pending &= ~bit;
            return signo;
        }
    }
    return 0;
}

static void write_siginfo(struct process *process, u64 pointer, int signo)
{
    if (!pointer)
        return;
    u8 info[128];
    memset(info, 0, sizeof(info));
    i32 value = signo;
    memcpy(info, &value, sizeof(value));
    process_user_write(process, pointer, info, sizeof(info));
}

long sys_rt_sigsuspend(struct process *process, u64 set_pointer, u64 size)
{
    if (size != sizeof(u64))
        return -EINVAL_CODE;
    u64 set = 0;
    if (read_bytes(process, set_pointer, &set, sizeof(set)) != 0)
        return -EFAULT_CODE;
    u64 saved = process->sig_blocked;
    process->sig_blocked = set;
    for (;;) {
        int signo = take_pending_signal(process,
                                        ~process->sig_blocked);
        if (signo) {
            process->sig_blocked = saved;
            return -EINTR_CODE;
        }
        thread_sleep_ms(5);
    }
}

long sys_rt_sigtimedwait(struct process *process, u64 set_pointer,
                         u64 info_pointer, u64 timeout_pointer, u64 size)
{
    if (size != sizeof(u64))
        return -EINVAL_CODE;
    u64 set = 0;
    if (read_bytes(process, set_pointer, &set, sizeof(set)) != 0)
        return -EFAULT_CODE;

    i64 timeout_ms = -1;
    if (timeout_pointer) {
        struct linux_timespec2 timeout;
        if (read_bytes(process, timeout_pointer, &timeout,
                       sizeof(timeout)) != 0)
            return -EFAULT_CODE;
        if (timeout.seconds < 0 || timeout.nanoseconds < 0 ||
            timeout.nanoseconds >= 1000000000)
            return -EINVAL_CODE;
        timeout_ms = timeout.seconds * 1000 +
                     (timeout.nanoseconds + 999999) / 1000000;
    }

    u64 deadline = timer_ticks() +
                   (timeout_ms < 0 ? ~0ULL
                                   : (u64)timeout_ms * timer_hz() / 1000);
    for (;;) {
        int signo = take_pending_signal(process, set);
        if (signo) {
            write_siginfo(process, info_pointer, signo);
            return signo;
        }
        if (timeout_ms >= 0 && timer_ticks() >= deadline)
            return -EAGAIN_CODE;
        thread_sleep_ms(5);
    }
}

long sys_fallocate(struct process *process, u64 descriptor, u64 mode,
                   u64 offset, u64 length)
{
    if (mode & ~(u64)0x3)
        return -ENOTSUP_CODE;
    if ((i64)descriptor >= ZFD_BASE) {
        struct zfd_entry *entry = zfd_get(process, (int)descriptor);
        if (!entry)
            return -EBADF_CODE;
        if (entry->type != ZFD_TYPE_MEMFD)
            return -ENOTSUP_CODE;
        u64 end = 0;
        if (memfd_seek((struct memfd *)entry->object, &end, 0, SEEK_END) < 0)
            return -EIO_CODE;
        if (end >= offset + length)
            return 0;
        return sys_ipc_ftruncate(process, descriptor, offset + length);
    }
    int is_dir = 0;
    u64 size = 0;
    if (vfs_fstat(process, (int)descriptor, &is_dir, &size, NULL, 0) != 0)
        return -EBADF_CODE;
    if (is_dir)
        return -EINVAL_CODE;
    /* The copy-on-write file backends cannot reserve unwritten space. */
    return size >= offset + length ? 0 : -ENOTSUP_CODE;
}

long sys_openat2(struct process *process, u64 dirfd, u64 path_pointer,
                 u64 how_pointer, u64 how_size)
{
    if (how_size < sizeof(struct linux_open_how))
        return -EINVAL_CODE;
    struct linux_open_how how;
    if (read_bytes(process, how_pointer, &how, sizeof(how)) != 0)
        return -EFAULT_CODE;
    if (how.resolve & ~(u64)0xff)
        return -EINVAL_CODE;
    return sys_openat(process, dirfd, path_pointer, how.flags, how.mode);
}

static long fill_statfs(struct process *process, u64 buffer)
{
    struct pmm_stats stats;
    pmm_get_stats(&stats);

    struct linux_statfs fs;
    memset(&fs, 0, sizeof(fs));
    fs.type = 0x858458F6;               /* RAMFS_MAGIC */
    fs.block_size = 4096;
    fs.blocks = stats.managed_pages;
    fs.blocks_free = stats.free_pages;
    fs.blocks_available = stats.free_pages;
    fs.files = 0x7fffffff;
    fs.files_free = 0x7fffffff;
    fs.name_length = 255;
    fs.fragment_size = 4096;
    fs.flags = 0;
    return write_bytes(process, buffer, &fs, sizeof(fs));
}

long sys_fstatfs(struct process *process, u64 descriptor, u64 buffer)
{
    if ((i64)descriptor >= ZFD_BASE) {
        if (!zfd_get(process, (int)descriptor))
            return -EBADF_CODE;
        return fill_statfs(process, buffer);
    }
    int is_dir = 0;
    u64 size = 0;
    if (vfs_fstat(process, (int)descriptor, &is_dir, &size, NULL, 0) != 0)
        return -EBADF_CODE;
    return fill_statfs(process, buffer);
}

long sys_statfs(struct process *process, u64 path_pointer, u64 buffer)
{
    char path[VFS_PATH_MAX];
    long resolved = sys_resolve_user_path(process, AT_FDCWD, path_pointer,
                                          path, sizeof(path));
    if (resolved != 0)
        return resolved;
    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -ENOENT_CODE;
    return fill_statfs(process, buffer);
}

long sys_umask(struct process *process, u64 mask)
{
    u32 previous = process->umask_value;
    process->umask_value = (u32)mask & 0777u;
    return (long)previous;
}

long sys_fchdir(struct process *process, u64 descriptor)
{
    char path[VFS_PATH_MAX];
    int is_dir = 0;
    u64 size = 0;
    if (vfs_fstat(process, (int)descriptor, &is_dir, &size, path,
                  sizeof(path)) != 0)
        return -EBADF_CODE;
    if (!is_dir)
        return -ENOTDIR_CODE;
    memcpy(process->cwd, path, strlen(path) + 1);
    return 0;
}

long sys_fsync(struct process *process, u64 descriptor)
{
    if ((i64)descriptor >= ZFD_BASE)
        return zfd_get(process, (int)descriptor) ? 0 : -EBADF_CODE;
    int is_dir = 0;
    u64 size = 0;
    return vfs_fstat(process, (int)descriptor, &is_dir, &size, NULL, 0) == 0
               ? 0 : -EBADF_CODE;
}

long sys_msync(struct process *process, u64 address, u64 length, u64 flags)
{
    if (flags & ~(u64)0x7)              /* ASYNC|INVALIDATE|SYNC */
        return -EINVAL_CODE;
    if (user_range_ok(process, address, length) != 1)
        return -ENOMEM_CODE;
    return 0;
}

long sys_mlock(struct process *process, u64 address, u64 length)
{
    (void)process;
    (void)address;
    (void)length;
    return 0;
}

long sys_mincore(struct process *process, u64 address, u64 length,
                 u64 vector)
{
    u64 pages = (length + 4095) / 4096;
    if (pages == 0)
        return 0;
    if (user_range_ok(process, address, length) != 1)
        return -ENOMEM_CODE;
    if (pages > 65536)
        return -EINVAL_CODE;
    u8 *scratch = kmalloc((usize)pages);
    if (!scratch)
        return -ENOMEM_CODE;
    memset(scratch, 1, (usize)pages);
    int status = process_user_write(process, vector, scratch, pages);
    kfree(scratch);
    return status == 0 ? 0 : -EFAULT_CODE;
}

/* Positional I/O on a zfd object emulates the offset with lseek(). */
static long zfd_pread(struct process *process, u64 descriptor, u64 buffer,
                      u64 count, u64 offset)
{
    long saved = sys_ipc_lseek(process, descriptor, 0, SEEK_CUR);
    if (saved < 0)
        return -ESPIPE_CODE;
    if (sys_ipc_lseek(process, descriptor, offset, SEEK_SET) < 0)
        return -ESPIPE_CODE;
    long got = sys_fd_read(process, descriptor, buffer, count);
    sys_ipc_lseek(process, descriptor, (u64)saved, SEEK_SET);
    return got;
}

static long zfd_pwrite(struct process *process, u64 descriptor, u64 buffer,
                       u64 count, u64 offset)
{
    struct zfd_entry *entry = zfd_get(process, (int)descriptor);
    if (!entry)
        return -EBADF_CODE;
    /* A memfd grows on a positional write past EOF, like a regular file. */
    if (entry->type == ZFD_TYPE_MEMFD) {
        u64 end = 0;
        if (memfd_seek((struct memfd *)entry->object, &end, 0, SEEK_END) >= 0 &&
            offset + count > end) {
            if (memfd_truncate((struct memfd *)entry->object,
                               offset + count) != 0)
                return -ENOMEM_CODE;
        }
    }
    long saved = sys_ipc_lseek(process, descriptor, 0, SEEK_CUR);
    if (saved < 0)
        return -ESPIPE_CODE;
    if (sys_ipc_lseek(process, descriptor, offset, SEEK_SET) < 0)
        return -ESPIPE_CODE;
    long put = sys_fd_write(process, descriptor, buffer, count);
    sys_ipc_lseek(process, descriptor, (u64)saved, SEEK_SET);
    return put;
}

long sys_pread64(struct process *process, u64 descriptor, u64 buffer,
                 u64 count, u64 offset)
{
    if ((i64)descriptor >= ZFD_BASE)
        return zfd_pread(process, descriptor, buffer, count, offset);
    if ((i64)descriptor < VFS_FD_BASE)
        return -EBADF_CODE;
    if (user_range_ok(process, buffer, count) != 1)
        return -EFAULT_CODE;
    long got = vfs_pread(process, (int)descriptor,
                         (void *)(uintptr_t)buffer, count, offset);
    return got < 0 ? -EIO_CODE : got;
}

long sys_pwrite64(struct process *process, u64 descriptor, u64 buffer,
                  u64 count, u64 offset)
{
    if ((i64)descriptor >= ZFD_BASE)
        return zfd_pwrite(process, descriptor, buffer, count, offset);
    if ((i64)descriptor < VFS_FD_BASE)
        return -EBADF_CODE;
    if (user_range_ok(process, buffer, count) != 1)
        return -EFAULT_CODE;
    long put = vfs_pwrite(process, (int)descriptor,
                          (const void *)(uintptr_t)buffer, count, offset);
    return put < 0 ? -EIO_CODE : put;
}

static long positional_vector(struct process *process, u64 descriptor,
                              u64 iovec_pointer, u64 count, u64 offset,
                              int write)
{
    if (count == 0)
        return 0;
    if (count > 1024)
        return -EINVAL_CODE;
    if (user_range_ok(process, iovec_pointer,
                      count * sizeof(struct linux_iovec2)) != 1)
        return -EFAULT_CODE;
    long total = 0;
    for (u64 i = 0; i < count; i++) {
        struct linux_iovec2 vector;
        memcpy(&vector,
               (const void *)(uintptr_t)(iovec_pointer +
                                         i * sizeof(vector)),
               sizeof(vector));
        if (vector.length == 0)
            continue;
        if (user_range_ok(process, vector.base, vector.length) != 1)
            return total > 0 ? total : -EFAULT_CODE;
        long done = write
                        ? sys_pwrite64(process, descriptor, vector.base,
                                       vector.length, offset)
                        : sys_pread64(process, descriptor, vector.base,
                                      vector.length, offset);
        if (done < 0)
            return total > 0 ? total : done;
        total += done;
        offset += (u64)done;
        if ((u64)done < vector.length)
            break;
    }
    return total;
}

long sys_preadv(struct process *process, u64 descriptor, u64 iovec_pointer,
                u64 count, u64 offset)
{
    return positional_vector(process, descriptor, iovec_pointer, count,
                             offset, 0);
}

long sys_pwritev(struct process *process, u64 descriptor, u64 iovec_pointer,
                 u64 count, u64 offset)
{
    return positional_vector(process, descriptor, iovec_pointer, count,
                             offset, 1);
}

long sys_times(struct process *process, u64 tms_pointer)
{
    u64 ticks = timer_ticks();
    if (tms_pointer) {
        i64 values[4];
        values[0] = (i64)ticks;         /* tms_utime */
        values[1] = 0;                  /* tms_stime */
        values[2] = 0;                  /* tms_cutime */
        values[3] = 0;                  /* tms_cstime */
        if (write_bytes(process, tms_pointer, values, sizeof(values)) != 0)
            return -EFAULT_CODE;
    }
    return (long)ticks;
}

long sys_getcpu(struct process *process, u64 cpu_pointer, u64 node_pointer,
                u64 cache_pointer)
{
    (void)cache_pointer;
    u32 zero = 0;
    if (cpu_pointer && write_bytes(process, cpu_pointer, &zero,
                                   sizeof(zero)) != 0)
        return -EFAULT_CODE;
    if (node_pointer && write_bytes(process, node_pointer, &zero,
                                    sizeof(zero)) != 0)
        return -EFAULT_CODE;
    return 0;
}

long sys_sched_getparam(struct process *process, u64 pid, u64 param_pointer)
{
    (void)pid;
    i32 priority = 0;
    return write_bytes(process, param_pointer, &priority, sizeof(priority));
}

long sys_sched_getscheduler(struct process *process, u64 pid)
{
    (void)process;
    (void)pid;
    return 0;                            /* SCHED_OTHER */
}

long sys_getpriority(struct process *process, u64 which, u64 who)
{
    (void)process;
    (void)which;
    (void)who;
    return 0;                            /* nice 0 */
}

long sys_setpriority(struct process *process, u64 which, u64 who, u64 value)
{
    (void)process;
    (void)which;
    (void)who;
    (void)value;
    return 0;
}

long sys_clock_nanosleep(struct process *process, u64 clock_id, u64 flags,
                         u64 request_pointer, u64 remain_pointer)
{
    if (flags & ~(u64)TIMER_ABSTIME)
        return -EINVAL_CODE;
    struct linux_timespec2 request;
    if (read_bytes(process, request_pointer, &request, sizeof(request)) != 0)
        return -EFAULT_CODE;
    if (request.seconds < 0 || request.nanoseconds < 0 ||
        request.nanoseconds >= 1000000000)
        return -EINVAL_CODE;

    if (flags & TIMER_ABSTIME) {
        struct linux_timespec2 now;
        if (clock_id == 0) {
            if (realtime_now(&now) != 0)
                return -EINVAL_CODE;
        } else if (clock_id == 1 || clock_id == 4 || clock_id == 7) {
            u64 ns = timer_now_ns();
            now.seconds = (i64)(ns / 1000000000ULL);
            now.nanoseconds = (i64)(ns % 1000000000ULL);
        } else {
            return -EINVAL_CODE;
        }
        i64 delta_s = request.seconds - now.seconds;
        i64 delta_ns = request.nanoseconds - now.nanoseconds;
        if (delta_ns < 0) {
            delta_s--;
            delta_ns += 1000000000;
        }
        if (delta_s < 0)
            return 0;
        request.seconds = delta_s;
        request.nanoseconds = delta_ns;
    } else if (clock_id != 0 && clock_id != 1 && clock_id != 4 &&
               clock_id != 7) {
        return -EINVAL_CODE;
    }
    return sys_nanosleep(process, request_pointer, remain_pointer) == 0
               ? 0 : -EFAULT_CODE;
}

long sys_sysinfo(struct process *process, u64 info_pointer)
{
    struct pmm_stats stats;
    pmm_get_stats(&stats);
    u32 hz = timer_hz() ? timer_hz() : 1;
    struct linux_sysinfo info;
    memset(&info, 0, sizeof(info));
    info.uptime = (i64)(timer_ticks() / hz);
    info.totalram = stats.managed_pages * 4096ULL;
    info.freeram = stats.free_pages * 4096ULL;
    info.mem_unit = 1;
    return write_bytes(process, info_pointer, &info, sizeof(info));
}

long sys_rt_tgsigqueueinfo(struct process *process, u64 tgid, u64 tid,
                           u64 signal, u64 info_pointer)
{
    (void)tgid;
    (void)tid;
    (void)info_pointer;
    int signo = (int)(signal & 0xffffffffu);
    if (signo <= 0 || signo >= ZOS_NSIG)
        return -EINVAL_CODE;
    if (process->exiting)
        return 0;
    process->sig_pending |= 1ULL << (signo - 1);
    return 0;
}

#define LINUX_MAP_SHARED    0x01
#define LINUX_MAP_PRIVATE   0x02
#define LINUX_MAP_FIXED     0x10
#define LINUX_MAP_ANONYMOUS 0x20

/* Linux ABI mmap: rax number, then rdi/rsi/rdx/r10/r8/r9.  glibc's
 * __mmap and the dynamic loader's early allocator use this shape; the
 * native call 54 takes a pointer to struct zos_mmap_args instead. */
long sys_linux_mmap(struct process *process, u64 address, u64 length,
                    u64 protection, u64 flags, u64 descriptor, u64 offset)
{
    if (length == 0)
        return -EINVAL_CODE;
    if (flags & LINUX_MAP_ANONYMOUS) {
        if ((flags & LINUX_MAP_FIXED) && (address & 0xFFF))
            return -EINVAL_CODE;
        long mapped = process_anon_mmap(process, address, length,
                                        (u32)protection,
                                        (u32)(flags & LINUX_MAP_FIXED));
        kprintf("[mmap] anon addr 0x%llx len 0x%llx prot %llx flags %llx "
                "-> 0x%llx\n", address, length, protection, flags, mapped);
        return mapped;
    }
    if ((i64)descriptor >= ZFD_BASE) {
        struct zfd_entry *entry = zfd_get(process, (int)descriptor);
        if (!entry || entry->type != ZFD_TYPE_MEMFD || offset != 0)
            return -ENODEV_CODE;
        u64 mapped = memfd_mmap((struct memfd *)entry->object, process,
                                length, offset);
        return mapped ? (long)mapped : -ENOMEM_CODE;
    }
    return -ENODEV_CODE;
}
