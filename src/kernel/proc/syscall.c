/*
 * Zhaoxu OS - the int 0x80 system call surface.
 *
 * Kept apart from process lifecycle and ELF loading (process.c) so each
 * file owns one responsibility.  user_range_ok/copy_user_string validate
 * every pointer against the calling process address space.
 */
#include "process_internal.h"
#include "io_syscall.h"
#include "linux_abi.h"
#include "linux_abi2.h"
#include "posix_abi.h"

#include <boot.h>
#include <console.h>
#include <dev.h>
#include <drivers.h>
#include <fat32.h>
#include <install.h>
#include <io.h>
#include <ipc.h>
#include <klog.h>
#include <kprintf.h>
#include <mem.h>
#include <memfd.h>
#include <pipe.h>
#include <rtc.h>
#include <shm.h>
#include <smp.h>
#include <string.h>
#include <thread.h>
#include <timer.h>
#include <pty.h>
#include <tty.h>
#include <zfd.h>
#include <types.h>
#include <vfs.h>
#include <zxe_format.h>

#define USER_ADDRESS_LIMIT  0x0000018000000000ULL

#define SYS_EXIT   0
#define SYS_WRITE  1
#define SYS_GETPID 2
#define SYS_OPEN   3
#define SYS_READ   4
#define SYS_CLOSE  5
#define SYS_UPTIME 6
#define SYS_SPAWN       7
#define SYS_WAIT        8
#define SYS_PORT_LISTEN 9
#define SYS_PORT_CONNECT 10
#define SYS_PORT_ACCEPT 11
#define SYS_PORT_SEND   12
#define SYS_PORT_RECV   13
#define SYS_PORT_CLOSE  14
#define SYS_SHM_CREATE  15
#define SYS_SHM_MAP     16
#define SYS_SHM_UNMAP   17
#define SYS_SHM_CLOSE   18
#define SYS_FB_MAP      19
#define SYS_MOUSE       20
#define SYS_KEY         21
#define SYS_SLEEP       22
#define SYS_CPUS        23
#define SYS_RTC         24
#define SYS_READ_PATH   25
#define SYS_PORT_TRY_ACCEPT 26
#define SYS_PORT_TRY_RECV   27
#define SYS_SERIAL_WRITE    28
#define SYS_READDIR         29
#define SYS_DISKS           30
#define SYS_INSTALL         31
#define SYS_WRITE_FILE      32
#define SYS_UNLINK          33
#define SYS_DATA_VOLUME     34
#define SYS_DEV_ALLOC       35
#define SYS_BOOT_FONT       36
#define SYS_SPAWN_ARG       37
#define SYS_BLK_COUNT       38
#define SYS_BLK_INFO        39
#define SYS_BLK_READ        40
#define SYS_BLK_WRITE       41
#define SYS_BLK_FLUSH       42
#define SYS_SOCKET          43
#define SYS_BIND            44
#define SYS_LISTEN          45
#define SYS_ACCEPT          46
#define SYS_CONNECT         47
#define SYS_SENDMSG         48
#define SYS_RECVMSG         49
#define SYS_POLL            50
#define SYS_MEMFD_CREATE    51
#define SYS_FTRUNCATE       52
#define SYS_LSEEK           53
#define SYS_MMAP            54
#define SYS_MUNMAP          55
#define SYS_FCNTL           56
#define SYS_SOCKETPAIR      57
#define SYS_BOOT_WALLPAPER  58
#define SYS_MEMFD_PHYS      59
#define SYS_MAP_PHYS        60
#define SYS_EVENTFD         61
#define SYS_TIMERFD_CREATE  62
#define SYS_TIMERFD_SETTIME 63
#define SYS_TIMERFD_GETTIME 64
#define SYS_EPOLL_CREATE1   65
#define SYS_EPOLL_CTL       66
#define SYS_EPOLL_WAIT      67
#define SYS_INSTALL_ERROR   68
#define SYS_REBOOT          69
#define SYS_INSTALL_PROGRESS 70
#define SYS_INSTALL_CONFIG 71
#define SYS_FORK            72
#define SYS_EXEC            73
#define SYS_PIPE            74
#define SYS_DUP2            75
#define SYS_IOCTL           76
#define SYS_STAT            77
#define SYS_GETPPID         78
#define SYS_CONSOLE_COLOR   79
#define SYS_PTY             80
#define SYS_KLOG            81
#define SYS_MKDIR           82
#define SYS_RMDIR           83
#define SYS_RENAME          84
#define SYS_BRK             85
#define SYS_MPROTECT        86
#define SYS_MADVISE         87
#define SYS_ARCH_PRCTL      88
#define SYS_SET_TID_ADDRESS 89
#define SYS_GETTID          90
#define SYS_EXIT_GROUP      91
#define SYS_FUTEX           92
#define SYS_RT_SIGACTION    93
#define SYS_RT_SIGPROCMASK  94
#define SYS_RT_SIGRETURN    95
#define SYS_TGKILL          96
#define SYS_KILL            97
#define SYS_GETRANDOM       98
#define SYS_CLOCK_GETTIME   99
#define SYS_SET_ROBUST_LIST 100
#define SYS_PRLIMIT64       101
#define SYS_GETRLIMIT       102
#define SYS_UNAME           103
#define SYS_ACCESS          104
#define SYS_READLINK        105
#define SYS_LAST_ERROR      112
#define SYS_CONSOLE_CLEAR   113
#define SYS_ZXE_STUB_ALLOC  114
#define SYS_ZXE_STUB_SEAL   115
#define SYS_ZXE_DLOPEN      116
#define SYS_ZXE_DLCLOSE     117
/* Linux ABI batch: path, stat/dirent, vector I/O, identity and misc calls.
 * Numbers two-sided with user/userlib.h and the glibc port's bits/syscall.h. */
#define SYS_OPENAT          118
#define SYS_NEWFSTATAT      119
#define SYS_FSTAT           120
#define SYS_GETDENTS64      121
#define SYS_READV           122
#define SYS_WRITEV          123
#define SYS_PPOLL           124
#define SYS_SCHED_YIELD     125
#define SYS_GETCWD          126
#define SYS_CHDIR           127
#define SYS_GETUID          128
#define SYS_GETEUID         129
#define SYS_GETGID          130
#define SYS_GETEGID         131
#define SYS_NANOSLEEP       132
#define SYS_CLOCK_GETRES    133
#define SYS_MREMAP          134
#define SYS_PRCTL           135
#define SYS_SIGALTSTACK     136
#define SYS_UNLINKAT        137
#define SYS_MKDIRAT         138
#define SYS_RENAMEAT        139
#define SYS_FACCESSAT       140
#define SYS_DUP3            141
#define SYS_PIPE2           142
#define SYS_WAIT4           143
#define SYS_GETPGID         144
#define SYS_SETPGID         145
#define SYS_SETSID          146
#define SYS_CLONE           147
/* Linux ABI second batch (kernel/proc/linux_abi2.c): statx, timestamps,
 * positional I/O, affinity, rt signal waits, sysinfo and the rest. */
#define SYS_STATX           148
#define SYS_UTIMENSAT       149
#define SYS_FCHMOD          150
#define SYS_FCHMODAT        151
#define SYS_READLINKAT      152
#define SYS_SYMLINKAT       153
#define SYS_SENDFILE        154
#define SYS_GETTIMEOFDAY    155
#define SYS_GETRUSAGE       156
#define SYS_SCHED_GETAFFINITY 157
#define SYS_SCHED_SETAFFINITY 158
#define SYS_EPOLL_PWAIT     159
#define SYS_RT_SIGPENDING   160
#define SYS_RT_SIGSUSPEND   161
#define SYS_RT_SIGTIMEDWAIT 162
#define SYS_FALLOCATE       163
#define SYS_OPENAT2         164
#define SYS_FSTATFS         165
#define SYS_STATFS          166
#define SYS_UMASK           167
#define SYS_FCHDIR          168
#define SYS_FSYNC           169
#define SYS_FDATASYNC       170
#define SYS_MSYNC           171
#define SYS_MLOCK           172
#define SYS_MUNLOCK         173
#define SYS_MINCORE         174
#define SYS_PREAD64         175
#define SYS_PWRITE64        176
#define SYS_PREADV          177
#define SYS_PWRITEV         178
#define SYS_TIMES           179
#define SYS_GETCPU          180
#define SYS_SCHED_GETPARAM  181
#define SYS_SCHED_GETSCHEDULER 182
#define SYS_GETPRIORITY     183
#define SYS_SETPRIORITY     184
#define SYS_CLOCK_NANOSLEEP 185
#define SYS_SYSINFO         186
#define SYS_RT_TGSIGQUEUEINFO 187
/* Linux 6-register mmap used by the glibc port (native mmap is 54). */
#define SYS_LINUX_MMAP      202

