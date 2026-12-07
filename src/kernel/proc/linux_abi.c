/*
 * Zhaoxu OS - Linux ABI syscalls 118-146.
 *
 * This is the surface a stock glibc 2.44 build and Mesa's loader expect but
 * the older POSIX subset never carried: openat()/newfstatat() with the Linux
 * x86_64 struct stat, getdents64(), readv()/writev(), ppoll(), sched_yield(),
 * the identity calls, nanosleep()/clock_getres(), mremap(), prctl(),
 * sigaltstack(), the *at() family, dup3()/pipe2(), wait4() and the session
 * calls.  Path arguments resolve against a per-process working directory.
 *
 * All handlers return -errno on failure, matching calls 86 and up.
 */
#include <kprintf.h>
#include <mem.h>
#include <memfd.h>
#include <string.h>
#include <thread.h>
#include <timer.h>
#include <types.h>
#include <vfs.h>
#include <zfd.h>

#include "io_syscall.h"
#include "linux_abi.h"
#include "process_internal.h"

#define AT_FDCWD        (-100)
#define AT_SYMLINK_NOFOLLOW 0x100
#define AT_REMOVEDIR    0x200
#define AT_EMPTY_PATH   0x1000

#define O_ACCMODE       0x3
#define O_RDONLY        0
#define O_CREAT         0x40
#define O_EXCL          0x80
#define O_TRUNC         0x200
#define O_APPEND        0x400
#define O_NONBLOCK      0x800
#define O_DIRECTORY     0x10000
#define O_NOFOLLOW      0x20000
#define O_CLOEXEC       0x80000

#define EPERM_CODE   1
#define ENOENT_CODE  2
#define EIO_CODE     5
#define EBADF_CODE   9
#define ECHILD_CODE  10
#define EAGAIN_CODE  11
#define ENOMEM_CODE  12
#define EACCES_CODE  13
#define EFAULT_CODE  14
#define EEXIST_CODE  17
#define ENOTDIR_CODE 20
#define EINVAL_CODE  22
#define EMFILE_CODE  24
#define ENOSPC_CODE  28
#define ESPIPE_CODE  29
#define ERANGE_CODE  34
#define ENAMETOOLONG_CODE 36
#define ENOSYS_CODE  38
#define ENOTSUP_CODE 95

#define DT_UNKNOWN 0
#define DT_DIR     4
#define DT_REG     8

#define S_IFIFO  0010000u
#define S_IFSOCK 0140000u

#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif

#ifndef WNOHANG
#define WNOHANG   1
#define WUNTRACED 2
#define WCONTINUED 8
#endif

#ifndef MREMAP_MAYMOVE
#define MREMAP_MAYMOVE 1
#define MREMAP_FIXED   2
#endif

struct linux_timespec {
    i64 seconds;
    i64 nanoseconds;
};

/* Linux x86_64 struct stat, 144 bytes.  The glibc port's bits/stat.h uses
 * this exact layout so no conversion happens on either side. */
struct linux_stat {
    u64 device;
    u64 inode;
    u64 nlink;
    u32 mode;
    u32 uid;
    u32 gid;
    u32 pad0;
    u64 rdev;
    i64 size;
    i64 blksize;
    i64 blocks;
    i64 atime_sec;
    i64 atime_nsec;
    i64 mtime_sec;
    i64 mtime_nsec;
    i64 ctime_sec;
    i64 ctime_nsec;
    i64 reserved[3];
};

struct linux_iovec {
    u64 base;
    u64 length;
};

struct linux_dirent64 {
    u64 inode;
    i64 offset;
    u16 record_length;
    u8 type;
    char name[];
} __attribute__((packed));

struct linux_stack {
    u64 sp;
    i32 flags;
    u32 pad;
    u64 size;
};

#define SS_DISABLE     2
#define SS_AUTODISARM  (1u << 31)
#define MINSIGSTKSZ    2048

static u64 path_hash(const char *path)
{
    u64 hash = 1469598103934665603ULL;
    for (const unsigned char *cursor = (const unsigned char *)path; *cursor;
         cursor++) {
        hash ^= *cursor;
        hash *= 1099511628211ULL;
    }
    return hash ? hash : 1;
}