#define ARCH_SET_FS 0x1002

static u64 g_tcb_phys;
static u64 g_tcb_va;
#define ARCH_GET_FS 0x1003

#define BLK_SECTOR_BYTES 512u
#define BLK_MAX_SECTORS  8u

#define FB_USER_BASE    0x0000010040000000ULL
#define FB_MAX_PAGES    8192

struct user_fb_info {
    u64 address;
    u64 width;
    u64 height;
    u64 stride;
    u64 format;
};

int user_range_ok(struct process *process, u64 pointer, u64 length)
{
    if (length == 0)
        return 1;
    if (!process || pointer == 0 || pointer >= USER_ADDRESS_LIMIT)
        return 0;
    u64 last = pointer + length - 1;
    if (last < pointer || last >= USER_ADDRESS_LIMIT)
        return 0;

    u64 page = pointer & ~0xFFFULL;
    u64 last_page = last & ~0xFFFULL;
    for (; page <= last_page; page += PAGE_SIZE) {
        if (!vmm_space_page_is_user(process->space, page))
            return 0;
    }
    return 1;
}

static long syscall_write(struct process *process, u64 descriptor, u64 buffer,
                          u64 length)
{
    if (descriptor >= ZFD_BASE)
        return sys_ipc_write(process, descriptor, buffer, length);
    /* dup2 onto 0/1/2 redirects stdio to the descriptor installed there. */
    if (descriptor < 3 && process->stdio[descriptor] >= 0)
        return sys_ipc_write(process, (u64)process->stdio[descriptor], buffer,
                             length);
    /* A VFS descriptor opened for writing goes through vfs_write(). */
    if (descriptor >= VFS_FD_BASE) {
        if (length > VFS_WRITE_MAX ||
            user_range_ok(process, buffer, length) != 1)
            return -1;
        return vfs_write(process, (int)descriptor,
                         (const void *)(uintptr_t)buffer, length);
    }
    if (descriptor != 1 && descriptor != 2)
        return -1;
    if (length > 65536)
        length = 65536;
    if (user_range_ok(process, buffer, length) != 1)
        return -1;
    console_write_n((const char *)(uintptr_t)buffer, length);
    return (long)length;
}

static long syscall_open(struct process *process, u64 path_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    if (path[0] == '/')
        return vfs_open(process, path);
    /* Relative opens follow the process working directory like openat(). */
    char resolved[VFS_PATH_MAX];
    if (sys_resolve_user_path(process, -100, path_pointer, resolved,
                              sizeof(resolved)) != 0)
        return -1;
    return vfs_open(process, resolved);
}

static long syscall_read(struct process *process, u64 descriptor, u64 buffer,
                         u64 length)
{
    if (descriptor >= ZFD_BASE)
        return sys_ipc_read(process, descriptor, buffer, length);
    if (descriptor < 3 && process->stdio[descriptor] >= 0)
        return sys_ipc_read(process, (u64)process->stdio[descriptor], buffer,
                            length);
    if (length > 0x100000)
        length = 0x100000;
    if (user_range_ok(process, buffer, length) != 1)
        return -1;
    if (descriptor == 0)
        return tty_read(process, (void *)(uintptr_t)buffer, length, 0);
    return vfs_read(process, (int)descriptor, (void *)(uintptr_t)buffer,
                    length);
}

/* POSIX close: fd 0..2 release a dup2 redirect and fall back to the console;
 * zfd numbers close their object; the rest still use the VFS table. */
static long syscall_close(struct process *process, u64 descriptor)
{
    if (descriptor < 3) {
        if (process->stdio[descriptor] >= 0) {
            zfd_close(process, process->stdio[descriptor]);
            process->stdio[descriptor] = -1;
        }
        return 0;
    }
    if (descriptor >= ZFD_BASE)
        return sys_ipc_close(process, descriptor);
    return vfs_close(process, (int)descriptor);
}

/* dup2 onto 0/1/2 duplicates the source into a private zfd number so both
 * numbers stay independently closable, exactly like POSIX. */
static long syscall_dup2(struct process *process, int oldfd, int newfd)
{
    if (newfd < 3) {
        int source = oldfd;
        if (source < 3) {
            source = process->stdio[source];
            if (source < 0)
                return -1;
        } else if (source < ZFD_BASE) {
            return -1;
        }
        int duplicate = zfd_dup(process, source, ZFD_BASE);
        if (duplicate < 0)
            return -1;
        if (process->stdio[newfd] >= 0)
            zfd_close(process, process->stdio[newfd]);
        process->stdio[newfd] = duplicate;
        return newfd;
    }
    if (oldfd < 3) {
        oldfd = process->stdio[oldfd];
        if (oldfd < 0)
            return -1;
    }
    return zfd_dup2(process, oldfd, newfd);
}

/* stat(path, &is_dir, &size): newlib needs to tell a directory from a file
 * before it searches the terminfo tree. */
static long syscall_stat(struct process *process, u64 path_pointer,
                         u64 is_dir_pointer, u64 size_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;

    int is_dir = 0;
    u64 size = 0;
    if (vfs_stat(path, &is_dir, &size) != 0)
        return -1;
    if (is_dir_pointer) {
        if (user_range_ok(process, is_dir_pointer, sizeof(int)) != 1)
            return -1;
        if (process_user_write(process, is_dir_pointer, &is_dir,
                               sizeof(int)) != 0)
            return -1;
    }
    if (size_pointer) {
        if (user_range_ok(process, size_pointer, sizeof(u64)) != 1)
            return -1;
        if (process_user_write(process, size_pointer, &size,
                               sizeof(u64)) != 0)
            return -1;
    }
    return 0;
}

static long syscall_ioctl(struct process *process, u64 descriptor, u64 request,
                          u64 argument)
{
    int fd = (int)descriptor;
    if (fd < 0)
        return -1;
    if (fd < 3) {
        /* A redirected stdio number is a pipe/socket; only a pty end still
         * answers terminal ioctls, so bash can run interactively. */
        if (process->stdio[fd] >= 0) {
            struct zfd_entry *entry = zfd_get(process, process->stdio[fd]);
            if (!entry || entry->type != ZFD_TYPE_PIPE)
                return -1;
            struct tty_termios *termios =
                pty_termios_of((struct pipe *)entry->object);
            struct tty_winsize *win = pty_winsize_of((struct pipe *)entry->object);
            if (!termios)
                return -1;
            if (request == TTY_TCGETS) {
                if (user_range_ok(process, argument, sizeof(*termios)) != 1)
                    return -1;
                return process_user_write(process, argument, termios,
                                          sizeof(*termios)) == 0 ? 0 : -1;
            }
            if (request == TTY_TCSETS) {
                if (user_range_ok(process, argument, sizeof(*termios)) != 1)
                    return -1;
                memcpy(termios, (const void *)(uintptr_t)argument,
                       sizeof(*termios));
                return 0;
            }
            if (request == TTY_TIOCGWINSZ && win) {
                if (user_range_ok(process, argument, sizeof(*win)) != 1)
                    return -1;
                return process_user_write(process, argument, win,
                                          sizeof(*win)) == 0 ? 0 : -1;
            }
            return -1;
        }
        return yuanshuo_tty_ioctl(process, fd, request, argument);
    }
    return -1;
}

static long syscall_spawn(struct process *process, u64 path_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    return (long)process_spawn(path, 0, NULL);
}

static long syscall_spawn_arg(struct process *process, u64 path_pointer,
                              u64 arg_pointer)
{
    char path[256];
    char argument[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    if (copy_path_from_user(process, argument, sizeof(argument), arg_pointer) != 0)
        return -1;
    char *argv[1] = {argument};
    return (long)process_spawn(path, 1, argv);
}

/* exec(path, NULL-terminated argv, argc).  Strings are copied into kernel
 * memory first: process_exec() releases the old address space, so user
 * pointers must not be read after the new image starts loading. */
static long syscall_exec(struct process *process, struct interrupt_frame *frame,
                         u64 path_pointer, u64 argv_pointer, u64 argc)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;

    int count = (int)argc;
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;

    char arguments[16][128];
    char *argv[16];
    for (int i = 0; i < count; i++) {
        u64 string_pointer = 0;
        if (!argv_pointer)
            return -1;
        if (user_range_ok(process, argv_pointer + (u64)i * 8,
                          sizeof(u64)) != 1)
            return -1;
        memcpy(&string_pointer,
               (const void *)(uintptr_t)(argv_pointer + (u64)i * 8),
               sizeof(u64));
        if (!string_pointer ||
            copy_path_from_user(process, arguments[i], sizeof(arguments[i]),
                             string_pointer) != 0)
            return -1;
        argv[i] = arguments[i];
    }
    return process_exec(frame, path, count, argv);
}

/* pipe(): one ring object shared by a read end and a write end.  Both
 * descriptors live in the zfd table, so read/write/poll/close reuse the
 * existing descriptor paths. */
static long syscall_pipe(struct process *process, u64 fds_pointer,
                         u32 flags)
{
    if (user_range_ok(process, fds_pointer, 2 * sizeof(int)) != 1)
        return -1;

    struct pipe *pipe = pipe_create();
    if (!pipe)
        return -1;

    u32 zfd_flags = (flags & 0x800u) ? ZFD_O_NONBLOCK : 0; /* O_NONBLOCK */
    int read_fd = zfd_alloc_end(process, ZFD_TYPE_PIPE, pipe, zfd_flags,
                                PIPE_READ_END);
    if (read_fd < 0) {
        pipe_release(pipe);
        return -1;
    }

    pipe_ref(pipe);
    int write_fd = zfd_alloc_end(process, ZFD_TYPE_PIPE, pipe, zfd_flags,
                                 PIPE_WRITE_END);
    if (write_fd < 0) {
        pipe_release(pipe);
        zfd_close(process, read_fd);
        return -1;
    }

    int fds[2] = {read_fd, write_fd};
    if (process_user_write(process, fds_pointer, fds, sizeof(fds)) != 0) {
        zfd_close(process, read_fd);
        zfd_close(process, write_fd);
        return -1;
    }
    return 0;
}

/* File-descriptor primitives shared with linux_abi.c so readv/writev/pipe2/
 * dup3 reuse the exact same paths as read/write/pipe/dup2. */
long sys_fd_read(struct process *process, u64 descriptor, u64 buffer,
                 u64 length)
{
    return syscall_read(process, descriptor, buffer, length);
}

long sys_fd_write(struct process *process, u64 descriptor, u64 buffer,
                  u64 length)
{
    return syscall_write(process, descriptor, buffer, length);
}

long sys_fd_pipe(struct process *process, u64 fds_pointer, u32 flags)
{
    return syscall_pipe(process, fds_pointer, flags);
}

long sys_fd_dup2(struct process *process, int oldfd, int newfd)
{
    return syscall_dup2(process, oldfd, newfd);
}

static long syscall_wait(struct process *process, u64 pid, u64 status_pointer)
{
    int status = 0;
    if (process_wait(pid, &status) != 0)
        return -1;
    if (status_pointer) {
        if (user_range_ok(process, status_pointer, sizeof(int)) != 1)
            return -1;
        if (process_user_write(process, status_pointer, &status, sizeof(int)) != 0)
            return -1;
    }
    return status;
}

static long syscall_port_try_accept(struct process *process, u64 port,
                                    u64 channel_pointer)
{
    if (user_range_ok(process, channel_pointer, sizeof(u64)) != 1)
        return -1;
    u64 channel = 0;
    int status = ipc_try_accept(port, &channel);
    if (status > 0 && process_user_write(process, channel_pointer, &channel,
                                 sizeof(channel)) != 0)
        return -1;
    return status;
}

static long syscall_port_try_recv(struct process *process, u64 channel,
                                  u64 type_pointer, u64 data_pointer,
                                  u64 capacity)
{
    if (capacity > IPC_MSG_MAX)
        capacity = IPC_MSG_MAX;
    if (capacity && user_range_ok(process, data_pointer, capacity) != 1)
        return -1;

    u64 type = 0;
    u8 data[IPC_MSG_MAX];
    int length = ipc_try_recv(channel, &type, data, (u32)capacity);
    if (length <= 0)
        return length;

    if (type_pointer) {
        if (user_range_ok(process, type_pointer, sizeof(u64)) != 1)
            return -1;
        if (process_user_write(process, type_pointer, &type, sizeof(u64)) != 0)
            return -1;
    }
    if (length && process_user_write(process, data_pointer, data, (u64)length) != 0)
        return -1;
    return length;
}

static long syscall_fb_map(struct process *process, u64 info_pointer)
{
    const struct boot_info *boot = boot_get_info();
    if (!boot || !boot->framebuffer_base || !process->space)
        return -1;
    if (user_range_ok(process, info_pointer,
                      sizeof(struct user_fb_info)) != 1)
        return -1;

    u64 bytes = (u64)boot->pitch * boot->height;
    u64 pages = (bytes + PAGE_SIZE - 1) / PAGE_SIZE;
    if (pages == 0 || pages > FB_MAX_PAGES)
        return -1;

    for (u64 i = 0; i < pages; i++) {
        if (vmm_space_map_page(process->space,
                               FB_USER_BASE + i * PAGE_SIZE,
                               boot->framebuffer_base + i * PAGE_SIZE,
                               VMM_PRESENT | VMM_WRITABLE | VMM_USER) != 0) {
            for (u64 undo = 0; undo < i; undo++)
                vmm_space_unmap_page(process->space,
                                     FB_USER_BASE + undo * PAGE_SIZE);
            return -1;
        }
    }

    struct user_fb_info info;
    info.address = FB_USER_BASE;
    info.width = boot->width;
    info.height = boot->height;
    info.stride = boot->pitch / 4;
    info.format = boot->pixel_format;
    if (process_user_write(process, info_pointer, &info, sizeof(info)) != 0)
        return -1;
    return (long)FB_USER_BASE;
}

static long syscall_mouse(struct process *process, u64 state_pointer)
{
    if (user_range_ok(process, state_pointer, 3 * sizeof(u64)) != 1)
        return -1;
    u64 state[3];
    int ready = 0;
    dev_mouse_state(state, &ready);
    if (process_user_write(process, state_pointer, state, sizeof(state)) != 0)
        return -1;
    return ready;
}

static long syscall_serial_write(struct process *process, u64 buffer,
                                 u64 length)
{
    if (length > 65536)
        length = 65536;
    if (user_range_ok(process, buffer, length) != 1)
        return -1;

    console_write_n((const char *)(uintptr_t)buffer, (usize)length);
    return (long)length;
}

static long syscall_read_path(struct process *process, u64 path_pointer,
                              u64 buffer_pointer, u64 capacity)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    if (capacity > 16u * 1024 * 1024)
        capacity = 16u * 1024 * 1024;
    if (capacity && user_range_ok(process, buffer_pointer, capacity) != 1)
        return -1;

    u64 read = 0;
    if (vfs_read_into(path, (u8 *)(uintptr_t)buffer_pointer, capacity,
                      &read) != 0)
        return -1;
    return (long)read;
}

struct readdir_state {
    char *dst;
    u64 capacity;
    u64 used;
};

static void readdir_emit(const char *name, u64 size, int is_dir, void *context)
{
    struct readdir_state *state = context;
    char line[160];
    int written = is_dir
                      ? ksnprintf(line, sizeof(line), "d %s\n", name)
                      : ksnprintf(line, sizeof(line), "f %s %llu\n", name,
                                  size);
    if (written <= 0)
        return;

    u64 length = (u64)written < sizeof(line) ? (u64)written
                                             : sizeof(line) - 1;
    if (state->used + length > state->capacity)
        return;
    memcpy(state->dst + state->used, line, (usize)length);
    state->used += length;
}

static long syscall_readdir(struct process *process, u64 path_pointer,
                            u64 buffer_pointer, u64 capacity)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    if (capacity == 0 || capacity > 65536)
        return -1;
    if (user_range_ok(process, buffer_pointer, capacity) != 1)
        return -1;

    struct readdir_state state = {(char *)(uintptr_t)buffer_pointer, capacity,
                                  0};
    if (vfs_list(path, readdir_emit, &state) != 0)
        return -1;
    return (long)state.used;
}

static long syscall_disks(struct process *process, u64 buffer_pointer,
                          u64 capacity)
{
    if (capacity == 0 || capacity > 65536)
        return -1;
    if (user_range_ok(process, buffer_pointer, capacity) != 1)
        return -1;

    struct install_disk_info disks[8];
    int count = install_scan(disks, 8);
    char text[1024];
    int used = ksnprintf(text, sizeof(text), "Idx Port Size Label Role Model\n");

    for (int i = 0; i < count && used > 0 && (u64)used < sizeof(text); i++) {
        const char *role = (disks[i].is_esp || disks[i].is_media)
                               ? "media"
                           : disks[i].is_data   ? "data"
                           : disks[i].is_target && disks[i].has_partitions
                                                ? "foreign"
                           : disks[i].is_target ? "target"
                                                : "other";
        usize remaining = sizeof(text) - (usize)used;
        int written = ksnprintf(text + used, remaining,
                                " %d %d %llu MiB %s %s %s\n", disks[i].disk,
                                disks[i].port,
                                (disks[i].sectors * 512) >> 20,
                                disks[i].label[0] ? disks[i].label : "-",
                                role, disks[i].model);
        if (written <= 0)
            break;
        used += (usize)written < remaining ? written : (int)remaining - 1;
    }

    if ((usize)used >= sizeof(text))
        used = (int)sizeof(text) - 1;
    if ((u64)used > capacity)
        used = (int)capacity;
    if (process_user_write(process, buffer_pointer, text, (usize)used) != 0)
        return -1;
    return used;
}