/* Lexically resolve "." and ".." so chdir("/a/..") and relative opens do not
 * depend on the filesystem's literal-component lookup. */
static int canonicalize(const char *input, char *out, usize capacity)
{
    if (!input || input[0] != '/' || capacity < 2)
        return -1;
    usize used = 1;
    out[0] = '/';

    const char *cursor = input;
    while (*cursor) {
        while (*cursor == '/')
            cursor++;
        if (!*cursor)
            break;
        const char *start = cursor;
        while (*cursor && *cursor != '/')
            cursor++;
        usize length = (usize)(cursor - start);

        if (length == 1 && start[0] == '.')
            continue;
        if (length == 2 && start[0] == '.' && start[1] == '.') {
            while (used > 1 && out[used - 1] != '/')
                used--;
            if (used > 1)
                used--;
            out[used] = 0;
            if (used == 0) {
                out[0] = '/';
                used = 1;
            }
            continue;
        }

        if (used > 1) {
            if (used + 1 >= capacity)
                return -1;
            out[used++] = '/';
        }
        if (used + length >= capacity)
            return -1;
        memcpy(out + used, start, length);
        used += length;
        out[used] = 0;
    }
    out[used] = 0;
    if (used == 0) {
        out[0] = '/';
        out[1] = 0;
    }
    return 0;
}

/* Resolve `path` for a descriptor-relative call.  Returns 0 and fills `out`,
 * or a negative errno. */
static long resolve_at(struct process *process, i64 dirfd, u64 user_path,
                       char *out, usize capacity)
{
    char raw[VFS_PATH_MAX];
    if (copy_path_from_user(process, raw, sizeof(raw), user_path) != 0)
        return -ENAMETOOLONG_CODE;
    if (raw[0] == 0)
        return -ENOENT_CODE;
    if (raw[0] == '/')
        return canonicalize(raw, out, capacity) == 0 ? 0
                                                     : -ENAMETOOLONG_CODE;

    char base[VFS_PATH_MAX];
    if (dirfd == AT_FDCWD) {
        memcpy(base, process->cwd, sizeof(base));
    } else {
        int is_dir = 0;
        if (dirfd < VFS_FD_BASE)
            return -EBADF_CODE;
        if (vfs_fstat(process, (int)dirfd, &is_dir, NULL, base,
                      sizeof(base)) != 0)
            return -EBADF_CODE;
        if (!is_dir)
            return -ENOTDIR_CODE;
    }

    char joined[VFS_PATH_MAX * 2];
    usize base_length = strlen(base);
    usize raw_length = strlen(raw);
    if (base_length + 1 + raw_length + 1 > sizeof(joined))
        return -ENAMETOOLONG_CODE;
    memcpy(joined, base, base_length);
    joined[base_length] = '/';
    memcpy(joined + base_length + 1, raw, raw_length + 1);
    return canonicalize(joined, out, capacity) == 0 ? 0
                                                    : -ENAMETOOLONG_CODE;
}

/* Shared with the legacy open() so a relative path resolves against the
 * process working directory there too. */
long sys_resolve_user_path(struct process *process, i64 dirfd, u64 user_path,
                           char *out, usize capacity)
{
    return resolve_at(process, dirfd, user_path, out, capacity);
}

static void fill_stat(struct linux_stat *stat, const char *path, int is_dir,
                      u64 size)
{
    memset(stat, 0, sizeof(*stat));
    stat->device = 1;
    stat->inode = path_hash(path);
    stat->nlink = is_dir ? 2 : 1;
    /* There is no permission model yet; every file is readable, and the
     * executable bit must be visible to shells and toybox's test. */
    stat->mode = is_dir ? (0040000u | 0755u) : (0100000u | 0755u);
    stat->blksize = 4096;
    stat->blocks = (i64)((size + 511) / 512);
    stat->size = (i64)size;
}

static long write_stat(struct process *process, u64 pointer,
                       const struct linux_stat *stat)
{
    if (user_range_ok(process, pointer, sizeof(*stat)) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, pointer, stat, sizeof(*stat)) == 0
               ? 0 : -EFAULT_CODE;
}