static long syscall_install(u64 target, u64 gpt)
{
    int destination = (int)target;
    if (destination < 0)
        destination = install_pick_target();
    if (destination < 0)
        return -3;
    if (install_run(destination, gpt != 0, NULL, NULL, NULL) != 0) {
        kprintf("[install] %s\n", install_last_error());
        return -4;
    }
    return 0;
}

/* One progress page shared between the UI process and its worker child. */
struct install_progress {
    u32 done;
    u32 total;
};

struct install_progress_context {
    struct process *process;
    u64 pointer;
};

/* Publish one install stage into the worker's shared progress page. */
static void install_progress_report(void *context, u32 done, u32 total)
{
    struct install_progress_context *state = context;
    struct install_progress progress;
    progress.done = done;
    progress.total = total;
    if (state && state->pointer)
        process_user_write(state->process, state->pointer, &progress,
                           sizeof(progress));
}

/* SYS_INSTALL_PROGRESS: install while reporting done/total to a user page. */
static long syscall_install_progress(struct process *process, u64 target,
                                     u64 gpt, u64 progress_pointer,
                                     u64 capacity)
{
    if (!process || capacity < sizeof(struct install_progress) ||
        user_range_ok(process, progress_pointer,
                      sizeof(struct install_progress)) != 1)
        return -1;
    int destination = (int)target;
    if (destination < 0)
        destination = install_pick_target();
    if (destination < 0)
        return -3;

    struct install_progress_context context;
    context.process = process;
    context.pointer = progress_pointer;
    int status = install_run(destination, gpt != 0, NULL,
                             install_progress_report, &context);
    if (status != 0) {
        kprintf("[install] %s\n", install_last_error());
        return -4;
    }
    return 0;
}

/* One user request carrying the custom partition sizes and progress page. */
struct install_config_request {
    u64 target;
    u64 gpt;
    u64 progress;
    u64 progress_capacity;
    u64 esp_mib;
    u64 data_mib;
};

/* SYS_INSTALL_CONFIG: install with user-selected ESP/data partition sizes. */
static long syscall_install_config(struct process *process, u64 config_pointer)
{
    if (!process ||
        user_range_ok(process, config_pointer,
                      sizeof(struct install_config_request)) != 1)
        return -1;
    struct install_config_request request;
    memcpy(&request, (const void *)(uintptr_t)config_pointer,
           sizeof(request));

    if (request.esp_mib < 34 || request.esp_mib > 256)
        return -2;
    if (request.data_mib > 1048576)
        return -2;
    if (request.progress &&
        (request.progress_capacity < sizeof(struct install_progress) ||
         user_range_ok(process, request.progress,
                       sizeof(struct install_progress)) != 1))
        return -1;

    int destination = (int)request.target;
    if (destination < 0)
        destination = install_pick_target();
    if (destination < 0)
        return -3;

    struct install_layout layout;
    layout.esp_sectors = (u32)(request.esp_mib * 2048u);
    layout.data_sectors = request.data_mib * 2048u;

    struct install_progress_context context;
    context.process = process;
    context.pointer = request.progress;
    int status = install_run(destination, request.gpt != 0, &layout,
                             request.progress ? install_progress_report : NULL,
                             &context);
    if (status != 0) {
        kprintf("[install] %s\n", install_last_error());
        return -4;
    }
    return 0;
}

/* SYS_REBOOT: pulse the keyboard controller reset line, then triple fault. */
static void syscall_reboot(void)
{
    cli();
    for (int i = 0; i < 100000; i++) {
        if ((inb(0x64) & 0x02) == 0)
            break;
    }
    outb(0x64, 0xFE);
    for (volatile int i = 0; i < 1000000; i++)
        pause();

    struct {
        u16 limit;
        u64 base;
    } __attribute__((packed)) null_idt = {0, 0};
    __asm__ volatile("lidt %0\n\tint3" :: "m"(null_idt));
    for (;;)
        hlt();
}

/* Copy the installer's last diagnostic to user memory, including its NUL. */
static long syscall_install_error(struct process *process, u64 buffer,
                                  u64 capacity)
{
    if (!process || capacity == 0 || capacity > 256)
        return -1;
    const char *error = install_last_error();
    usize length = strlen(error);
    if (length + 1 > capacity)
        length = (usize)capacity - 1;
    if (user_range_ok(process, buffer, length + 1) != 1)
        return -1;
    if (length && process_user_write(process, buffer, error, length) != 0)
        return -1;
    char terminator = 0;
    if (process_user_write(process, buffer + length, &terminator, 1) != 0)
        return -1;
    return (long)length;
}

static long syscall_write_file(struct process *process, u64 path_pointer,
                               u64 data_pointer, u64 size)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    /* /mnt, /tmp and /run are writable; no backend takes a file above
     * VFS_WRITE_MAX (the ext4 service buffer is exactly that big), so
     * reject before copying the payload into the kernel. */
    if (size > VFS_WRITE_MAX)
        return -1;
    if (size && user_range_ok(process, data_pointer, size) != 1)
        return -1;

    u8 *buffer = size ? kmalloc(size) : NULL;
    if (size && !buffer)
        return -1;
    if (size)
        memcpy(buffer, (const void *)(uintptr_t)data_pointer, (usize)size);

    int result = vfs_write_file(path, buffer, size);
    kfree(buffer);
    return result == 0 ? (long)size : -1;
}

static long syscall_unlink(struct process *process, u64 path_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    return vfs_unlink(path) == 0 ? 0 : -1;
}

static long syscall_mkdir(struct process *process, u64 path_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    return vfs_mkdir(path) == 0 ? 0 : -1;
}

static long syscall_rmdir(struct process *process, u64 path_pointer)
{
    char path[256];
    if (copy_path_from_user(process, path, sizeof(path), path_pointer) != 0)
        return -1;
    return vfs_rmdir(path) == 0 ? 0 : -1;
}

/* brk: grow or shrink the heap pages recorded by the ZXE loader. */
static long syscall_brk(struct process *process, u64 requested)
{
    return (long)process_brk(process, requested);
}

/* Anonymous mappings are tried first; anything else is a memfd mapping. */
static long syscall_munmap(struct process *process, u64 address, u64 length)
{
    if (process_anon_munmap(process, address, length) == 0)
        return 0;
    return sys_ipc_munmap(process, address, length);
}

static long syscall_mprotect(struct process *process, u64 address, u64 length,
                             u64 prot)
{
    return process_anon_mprotect(process, address, length, (u32)prot);
}

static long syscall_madvise(struct process *process, u64 address, u64 length,
                            u64 advice)
{
    return process_anon_madvise(process, address, length, (int)advice);
}

/* arch_prctl: FS base only.  GS is not modelled and returns -ENOSYS so a
 * caller can fall back instead of silently running with a wrong base. */
static long syscall_arch_prctl(struct process *process, u64 code, u64 address)
{
    struct thread *thread = sched_current();
    if (!thread)
        return -1;
    if (code == ARCH_SET_FS) {
        u64 early = 0;
        u64 phys = process ? vmm_space_get_physical(process->space, address) : 0;
        if (phys)
            early = *(const u64 *)(uintptr_t)phys;
        kprintf("[prctl] ARCH_SET_FS 0x%llx phys 0x%llx [0]=0x%llx\n",
                address, phys, early);
        g_tcb_phys = phys;
        g_tcb_va = address;
        if (!address || address >= USER_ADDRESS_LIMIT)
            return -22;
        thread_set_fs_base(thread, address);
        if (process) {
            process->fs_base = address;
            process_watch_page(process, address);
        }
        return 0;
    }
    if (code == ARCH_GET_FS) {
        u64 base = thread_get_fs_base(thread);
        if (user_range_ok(process, address, sizeof(base)) != 1)
            return -14;
        return process_user_write(process, address, &base, sizeof(base)) == 0
                   ? 0
                   : -14;
    }
    return -38;
}

static long syscall_rename(struct process *process, u64 from_pointer,
                           u64 to_pointer)
{
    char from[256];
    char to[256];
    if (copy_path_from_user(process, from, sizeof(from), from_pointer) != 0 ||
        copy_path_from_user(process, to, sizeof(to), to_pointer) != 0)
        return -1;
    return vfs_rename(from, to) == 0 ? 0 : -1;
}

/* 1 when a data/root volume is mounted at /mnt (ext4 or the FAT32
 * compatibility volume), 0 when /mnt falls back to the embedded mirror. */
static long syscall_data_volume(void)
{
    const char *label = vfs_data_label();
    return label && label[0] ? 1 : 0;
}

static long syscall_boot_font(struct process *process, u64 buffer_pointer,
                              u64 capacity)
{
    const struct boot_info *boot = boot_get_info();
    if (!boot->font_phys || !boot->font_size)
        return -1;
    if (boot->font_size > capacity)
        return -1;
    if (user_range_ok(process, buffer_pointer, boot->font_size) != 1)
        return -1;
    memcpy((void *)(uintptr_t)buffer_pointer,
           (const void *)(uintptr_t)boot->font_phys, (usize)boot->font_size);
    return (long)boot->font_size;
}

static long syscall_boot_wallpaper(struct process *process, u64 buffer_pointer,
                                   u64 capacity)
{
    const struct boot_info *boot = boot_get_info();
    if (!boot->wallpaper_phys || !boot->wallpaper_size)
        return -1;
    if (boot->wallpaper_size > capacity)
        return -1;
    if (user_range_ok(process, buffer_pointer, boot->wallpaper_size) != 1)
        return -1;
    memcpy((void *)(uintptr_t)buffer_pointer,
           (const void *)(uintptr_t)boot->wallpaper_phys,
           (usize)boot->wallpaper_size);
    return (long)boot->wallpaper_size;
}

/* Only the kernel-spawned display service may turn scanout memfd pages into
 * virtio-gpu backing addresses. */
static long syscall_memfd_phys(struct process *process, u64 fd, u64 index)
{
    if (!process || !process->display_cap)
        return -1;
    struct zfd_entry *entry = zfd_get(process, (int)fd);
    if (!entry || entry->type != ZFD_TYPE_MEMFD)
        return -1;
    u64 physical = memfd_physical((struct memfd *)entry->object, (u32)index);
    return physical ? (long)physical : -1;
}

static u64 g_display_map_va = 0x0000010200000000ULL; /* 1 TiB + 8 GiB */

/* Map a device MMIO BAR (possibly above 4 GiB) into a trusted service.
 * The display service and the driver service both need this: a VMware or
 * QEMU guest with several GiB of RAM places NVMe and virtio BARs above the
 * 0..4 GiB identity window. */
static long syscall_map_phys(struct process *process, u64 physical, u64 size)
{
    if (!process || !process->space ||
        (!process->display_cap && !process->mmio_cap))
        return -1;
    if (!size || (physical & 0xFFF) || (size & 0xFFF))
        return -1;
    u64 pages = size / PAGE_SIZE;
    if (pages > 4096)
        return -1;
    u64 address = g_display_map_va;
    if (address + size > 0x0000018000000000ULL)
        return -1;
    g_display_map_va += size;

    for (u64 i = 0; i < pages; i++) {
        if (vmm_space_map_page(process->space, address + i * PAGE_SIZE,
                               physical + i * PAGE_SIZE,
                               VMM_PRESENT | VMM_WRITABLE | VMM_USER |
                                   VMM_PWT | VMM_PCD |
                                   VMM_EXECUTE_DISABLE) != 0) {
            for (u64 undo = 0; undo < i; undo++)
                vmm_space_unmap_page(process->space,
                                     address + undo * PAGE_SIZE);
            return -1;
        }
    }
    return (long)address;
}

/* ZXE v1.1 lazy-stub window.  The userland linker asks for writable pages,
 * writes one push/jmp stub per function import, then seals them RX. */
#define ZXE_STUB_BASE  0x0000010040000000ULL
#define ZXE_STUB_LIMIT 0x0000010080000000ULL

static long syscall_zxe_stub_alloc(struct process *process, u64 pages)
{
    if (!process || !process->space || !pages || pages > 256)
        return -1;
    if (!process->stub_cursor)
        process->stub_cursor = ZXE_STUB_BASE;
    u64 va = process->stub_cursor;
    u64 size = pages * PAGE_SIZE;
    if (va < ZXE_STUB_BASE || va + size > ZXE_STUB_LIMIT ||
        (va & (PAGE_SIZE - 1)))
        return -1;
    for (u64 i = 0; i < pages; i++)
        if (!process_map_page(process, va + i * PAGE_SIZE, VMM_WRITABLE))
            return -1;
    process->stub_cursor = va + size;
    return (long)va;
}

/* Copy a bounded NUL-terminated user path into kernel memory. */
static long copy_user_path(char *path, u64 capacity, u64 user_address)
{
    if (!path || !capacity || !user_address)
        return -1;
    const char *source = (const char *)(uintptr_t)user_address;
    for (u64 i = 0; i < capacity; i++) {
        path[i] = source[i];
        if (!path[i])
            return 0;
    }
    path[capacity - 1] = 0;
    return -1;
}

static long syscall_zxe_dlopen(struct process *process, u64 path_address,
                               u64 descriptor_address)
{
    char path[ZXE_MAX_PATH];
    if (copy_user_path(path, sizeof(path), path_address) != 0)
        return -ZXE_ERR_EXEC;
    struct zxe_ld_module descriptor;
    int handle = zxe_dlopen(process, path, &descriptor);
    if (handle < 0)
        return handle;
    if (process_user_write(process, descriptor_address, &descriptor,
                           sizeof(descriptor)) != 0)
        return -ZXE_ERR_EXEC;
    return handle;
}

static long syscall_zxe_dlclose(struct process *process, u64 handle)
{
    return zxe_dlclose(process, (u32)handle);
}

static long syscall_zxe_stub_seal(struct process *process, u64 va, u64 pages)
{
    if (!process || !process->space || !pages || pages > 256 ||
        va < ZXE_STUB_BASE || (va & (PAGE_SIZE - 1)) ||
        va + pages * PAGE_SIZE > ZXE_STUB_LIMIT)
        return -1;
    for (u64 i = 0; i < pages; i++)
        if (vmm_space_protect_page(process->space, va + i * PAGE_SIZE, 0) !=
            0)
            return -1;
    return 0;
}

/* klogctl: copy the kernel log ring out (types follow the Linux ABI). */
static long syscall_klog(struct process *process, u64 type, u64 buffer,
                         u64 length)
{
    switch (type) {
    case 0:                            /* CLOSE */
    case 1:                            /* OPEN */
        return 0;
    case 5:                            /* CLEAR */
        klog_clear();
        return 0;
    case 9:                            /* SIZE_UNREAD */
        return (long)klog_size();
    case 10:                           /* SIZE_BUFFER */
        return (long)KLOG_BYTES;
    case 2:                            /* READ */
    case 3:                            /* READ_ALL */
    case 4: {                          /* READ_CLEAR */
        if (!buffer)
            return -1;
        u32 wanted = length > (1u << 20) ? (1u << 20) : (u32)length;
        if (wanted == 0)
            return 0;
        if (user_range_ok(process, buffer, wanted) != 1)
            return -1;
        char *scratch = kmalloc(wanted);
        if (!scratch)
            return -1;
        u32 copied = klog_read(scratch, wanted, type == 4);
        long result = copied;
        if (copied > 0 &&
            process_user_write(process, buffer, scratch, copied) != 0)
            result = -1;
        kfree(scratch);
        return result;
    }
    default:
        return -1;
    }
}

static long syscall_rtc(struct process *process, u64 time_pointer)
{
    struct rtc_time now;
    if (user_range_ok(process, time_pointer, sizeof(now)) != 1)
        return -1;
    if (dev_rtc_read(&now) != 0)
        return -1;
    if (process_user_write(process, time_pointer, &now, sizeof(now)) != 0)
        return -1;
    return 0;
}

/* ---- trusted block I/O (only the ext4 service holds the capability) ----
 *
 * The payload always goes through a kernel scratch buffer: the driver RPC
 * can sleep while waiting for the busy lock, and a sleeping kernel thread may
 * be rescheduled onto another process's CR3, where a user pointer is no
 * longer valid. */
static long syscall_blk_count(struct process *process)
{
    return process->block_cap ? dev_disk_count() : -1;
}