long sys_openat(struct process *process, u64 dirfd, u64 path_pointer,
                u64 flags, u64 mode)
{
    (void)mode;
    char path[VFS_PATH_MAX];
    long resolved = resolve_at(process, (i64)dirfd, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;

    int is_dir = 0;
    u64 size = 0;
    int exists = vfs_stat(path, &is_dir, &size) == 0;
    if ((flags & O_DIRECTORY) && (!exists || !is_dir))
        return exists ? -ENOTDIR_CODE : -ENOENT_CODE;
    if ((flags & O_CREAT) && (flags & O_EXCL) && exists)
        return -EEXIST_CODE;

    if ((flags & O_ACCMODE) != O_RDONLY) {
        int fd = vfs_open_write(process, path, (flags & O_CREAT) != 0,
                                (flags & O_TRUNC) != 0,
                                (flags & O_APPEND) != 0);
        if (fd < 0)
            return exists ? -EACCES_CODE : -ENOENT_CODE;
        return fd;
    }

    if (!exists)
        return -ENOENT_CODE;
    if (flags & O_TRUNC)
        return -EACCES_CODE;

    int fd = vfs_open(process, path);
    if (fd < 0)
        return -EMFILE_CODE;
    return fd;
}

long sys_newfstatat(struct process *process, u64 dirfd, u64 path_pointer,
                    u64 stat_pointer, u64 flags)
{
    char path[VFS_PATH_MAX];
    if (flags & AT_EMPTY_PATH) {
        char raw[2];
        if (copy_path_from_user(process, raw, sizeof(raw), path_pointer) == 0 &&
            raw[0] == 0)
            return sys_fstat(process, dirfd, stat_pointer);
    }
    long resolved = resolve_at(process, (i64)dirfd, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;

    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -ENOENT_CODE;
    struct linux_stat stat;
    fill_stat(&stat, path, is_dir, size);
    return write_stat(process, stat_pointer, &stat);
}

/* fstat() on a zfd object: memfds report their real size, sockets and the
 * event objects report an anonymous inode. */
static long zfd_fstat(struct process *process, int fd, u64 stat_pointer)
{
    struct zfd_entry *entry = zfd_get(process, fd);
    if (!entry)
        return -EBADF_CODE;

    struct linux_stat stat;
    memset(&stat, 0, sizeof(stat));
    stat.device = 1;
    stat.inode = path_hash("zfd") ^ (u64)fd;
    stat.nlink = 1;
    stat.blksize = 4096;

    if (entry->type == ZFD_TYPE_MEMFD) {
        u64 offset = 0;
        if (memfd_seek((struct memfd *)entry->object, &offset, 0, SEEK_END) >=
            0)
            stat.size = (i64)offset;
        stat.mode = 0100000u | 0600u;
    } else if (entry->type == ZFD_TYPE_SOCKET) {
        stat.mode = S_IFSOCK | 0600u;
    } else {
        stat.mode = S_IFIFO | 0600u;
    }
    return write_stat(process, stat_pointer, &stat);
}

long sys_fstat(struct process *process, u64 descriptor, u64 stat_pointer)
{
    if ((i64)descriptor >= ZFD_BASE)
        return zfd_fstat(process, (int)descriptor, stat_pointer);

    int is_dir = 0;
    u64 size = 0;
    char path[VFS_PATH_MAX];
    if (vfs_fstat(process, (int)descriptor, &is_dir, &size, path,
                  sizeof(path)) != 0)
        return -EBADF_CODE;
    struct linux_stat stat;
    fill_stat(&stat, path, is_dir, size);
    return write_stat(process, stat_pointer, &stat);
}

static usize dirent_length(usize name_length)
{
    return (19 + name_length + 1 + 7) & ~(usize)7;
}

static int emit_dirent(char *buffer, usize capacity, usize used, u64 inode,
                       i64 next_offset, const char *name, u8 type)
{
    usize name_length = strlen(name);
    usize length = dirent_length(name_length);
    if (used + length > capacity)
        return -1;
    struct linux_dirent64 *entry = (struct linux_dirent64 *)(buffer + used);
    entry->inode = inode;
    entry->offset = next_offset;
    entry->record_length = (u16)length;
    entry->type = type;
    memcpy(entry->name, name, name_length + 1);
    return (int)length;
}

long sys_getdents64(struct process *process, u64 descriptor, u64 buffer,
                    u64 count)
{
    if (count < 32 || count > 65536)
        return -EINVAL_CODE;
    if (user_range_ok(process, buffer, count) != 1)
        return -EFAULT_CODE;

    /* The directory cookie lives in the process's own file table; vfs_seek()
     * exposes it for directories, which is why it accepts any non-negative
     * value instead of a byte bound. */
    long cookie = vfs_seek(process, (int)descriptor, 0, SEEK_CUR);
    if (cookie < 0)
        return -EBADF_CODE;

    char *scratch = kmalloc((usize)count);
    if (!scratch)
        return -ENOMEM_CODE;
    usize used = 0;
    int finished = 0;
    /* Cookie 0/1 are the synthetic dot entries; real entries start at cookie
     * 2, so a resumed call must continue at the same directory index. */
    u64 entry_index = cookie >= 2 ? (u64)(cookie - 2) : 0;

    while (!finished) {
        char name[VFS_PATH_MAX];
        int is_dir = 0;
        u64 size = 0;
        u8 type = DT_REG;
        u64 inode = 0;
        const char *entry_name = name;

        if (cookie == 0) {
            strcpy(name, ".");
            is_dir = 1;
            entry_name = name;
            inode = path_hash(".");
        } else if (cookie == 1) {
            strcpy(name, "..");
            is_dir = 1;
            entry_name = name;
            inode = path_hash("..");
        } else {
            int status = vfs_dir_entry(process, (int)descriptor,
                                       entry_index, name, sizeof(name),
                                       &is_dir, &size);
            if (status < 0) {
                kfree(scratch);
                return -ENOTDIR_CODE;
            }
            if (status == 0) {
                finished = 1;
                break;
            }
            entry_index++;
            inode = path_hash(name);
        }
        if (is_dir)
            type = DT_DIR;

        int written = emit_dirent(scratch, (usize)count, used, inode,
                                  cookie + 1, entry_name, type);
        if (written < 0) {
            if (used == 0) {
                kfree(scratch);
                return -EINVAL_CODE;
            }
            finished = 1;
            break;
        }
        used += (usize)written;
        cookie++;
    }

    if (process_user_write(process, buffer, scratch, used) != 0) {
        kfree(scratch);
        return -EFAULT_CODE;
    }
    kfree(scratch);
    vfs_seek(process, (int)descriptor, cookie, SEEK_SET);
    return (long)used;
}

/* Shared readv/writev loop: validation once, then one call per iovec through
 * the ordinary descriptor paths. */
static long vector_io(struct process *process, u64 descriptor,
                      u64 iovec_pointer, u64 count, int write)
{
    if (count == 0)
        return 0;
    if (count > 1024)
        return -EINVAL_CODE;
    if (user_range_ok(process, iovec_pointer,
                      count * sizeof(struct linux_iovec)) != 1)
        return -EFAULT_CODE;

    long total = 0;
    for (u64 i = 0; i < count; i++) {
        struct linux_iovec vector;
        memcpy(&vector,
               (const void *)(uintptr_t)(iovec_pointer +
                                         i * sizeof(struct linux_iovec)),
               sizeof(vector));
        if (vector.length == 0)
            continue;
        if (user_range_ok(process, vector.base, vector.length) != 1)
            return total > 0 ? total : -EFAULT_CODE;

        long result = write
                          ? sys_fd_write(process, descriptor, vector.base,
                                         vector.length)
                          : sys_fd_read(process, descriptor, vector.base,
                                        vector.length);
        if (result < 0)
            return total > 0 ? total : -EIO_CODE;
        total += result;
        if ((u64)result < vector.length)
            break;
    }
    return total;
}

long sys_readv(struct process *process, u64 descriptor, u64 iovec_pointer,
               u64 count)
{
    return vector_io(process, descriptor, iovec_pointer, count, 0);
}

long sys_writev(struct process *process, u64 descriptor, u64 iovec_pointer,
                u64 count)
{
    return vector_io(process, descriptor, iovec_pointer, count, 1);
}

long sys_ppoll(struct process *process, u64 fds_pointer, u64 count,
               u64 timeout_pointer, u64 sigmask_pointer, u64 sigsetsize)
{
    i64 timeout_ms = -1;
    if (timeout_pointer) {
        struct linux_timespec timeout;
        if (user_range_ok(process, timeout_pointer, sizeof(timeout)) != 1)
            return -EFAULT_CODE;
        memcpy(&timeout, (const void *)(uintptr_t)timeout_pointer,
               sizeof(timeout));
        if (timeout.seconds < 0 || timeout.nanoseconds < 0 ||
            timeout.nanoseconds >= 1000000000)
            return -EINVAL_CODE;
        u64 ms = (u64)timeout.seconds * 1000u +
                 ((u64)timeout.nanoseconds + 999999u) / 1000000u;
        timeout_ms = ms > 0x7fffffff ? 0x7fffffff : (i64)ms;
    }

    u64 saved_mask = process->sig_blocked;
    if (sigmask_pointer) {
        if (sigsetsize != sizeof(u64))
            return -EINVAL_CODE;
        if (user_range_ok(process, sigmask_pointer, sizeof(u64)) != 1)
            return -EFAULT_CODE;
        memcpy(&process->sig_blocked,
               (const void *)(uintptr_t)sigmask_pointer, sizeof(u64));
    }

    long result = sys_ipc_poll(process, fds_pointer, count,
                               (u64)timeout_ms);
    if (sigmask_pointer)
        process->sig_blocked = saved_mask;
    return result < 0 ? -EIO_CODE : result;
}

long sys_getcwd(struct process *process, u64 buffer, u64 capacity)
{
    usize length = strlen(process->cwd) + 1;
    if (capacity < length)
        return -ERANGE_CODE;
    if (user_range_ok(process, buffer, length) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, buffer, process->cwd, length) == 0
               ? (long)length : -EFAULT_CODE;
}

long sys_chdir(struct process *process, u64 path_pointer)
{
    char path[VFS_PATH_MAX];
    long resolved = resolve_at(process, AT_FDCWD, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;

    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -ENOENT_CODE;
    if (!is_dir)
        return -ENOTDIR_CODE;
    memcpy(process->cwd, path, strlen(path) + 1);
    return 0;
}

long sys_nanosleep(struct process *process, u64 request_pointer,
                   u64 remain_pointer)
{
    (void)remain_pointer;
    struct linux_timespec request;
    if (user_range_ok(process, request_pointer, sizeof(request)) != 1)
        return -EFAULT_CODE;
    memcpy(&request, (const void *)(uintptr_t)request_pointer,
           sizeof(request));
    if (request.seconds < 0 || request.nanoseconds < 0 ||
        request.nanoseconds >= 1000000000)
        return -EINVAL_CODE;

    u64 milliseconds = (u64)request.seconds * 1000u +
                       ((u64)request.nanoseconds + 999999u) / 1000000u;
    /* No signal can interrupt the wait yet, so `remain` is never updated;
     * long sleeps are chunked to stay inside the scheduler's tick math. */
    while (milliseconds) {
        u32 chunk = milliseconds > 60000 ? 60000 : (u32)milliseconds;
        thread_sleep_ms(chunk);
        milliseconds -= chunk;
    }
    return 0;
}

long sys_clock_getres(struct process *process, u64 clock_id, u64 pointer)
{
    struct linux_timespec resolution;
    if (clock_id == 0) {              /* CLOCK_REALTIME: RTC seconds */
        resolution.seconds = 1;
        resolution.nanoseconds = 0;
    } else if (clock_id == 1 || clock_id == 4 || clock_id == 7) {
        resolution.seconds = 0;
        resolution.nanoseconds = 1000000000 / timer_hz();
    } else {
        return -EINVAL_CODE;
    }
    if (user_range_ok(process, pointer, sizeof(resolution)) != 1)
        return -EFAULT_CODE;
    return process_user_write(process, pointer, &resolution,
                              sizeof(resolution)) == 0
               ? 0 : -EFAULT_CODE;
}

long sys_mremap(struct process *process, u64 old_address, u64 old_size,
                u64 new_size, u64 flags, u64 new_address)
{
    if (flags & ~(u64)(MREMAP_MAYMOVE))
        return -EINVAL_CODE;
    return process_anon_mremap(process, old_address, old_size, new_size,
                               (u32)flags, new_address);
}

long sys_prctl(struct process *process, u64 option, u64 arg2, u64 arg3,
               u64 arg4, u64 arg5)
{
    (void)arg3;
    (void)arg4;
    (void)arg5;
    switch (option) {
    case 1:                            /* PR_SET_PDEATHSIG */
    case 3:                            /* PR_SET_DUMPABLE */
    case 8:                            /* PR_SET_KEEPCAPS */
    case 21:                           /* PR_SET_SECCOMP (not enforced) */
    case 36:                           /* PR_SET_VMA */
    case 38:                           /* PR_SET_NO_NEW_PRIVS */
    case 41:                           /* PR_SET_THP_DISABLE */
        return 0;
    case 2: {                          /* PR_GET_PDEATHSIG */
        i32 value = 0;
        if (user_range_ok(process, arg2, sizeof(value)) != 1)
            return -EFAULT_CODE;
        return process_user_write(process, arg2, &value, sizeof(value)) == 0
                   ? 0 : -EFAULT_CODE;
    }
    case 4: {                          /* PR_GET_DUMPABLE */
        i32 value = 1;
        if (user_range_ok(process, arg2, sizeof(value)) != 1)
            return -EFAULT_CODE;
        return process_user_write(process, arg2, &value, sizeof(value)) == 0
                   ? 0 : -EFAULT_CODE;
    }
    case 15: {                         /* PR_SET_NAME */
        if (user_range_ok(process, arg2, sizeof(process->name)) != 1)
            return -EFAULT_CODE;
        memcpy(process->name, (const void *)(uintptr_t)arg2,
               sizeof(process->name));
        process->name[sizeof(process->name) - 1] = 0;
        return 0;
    }
    case 16: {                         /* PR_GET_NAME */
        char name[16];
        memcpy(name, process->name, sizeof(name));
        name[sizeof(name) - 1] = 0;
        if (user_range_ok(process, arg2, sizeof(name)) != 1)
            return -EFAULT_CODE;
        return process_user_write(process, arg2, name, sizeof(name)) == 0
                   ? 0 : -EFAULT_CODE;
    }
    case 39: {                         /* PR_GET_NO_NEW_PRIVS */
        i32 value = 0;
        if (user_range_ok(process, arg2, sizeof(value)) != 1)
            return -EFAULT_CODE;
        return process_user_write(process, arg2, &value, sizeof(value)) == 0
                   ? 0 : -EFAULT_CODE;
    }
    default:
        return -EINVAL_CODE;
    }
}

long sys_sigaltstack(struct process *process, u64 new_stack, u64 old_stack)
{
    if (old_stack) {
        struct linux_stack previous;
        previous.sp = process->altstack_sp;
        previous.flags = (i32)process->altstack_flags;
        previous.pad = 0;
        previous.size = process->altstack_size;
        if (user_range_ok(process, old_stack, sizeof(previous)) != 1)
            return -EFAULT_CODE;
        if (process_user_write(process, old_stack, &previous,
                               sizeof(previous)) != 0)
            return -EFAULT_CODE;
    }
    if (new_stack) {
        struct linux_stack next;
        if (user_range_ok(process, new_stack, sizeof(next)) != 1)
            return -EFAULT_CODE;
        memcpy(&next, (const void *)(uintptr_t)new_stack, sizeof(next));
        if (next.flags & ~(SS_DISABLE | SS_AUTODISARM))
            return -EINVAL_CODE;
        if (next.flags & SS_DISABLE) {
            process->altstack_sp = 0;
            process->altstack_size = 0;
            process->altstack_flags = SS_DISABLE;
        } else {
            if (next.size < MINSIGSTKSZ)
                return -ENOMEM_CODE;
            if (user_range_ok(process, next.sp, next.size) != 1)
                return -EFAULT_CODE;
            process->altstack_sp = next.sp;
            process->altstack_size = next.size;
            process->altstack_flags = (u32)next.flags;
        }
    }
    return 0;
}

long sys_unlinkat(struct process *process, u64 dirfd, u64 path_pointer,
                  u64 flags)
{
    char path[VFS_PATH_MAX];
    long resolved = resolve_at(process, (i64)dirfd, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;
    if (flags & AT_REMOVEDIR)
        return vfs_rmdir(path) == 0 ? 0 : -EINVAL_CODE;
    return vfs_unlink(path) == 0 ? 0 : -ENOENT_CODE;
}

long sys_mkdirat(struct process *process, u64 dirfd, u64 path_pointer,
                 u64 mode)
{
    (void)mode;
    char path[VFS_PATH_MAX];
    long resolved = resolve_at(process, (i64)dirfd, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;
    return vfs_mkdir(path) == 0 ? 0 : -EEXIST_CODE;
}

long sys_renameat(struct process *process, u64 old_dirfd, u64 old_pointer,
                  u64 new_dirfd, u64 new_pointer)
{
    char from[VFS_PATH_MAX];
    char to[VFS_PATH_MAX];
    long resolved = resolve_at(process, (i64)old_dirfd, old_pointer, from,
                               sizeof(from));
    if (resolved != 0)
        return resolved;
    resolved = resolve_at(process, (i64)new_dirfd, new_pointer, to,
                          sizeof(to));
    if (resolved != 0)
        return resolved;
    return vfs_rename(from, to) == 0 ? 0 : -EINVAL_CODE;
}

long sys_faccessat(struct process *process, u64 dirfd, u64 path_pointer,
                   u64 mode, u64 flags)
{
    (void)mode;
    if (flags & ~(u64)AT_SYMLINK_NOFOLLOW)
        return -EINVAL_CODE;
    char path[VFS_PATH_MAX];
    long resolved = resolve_at(process, (i64)dirfd, path_pointer, path,
                               sizeof(path));
    if (resolved != 0)
        return resolved;
    int is_dir = 0;
    u64 size = 0;
    return vfs_stat(path, &is_dir, &size) == 0 ? 0 : -ENOENT_CODE;
}

long sys_dup3(struct process *process, u64 oldfd, u64 newfd, u64 flags)
{
    if (oldfd == newfd)
        return -EINVAL_CODE;
    if (flags & ~(u64)O_CLOEXEC)
        return -EINVAL_CODE;
    if (oldfd > 0x7fffffff || newfd > 0x7fffffff)
        return -EBADF_CODE;
    long result = sys_fd_dup2(process, (int)oldfd, (int)newfd);
    return result < 0 ? -EBADF_CODE : result;
}

long sys_pipe2(struct process *process, u64 fds_pointer, u64 flags)
{
    if (flags & ~(u64)(O_CLOEXEC | O_NONBLOCK))
        return -EINVAL_CODE;
    long result = sys_fd_pipe(process, fds_pointer, (u32)flags);
    return result < 0 ? -EMFILE_CODE : result;
}

long sys_wait4(struct process *process, u64 pid, u64 status_pointer,
               u64 options, u64 usage_pointer)
{
    if (options & ~(u64)(WNOHANG | WUNTRACED | WCONTINUED))
        return -EINVAL_CODE;
    if ((i64)pid < -1)
        return -EINVAL_CODE;

    int status = 0;
    long child = process_wait4(process->pid, (i64)pid, (int)options,
                               &status);
    if (child < 0)
        return -ECHILD_CODE;
    if (child == 0)
        return 0;
    if (status_pointer) {
        if (user_range_ok(process, status_pointer, sizeof(int)) != 1)
            return -EFAULT_CODE;
        if (process_user_write(process, status_pointer, &status,
                               sizeof(status)) != 0)
            return -EFAULT_CODE;
    }
    if (usage_pointer) {
        u8 usage[144];
        memset(usage, 0, sizeof(usage));
        if (user_range_ok(process, usage_pointer, sizeof(usage)) != 1)
            return -EFAULT_CODE;
        if (process_user_write(process, usage_pointer, usage,
                               sizeof(usage)) != 0)
            return -EFAULT_CODE;
    }
    return child;
}