static long syscall_blk_info(struct process *process, u64 disk,
                             u64 sectors_pointer, u64 port_pointer)
{
    if (!process->block_cap ||
        user_range_ok(process, sectors_pointer, sizeof(u64)) != 1 ||
        user_range_ok(process, port_pointer, sizeof(u64)) != 1)
        return -1;
    u64 sectors = dev_disk_sectors((int)disk);
    u64 port = (u64)(i64)dev_disk_port((int)disk);
    if (process_user_write(process, sectors_pointer, &sectors,
                           sizeof(u64)) != 0 ||
        process_user_write(process, port_pointer, &port, sizeof(u64)) != 0)
        return -1;
    return 0;
}

static int blk_user_bytes(struct process *process, u64 buffer, u64 count,
                          u8 **scratch)
{
    u64 bytes = 0;
    *scratch = NULL;
    if (count == 0 || count > BLK_MAX_SECTORS)
        return -1;
    bytes = count * BLK_SECTOR_BYTES;
    if (user_range_ok(process, buffer, bytes) != 1)
        return -1;
    *scratch = kmalloc(bytes);
    return *scratch ? 0 : -1;
}

static long syscall_blk_read(struct process *process, u64 disk, u64 lba,
                             u64 count, u64 buffer)
{
    if (!process->block_cap)
        return -1;
    u8 *scratch = NULL;
    if (blk_user_bytes(process, buffer, count, &scratch) != 0)
        return -1;

    long result = -1;
    if (dev_disk_read((int)disk, lba, (u32)count, scratch) == 0 &&
        process_user_write(process, buffer, scratch,
                           count * BLK_SECTOR_BYTES) == 0)
        result = (long)count;
    kfree(scratch);
    return result;
}

static long syscall_blk_write(struct process *process, u64 disk, u64 lba,
                              u64 count, u64 buffer)
{
    if (!process->block_cap)
        return -1;
    u8 *scratch = NULL;
    if (blk_user_bytes(process, buffer, count, &scratch) != 0)
        return -1;

    memcpy(scratch, (const void *)(uintptr_t)buffer,
           (usize)(count * BLK_SECTOR_BYTES));
    long result = dev_disk_write((int)disk, lba, (u32)count, scratch) == 0
                      ? (long)count
                      : -1;
    kfree(scratch);
    return result;
}

static long syscall_blk_flush(struct process *process, u64 disk)
{
    if (!process->block_cap)
        return -1;
    return dev_disk_flush((int)disk) == 0 ? 0 : -1;
}

static long syscall_port_listen(struct process *process, u64 name_pointer)
{
    char name[IPC_NAME_MAX];
    if (copy_path_from_user(process, name, sizeof(name), name_pointer) != 0)
        return -1;
    return (long)ipc_listen(name);
}

static long syscall_port_connect(struct process *process, u64 name_pointer)
{
    char name[IPC_NAME_MAX];
    if (copy_path_from_user(process, name, sizeof(name), name_pointer) != 0)
        return -1;
    return (long)ipc_connect(name);
}

static long syscall_port_send(struct process *process, u64 channel, u64 type,
                              u64 data_pointer, u64 length)
{
    if (length > IPC_MSG_MAX)
        return -1;
    if (length && user_range_ok(process, data_pointer, length) != 1)
        return -1;

    u8 data[IPC_MSG_MAX];
    if (length)
        memcpy(data, (const void *)(uintptr_t)data_pointer, length);
    return ipc_send(channel, type, data, (u32)length);
}

static long syscall_port_recv(struct process *process, u64 channel,
                              u64 type_pointer, u64 data_pointer, u64 capacity)
{
    if (capacity > IPC_MSG_MAX)
        capacity = IPC_MSG_MAX;
    if (capacity && user_range_ok(process, data_pointer, capacity) != 1)
        return -1;

    u64 type = 0;
    u8 data[IPC_MSG_MAX];
    int length = ipc_recv(channel, &type, data, (u32)capacity);
    if (length < 0)
        return -1;

    if (type_pointer) {
        if (user_range_ok(process, type_pointer, sizeof(u64)) != 1)
            return -1;
        if (process_user_write(process, type_pointer, &type, sizeof(u64)) != 0)
            return -1;
    }
    if (length) {
        if (process_user_write(process, data_pointer, data, (u64)length) != 0)
            return -1;
    }
    return length;
}

void syscall_dispatch(struct interrupt_frame *frame)
{
    struct process *process = process_current();
    if (!process) {
        frame->rax = (u64)-1;
        return;
    }

    long result = -1;
    u64 number = frame->rax;
    if (g_tcb_phys) {
        u64 now = *(const u64 *)(uintptr_t)g_tcb_phys;
        if (now != g_tcb_va)
            kprintf("[tcb ] changed before syscall %llu: 0x%llx\n", number,
                    now);
        g_tcb_phys = 0;
    }
    switch (number) {
    case SYS_EXIT:
        sys_thread_exit(process, (int)frame->rdi);
        return;
    case SYS_WRITE:
        result = syscall_write(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_GETPID:
        result = (long)process->pid;
        break;
    case SYS_GETPPID:
        result = (long)process->parent_pid;
        break;
    case SYS_OPEN:
        result = syscall_open(process, frame->rdi);
        break;
    case SYS_READ:
        result = syscall_read(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_CLOSE:
        result = syscall_close(process, frame->rdi);
        break;
    case SYS_UPTIME:
        result = (long)(timer_ticks() * 1000 / timer_hz());
        break;
    case SYS_SPAWN:
        result = syscall_spawn(process, frame->rdi);
        break;
    case SYS_WAIT:
        result = syscall_wait(process, frame->rdi, frame->rsi);
        break;
    case SYS_FORK:
        result = process_fork(frame);
        break;
    case SYS_EXEC:
        result = syscall_exec(process, frame, frame->rdi, frame->rsi,
                              frame->rdx);
        break;
    case SYS_PIPE:
        result = syscall_pipe(process, frame->rdi, 0);
        break;
    case SYS_DUP2:
        result = syscall_dup2(process, (int)frame->rdi, (int)frame->rsi);
        break;
    case SYS_IOCTL:
        result = syscall_ioctl(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_STAT:
        result = syscall_stat(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_PORT_LISTEN:
        result = syscall_port_listen(process, frame->rdi);
        break;
    case SYS_PORT_CONNECT:
        result = syscall_port_connect(process, frame->rdi);
        break;
    case SYS_PORT_ACCEPT:
        result = (long)ipc_accept(frame->rdi);
        break;
    case SYS_PORT_SEND:
        result = syscall_port_send(process, frame->rdi, frame->rsi,
                                   frame->rdx, frame->r10);
        break;
    case SYS_PORT_RECV:
        result = syscall_port_recv(process, frame->rdi, frame->rsi,
                                   frame->rdx, frame->r10);
        break;
    case SYS_PORT_CLOSE:
        result = ipc_close(frame->rdi);
        break;
    case SYS_SHM_CREATE:
        result = (long)shm_create(frame->rdi);
        break;
    case SYS_SHM_MAP:
        result = (long)yuanshuo_shm_map(frame->rdi);
        break;
    case SYS_SHM_UNMAP:
        result = yuanshuo_shm_unmap(frame->rdi);
        break;
    case SYS_SHM_CLOSE:
        result = shm_close(frame->rdi);
        break;
    case SYS_FB_MAP:
        result = syscall_fb_map(process, frame->rdi);
        break;
    case SYS_MOUSE:
        result = syscall_mouse(process, frame->rdi);
        break;
    case SYS_KEY:
        result = console_read_char();
        break;
    case SYS_SLEEP:
        thread_sleep_ms((u32)frame->rdi);
        result = 0;
        break;
    case SYS_CPUS:
        result = (long)smp_cpu_count();
        break;
    case SYS_RTC:
        result = syscall_rtc(process, frame->rdi);
        break;
    case SYS_READ_PATH:
        result = syscall_read_path(process, frame->rdi, frame->rsi,
                                   frame->rdx);
        break;
    case SYS_PORT_TRY_ACCEPT:
        result = syscall_port_try_accept(process, frame->rdi, frame->rsi);
        break;
    case SYS_PORT_TRY_RECV:
        result = syscall_port_try_recv(process, frame->rdi, frame->rsi,
                                       frame->rdx, frame->r10);
        break;
    case SYS_SERIAL_WRITE:
        result = syscall_serial_write(process, frame->rdi, frame->rsi);
        break;
    case SYS_READDIR:
        result = syscall_readdir(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_DISKS:
        result = syscall_disks(process, frame->rdi, frame->rsi);
        break;
    case SYS_INSTALL:
        result = syscall_install(frame->rdi, frame->rsi);
        break;
    case SYS_WRITE_FILE:
        result = syscall_write_file(process, frame->rdi, frame->rsi,
                                    frame->rdx);
        break;
    case SYS_UNLINK:
        result = syscall_unlink(process, frame->rdi);
        break;
    case SYS_DATA_VOLUME:
        result = syscall_data_volume();
        break;
    case SYS_DEV_ALLOC:
        result = (long)dev_alloc_page();
        break;
    case SYS_BOOT_FONT:
        result = syscall_boot_font(process, frame->rdi, frame->rsi);
        break;
    case SYS_SPAWN_ARG:
        result = syscall_spawn_arg(process, frame->rdi, frame->rsi);
        break;
    case SYS_BLK_COUNT:
        result = syscall_blk_count(process);
        break;
    case SYS_BLK_INFO:
        result = syscall_blk_info(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_BLK_READ:
        result = syscall_blk_read(process, frame->rdi, frame->rsi, frame->rdx,
                                  frame->r10);
        break;
    case SYS_BLK_WRITE:
        result = syscall_blk_write(process, frame->rdi, frame->rsi,
                                   frame->rdx, frame->r10);
        break;
    case SYS_BLK_FLUSH:
        result = syscall_blk_flush(process, frame->rdi);
        break;
    case SYS_SOCKET:
        result = sys_ipc_socket(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_BIND:
        result = sys_ipc_bind(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_LISTEN:
        result = sys_ipc_listen(process, frame->rdi, frame->rsi);
        break;
    case SYS_ACCEPT:
        result = sys_ipc_accept(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_CONNECT:
        result = sys_ipc_connect(process, frame->rdi, frame->rsi,
                                 frame->rdx);
        break;
    case SYS_SENDMSG:
        result = sys_ipc_sendmsg(process, frame->rdi, frame->rsi,
                                 frame->rdx);
        break;
    case SYS_RECVMSG:
        result = sys_ipc_recvmsg(process, frame->rdi, frame->rsi,
                                 frame->rdx);
        break;
    case SYS_POLL:
        result = sys_ipc_poll(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_MEMFD_CREATE:
        result = sys_ipc_memfd_create(process, frame->rdi, frame->rsi);
        break;
    case SYS_FTRUNCATE:
        result = sys_ipc_ftruncate(process, frame->rdi, frame->rsi);
        break;
    case SYS_LSEEK:
        if (frame->rdi < ZFD_BASE)
            result = vfs_seek(process, (int)frame->rdi, (long)frame->rsi,
                              (int)frame->rdx);
        else
            result = sys_ipc_lseek(process, frame->rdi, frame->rsi,
                                   frame->rdx);
        break;
    case SYS_MMAP:
        result = sys_ipc_mmap(process, frame->rdi);
        break;
    case SYS_MUNMAP:
        result = syscall_munmap(process, frame->rdi, frame->rsi);
        break;
    case SYS_MPROTECT:
        result = syscall_mprotect(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_MADVISE:
        result = syscall_madvise(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_ARCH_PRCTL:
        result = syscall_arch_prctl(process, frame->rdi, frame->rsi);
        break;
    case SYS_FUTEX:
        result = sys_futex(process, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10, frame->r8);
        break;
    case SYS_FCNTL:
        result = sys_ipc_fcntl(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_SOCKETPAIR:
        result = sys_ipc_socketpair(process, frame->rdi, frame->rsi,
                                    frame->rdx, frame->r10);
        break;
    case SYS_BOOT_WALLPAPER:
        result = syscall_boot_wallpaper(process, frame->rdi, frame->rsi);
        break;
    case SYS_MEMFD_PHYS:
        result = syscall_memfd_phys(process, frame->rdi, frame->rsi);
        break;
    case SYS_MAP_PHYS:
        result = syscall_map_phys(process, frame->rdi, frame->rsi);
        break;
    case SYS_EVENTFD:
        result = sys_ipc_eventfd(process, frame->rdi, frame->rsi);
        break;
    case SYS_TIMERFD_CREATE:
        result = sys_ipc_timerfd_create(process, frame->rdi, frame->rsi);
        break;
    case SYS_TIMERFD_SETTIME:
        result = sys_ipc_timerfd_settime(process, frame->rdi, frame->rsi,
                                         frame->rdx, frame->r10);
        break;
    case SYS_TIMERFD_GETTIME:
        result = sys_ipc_timerfd_gettime(process, frame->rdi, frame->rsi);
        break;
    case SYS_EPOLL_CREATE1:
        result = sys_ipc_epoll_create1(process, frame->rdi);
        break;
    case SYS_EPOLL_CTL:
        result = sys_ipc_epoll_ctl(process, frame->rdi, frame->rsi,
                                   frame->rdx, frame->r10);
        break;
    case SYS_EPOLL_WAIT:
        result = sys_ipc_epoll_wait(process, frame->rdi, frame->rsi,
                                    frame->rdx, frame->r10);
        break;
    case SYS_INSTALL_ERROR:
        result = syscall_install_error(process, frame->rdi, frame->rsi);
        break;
    case SYS_REBOOT:
        syscall_reboot();
        result = 0;
        break;
    case SYS_INSTALL_PROGRESS:
        result = syscall_install_progress(process, frame->rdi, frame->rsi,
                                          frame->rdx, frame->r10);
        break;
    case SYS_INSTALL_CONFIG:
        result = syscall_install_config(process, frame->rdi);
        break;
    case SYS_CONSOLE_COLOR:
        /* Setup paints the XP-style blue screen through this. */
        console_set_color((enum console_color)frame->rdi,
                          (enum console_color)frame->rsi);
        result = 0;
        break;
    case SYS_PTY:
        result = pty_create(process, frame->rdi);
        break;
    case SYS_KLOG:
        result = syscall_klog(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_MKDIR:
        result = syscall_mkdir(process, frame->rdi);
        break;
    case SYS_RMDIR:
        result = syscall_rmdir(process, frame->rdi);
        break;
    case SYS_RENAME:
        result = syscall_rename(process, frame->rdi, frame->rsi);
        break;
    case SYS_BRK:
        result = syscall_brk(process, frame->rdi);
        break;
    case SYS_SET_TID_ADDRESS:
        result = sys_set_tid_address(process, frame->rdi);
        break;
    case SYS_GETTID:
        result = sys_gettid();
        break;
    case SYS_EXIT_GROUP:
        sys_exit_group(process, (int)frame->rdi);
        return;
    case SYS_GETRANDOM:
        result = sys_getrandom(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_CLOCK_GETTIME:
        result = sys_clock_gettime(process, frame->rdi, frame->rsi);
        break;
    case SYS_SET_ROBUST_LIST:
        result = sys_set_robust_list(process, frame->rdi, frame->rsi);
        break;
    case SYS_PRLIMIT64:
        result = sys_prlimit64(process, frame->rdi, frame->rsi, frame->rdx,
                               frame->r10);
        break;
    case SYS_GETRLIMIT:
        result = sys_getrlimit(process, frame->rdi, frame->rsi);
        break;
    case SYS_UNAME:
        result = sys_uname(process, frame->rdi);
        break;
    case SYS_ACCESS:
        result = sys_access(process, frame->rdi, frame->rsi);
        break;
    case SYS_READLINK:
        result = sys_readlink(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_LAST_ERROR:
        result = sys_last_error();
        break;
    case SYS_CONSOLE_CLEAR:
        console_clear();
        result = 0;
        break;
    case SYS_ZXE_STUB_ALLOC:
        result = syscall_zxe_stub_alloc(process, frame->rdi);
        break;
    case SYS_ZXE_STUB_SEAL:
        result = syscall_zxe_stub_seal(process, frame->rdi, frame->rsi);
        break;
    case SYS_ZXE_DLOPEN:
        result = syscall_zxe_dlopen(process, frame->rdi, frame->rsi);
        break;
    case SYS_ZXE_DLCLOSE:
        result = syscall_zxe_dlclose(process, frame->rdi);
        break;
    case SYS_OPENAT:
        result = sys_openat(process, frame->rdi, frame->rsi, frame->rdx,
                            frame->r10);
        break;
    case SYS_NEWFSTATAT:
        result = sys_newfstatat(process, frame->rdi, frame->rsi, frame->rdx,
                                frame->r10);
        break;
    case SYS_FSTAT:
        result = sys_fstat(process, frame->rdi, frame->rsi);
        break;
    case SYS_GETDENTS64:
        result = sys_getdents64(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_READV:
        result = sys_readv(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_WRITEV:
        result = sys_writev(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_PPOLL:
        result = sys_ppoll(process, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10, frame->r8);
        break;
    case SYS_SCHED_YIELD:
        thread_yield();
        result = 0;
        break;
    case SYS_GETCWD:
        result = sys_getcwd(process, frame->rdi, frame->rsi);
        break;
    case SYS_CHDIR:
        result = sys_chdir(process, frame->rdi);
        break;
    case SYS_GETUID:
    case SYS_GETEUID:
    case SYS_GETGID:
    case SYS_GETEGID:
        result = 0;
        break;
    case SYS_NANOSLEEP:
        result = sys_nanosleep(process, frame->rdi, frame->rsi);
        break;
    case SYS_CLOCK_GETRES:
        result = sys_clock_getres(process, frame->rdi, frame->rsi);
        break;
    case SYS_MREMAP:
        result = sys_mremap(process, frame->rdi, frame->rsi, frame->rdx,
                            frame->r10, frame->r8);
        break;
    case SYS_PRCTL:
        result = sys_prctl(process, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10, frame->r8);
        break;
    case SYS_SIGALTSTACK:
        result = sys_sigaltstack(process, frame->rdi, frame->rsi);
        break;
    case SYS_UNLINKAT:
        result = sys_unlinkat(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_MKDIRAT:
        result = sys_mkdirat(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_RENAMEAT:
        result = sys_renameat(process, frame->rdi, frame->rsi, frame->rdx,
                              frame->r10);
        break;
    case SYS_FACCESSAT:
        result = sys_faccessat(process, frame->rdi, frame->rsi, frame->rdx,
                               frame->r10);
        break;
    case SYS_DUP3:
        result = sys_dup3(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_PIPE2:
        result = sys_pipe2(process, frame->rdi, frame->rsi);
        break;
    case SYS_WAIT4:
        result = sys_wait4(process, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10);
        break;
    case SYS_GETPGID:
        result = (long)process->pid;
        break;
    case SYS_SETPGID:
        result = 0;
        break;
    case SYS_SETSID:
        result = (long)process->pid;
        break;
    case SYS_CLONE:
        result = sys_clone(process, frame, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10, frame->r8);
        break;
    case SYS_STATX:
        result = sys_statx(process, frame->rdi, frame->rsi, frame->rdx,
                           frame->r10, frame->r8);
        break;
    case SYS_UTIMENSAT:
        result = sys_utimensat(process, frame->rdi, frame->rsi, frame->rdx,
                               frame->r10);
        break;
    case SYS_FCHMOD:
        result = sys_fchmod(process, frame->rdi, frame->rsi);
        break;
    case SYS_FCHMODAT:
        result = sys_fchmodat(process, frame->rdi, frame->rsi, frame->rdx,
                              frame->r10);
        break;
    case SYS_READLINKAT:
        result = sys_readlinkat(process, frame->rdi, frame->rsi, frame->rdx,
                                frame->r10);
        break;
    case SYS_SYMLINKAT:
        result = sys_symlinkat(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_SENDFILE:
        result = sys_sendfile(process, frame->rdi, frame->rsi, frame->rdx,
                              frame->r10);
        break;
    case SYS_GETTIMEOFDAY:
        result = sys_gettimeofday(process, frame->rdi, frame->rsi);
        break;
    case SYS_GETRUSAGE:
        result = sys_getrusage(process, frame->rdi, frame->rsi);
        break;
    case SYS_SCHED_GETAFFINITY:
        result = sys_sched_getaffinity(process, frame->rdi, frame->rsi,
                                       frame->rdx);
        break;
    case SYS_SCHED_SETAFFINITY:
        result = sys_sched_setaffinity(process, frame->rdi, frame->rsi,
                                       frame->rdx);
        break;
    case SYS_EPOLL_PWAIT:
        result = sys_epoll_pwait(process, frame->rdi, frame->rsi, frame->rdx,
                                 frame->r10, frame->r8, frame->r9);
        break;
    case SYS_RT_SIGPENDING:
        result = sys_rt_sigpending(process, frame->rdi, frame->rsi);
        break;
    case SYS_RT_SIGSUSPEND:
        result = sys_rt_sigsuspend(process, frame->rdi, frame->rsi);
        break;
    case SYS_RT_SIGTIMEDWAIT:
        result = sys_rt_sigtimedwait(process, frame->rdi, frame->rsi,
                                     frame->rdx, frame->r10);
        break;
    case SYS_FALLOCATE:
        result = sys_fallocate(process, frame->rdi, frame->rsi, frame->rdx,
                               frame->r10);
        break;
    case SYS_OPENAT2:
        result = sys_openat2(process, frame->rdi, frame->rsi, frame->rdx,
                             frame->r10);
        break;
    case SYS_FSTATFS:
        result = sys_fstatfs(process, frame->rdi, frame->rsi);
        break;
    case SYS_STATFS:
        result = sys_statfs(process, frame->rdi, frame->rsi);
        break;
    case SYS_UMASK:
        result = sys_umask(process, frame->rdi);
        break;
    case SYS_FCHDIR:
        result = sys_fchdir(process, frame->rdi);
        break;
    case SYS_FSYNC:
    case SYS_FDATASYNC:
        result = sys_fsync(process, frame->rdi);
        break;
    case SYS_MSYNC:
        result = sys_msync(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_MLOCK:
    case SYS_MUNLOCK:
        result = sys_mlock(process, frame->rdi, frame->rsi);
        break;
    case SYS_MINCORE:
        result = sys_mincore(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_PREAD64:
        result = sys_pread64(process, frame->rdi, frame->rsi, frame->rdx,
                             frame->r10);
        break;
    case SYS_PWRITE64:
        result = sys_pwrite64(process, frame->rdi, frame->rsi, frame->rdx,
                              frame->r10);
        break;
    case SYS_PREADV:
        result = sys_preadv(process, frame->rdi, frame->rsi, frame->rdx,
                            frame->r10);
        break;
    case SYS_PWRITEV:
        result = sys_pwritev(process, frame->rdi, frame->rsi, frame->rdx,
                             frame->r10);
        break;
    case SYS_TIMES:
        result = sys_times(process, frame->rdi);
        break;
    case SYS_GETCPU:
        result = sys_getcpu(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_SCHED_GETPARAM:
        result = sys_sched_getparam(process, frame->rdi, frame->rsi);
        break;
    case SYS_SCHED_GETSCHEDULER:
        result = sys_sched_getscheduler(process, frame->rdi);
        break;
    case SYS_GETPRIORITY:
        result = sys_getpriority(process, frame->rdi, frame->rsi);
        break;
    case SYS_SETPRIORITY:
        result = sys_setpriority(process, frame->rdi, frame->rsi,
                                 frame->rdx);
        break;
    case SYS_CLOCK_NANOSLEEP:
        result = sys_clock_nanosleep(process, frame->rdi, frame->rsi,
                                     frame->rdx, frame->r10);
        break;
    case SYS_SYSINFO:
        result = sys_sysinfo(process, frame->rdi);
        break;
    case SYS_RT_TGSIGQUEUEINFO:
        result = sys_rt_tgsigqueueinfo(process, frame->rdi, frame->rsi,
                                       frame->rdx, frame->r10);
        break;
    case SYS_LINUX_MMAP:
        result = sys_linux_mmap(process, frame->rdi, frame->rsi, frame->rdx,
                                frame->r10, frame->r8, frame->r9);
        break;
    case SYS_RT_SIGACTION:
        result = sys_rt_sigaction(process, frame->rdi, frame->rsi, frame->rdx,
                                  frame->r10);
        break;
    case SYS_RT_SIGPROCMASK:
        result = sys_rt_sigprocmask(process, frame->rdi, frame->rsi,
                                    frame->rdx, frame->r10);
        break;
    case SYS_RT_SIGRETURN:
        result = sys_rt_sigreturn(process, frame);
        frame->rax = (u64)result;
        return;
    case SYS_TGKILL:
        result = sys_tgkill(process, frame->rdi, frame->rsi, frame->rdx);
        break;
    case SYS_KILL:
        result = sys_kill(process, frame->rdi, frame->rsi);
        break;
    default:
        /* Unknown modern numbers report ENOSYS; legacy numbers keep -1 so
         * the old convention stays intact. */
        result = number >= 86 ? -38 : -1;
        break;
    }
    /* Legacy calls (0-85) only report -1; record EIO so SYS_LAST_ERROR has
     * something truthful to return.  Calls 86 and up already return -errno. */
    if (result == -1 && number <= SYS_BRK) {
        struct thread *current = sched_current();
        if (current)
            current->last_error = 5;
    }
    frame->rax = (u64)result;
    /* Deliver on the way back to Ring3 so the handler sees the completed
     * syscall in the saved context. */
    signal_deliver(process, frame);
}

