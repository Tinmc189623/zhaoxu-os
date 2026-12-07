#ifndef ZHAOXU_USERLIB_H
#define ZHAOXU_USERLIB_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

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
#define SYS_INSTALL_CONFIG  71
#define SYS_FORK             72
#define SYS_EXEC             73
#define SYS_PIPE             74
#define SYS_DUP2             75
#define SYS_IOCTL            76
#define SYS_STAT             77
#define SYS_GETPPID          78
#define SYS_CONSOLE_COLOR    79
#define SYS_PTY              80
#define SYS_KLOG             81
#define SYS_MKDIR            82
#define SYS_RMDIR            83
#define SYS_RENAME           84
#define SYS_BRK              85
#define SYS_MPROTECT         86
#define SYS_MADVISE          87
#define SYS_ARCH_PRCTL       88
#define SYS_FUTEX            92
#define SYS_SET_TID_ADDRESS  89
#define SYS_GETTID           90
#define SYS_EXIT_GROUP       91
#define SYS_RT_SIGACTION     93
#define SYS_RT_SIGPROCMASK   94
#define SYS_RT_SIGRETURN     95
#define SYS_TGKILL           96
#define SYS_KILL             97
#define SYS_GETRANDOM        98
#define SYS_CLOCK_GETTIME    99
#define SYS_SET_ROBUST_LIST  100
#define SYS_PRLIMIT64        101
#define SYS_GETRLIMIT        102
#define SYS_UNAME            103
#define SYS_ACCESS           104
#define SYS_READLINK         105
#define SYS_LAST_ERROR       112
#define SYS_ZXE_STUB_ALLOC   114
#define SYS_ZXE_STUB_SEAL    115
#define SYS_ZXE_DLOPEN       116
#define SYS_ZXE_DLCLOSE      117
/* Linux ABI batch (kernel/proc/linux_abi.c). */
#define SYS_OPENAT           118
#define SYS_NEWFSTATAT       119
#define SYS_FSTAT            120
#define SYS_GETDENTS64       121
#define SYS_READV            122
#define SYS_WRITEV           123
#define SYS_PPOLL            124
#define SYS_SCHED_YIELD      125
#define SYS_GETCWD           126
#define SYS_CHDIR            127
#define SYS_GETUID           128
#define SYS_GETEUID          129
#define SYS_GETGID           130
#define SYS_GETEGID          131
#define SYS_NANOSLEEP        132
#define SYS_CLOCK_GETRES     133
#define SYS_MREMAP           134
#define SYS_PRCTL            135
#define SYS_SIGALTSTACK      136
#define SYS_UNLINKAT         137
#define SYS_MKDIRAT          138
#define SYS_RENAMEAT         139
#define SYS_FACCESSAT        140
#define SYS_DUP3             141
#define SYS_PIPE2            142
#define SYS_WAIT4            143
#define SYS_GETPGID          144
#define SYS_SETPGID          145
#define SYS_SETSID           146
#define SYS_CLONE            147
/* Linux ABI second batch (kernel/proc/linux_abi2.c). */
#define SYS_STATX            148
#define SYS_UTIMENSAT        149
#define SYS_FCHMOD           150
#define SYS_FCHMODAT         151
#define SYS_READLINKAT       152
#define SYS_SYMLINKAT        153
#define SYS_SENDFILE         154
#define SYS_GETTIMEOFDAY     155
#define SYS_GETRUSAGE        156
#define SYS_SCHED_GETAFFINITY 157
#define SYS_SCHED_SETAFFINITY 158
#define SYS_EPOLL_PWAIT      159
#define SYS_RT_SIGPENDING    160
#define SYS_RT_SIGSUSPEND    161
#define SYS_RT_SIGTIMEDWAIT  162
#define SYS_FALLOCATE        163
#define SYS_OPENAT2          164
#define SYS_FSTATFS          165
#define SYS_STATFS           166
#define SYS_UMASK            167
#define SYS_FCHDIR           168
#define SYS_FSYNC            169
#define SYS_FDATASYNC        170
#define SYS_MSYNC            171
#define SYS_MLOCK            172
#define SYS_MUNLOCK          173
#define SYS_MINCORE          174
#define SYS_PREAD64          175
#define SYS_PWRITE64         176
#define SYS_PREADV           177
#define SYS_PWRITEV          178
#define SYS_TIMES            179
#define SYS_GETCPU           180
#define SYS_SCHED_GETPARAM   181
#define SYS_SCHED_GETSCHEDULER 182
#define SYS_GETPRIORITY      183
#define SYS_SETPRIORITY      184
#define SYS_CLOCK_NANOSLEEP  185
#define SYS_SYSINFO          186
#define SYS_RT_TGSIGQUEUEINFO 187
#define SYS_CONSOLE_CLEAR    113

#define CLOCK_REALTIME  0
#define CLOCK_MONOTONIC 1
#define RLIMIT_NOFILE   7

struct zos_rlimit64 {
    unsigned long current;
    unsigned long maximum;
};

struct zos_utsname {
    char sysname[65];
    char nodename[65];
    char release[65];
    char version[65];
    char machine[65];
    char domainname[65];
};

#define SIGUSR1 10
#define SIGUSR2 12
#define SA_SIGINFO   0x00000004UL
#define SA_RESTORER  0x04000000UL

struct zos_sigaction {
    unsigned long handler;
    unsigned long flags;
    unsigned long restorer;
    unsigned long mask;
};

#define ARCH_SET_FS 0x1002
#define ARCH_GET_FS 0x1003

#define FUTEX_WAIT        0
#define FUTEX_WAKE        1
#define FUTEX_WAIT_BITSET 9
#define FUTEX_WAKE_BITSET 10
#define FUTEX_PRIVATE_FLAG 128

/* Terminal ABI mirrored from kernel/include/tty.h. */
struct termios {
    unsigned int c_iflag;
    unsigned int c_oflag;
    unsigned int c_cflag;
    unsigned int c_lflag;
    unsigned char c_line;
    unsigned char c_cc[19];
};

struct winsize {
    unsigned short ws_row;
    unsigned short ws_col;
    unsigned short ws_xpixel;
    unsigned short ws_ypixel;
};

#define TCGETS      0x5401
#define TCSETS      0x5402
#define TIOCGWINSZ  0x5413
#define FIONREAD    0x541B

#define ICANON      0x0002
#define ECHO        0x0008
#define ISIG        0x0001

#define VERASE      2
#define VMIN        6
#define VTIME       5

#define AF_UNIX      1
#define SOCK_STREAM  1
#define SOL_SOCKET   1
#define SCM_RIGHTS   1

#define POLLIN   0x001
#define POLLOUT  0x004
#define POLLERR  0x008
#define POLLHUP  0x010
#define POLLNVAL 0x020

#define EPOLLIN  0x001
#define EPOLLOUT 0x004
#define EPOLLERR 0x008
#define EPOLLHUP 0x010

#define EPOLL_CTL_ADD 1
#define EPOLL_CTL_DEL 2
#define EPOLL_CTL_MOD 3

#define EFD_SEMAPHORE 1
#define EFD_NONBLOCK  0x800

#define CLOCK_REALTIME  0
#define CLOCK_MONOTONIC 1
#define TFD_TIMER_ABSTIME 1

#define O_NONBLOCK 0x800

#define F_DUPFD 0
#define F_GETFD 1
#define F_SETFD 2
#define F_GETFL 3
#define F_SETFL 4

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

struct sockaddr_un {
    unsigned short sun_family;
    char sun_path[108];
};

struct iovec {
    void *iov_base;
    unsigned long iov_len;
};

struct msghdr {
    void *msg_name;
    unsigned int msg_namelen;
    unsigned int padding0;
    struct iovec *msg_iov;
    unsigned long msg_iovlen;
    void *msg_control;
    unsigned long msg_controllen;
    unsigned int msg_flags;
    unsigned int padding1;
};

struct cmsghdr {
    unsigned long cmsg_len;
    int cmsg_level;
    int cmsg_type;
};

struct pollfd {
    int fd;
    short events;
    short revents;
};

struct zos_mmap_args {
    unsigned long address;
    unsigned long length;
    unsigned long protection;
    unsigned long flags;
    long fd;
    unsigned long offset;
};

struct zos_timespec {
    long long seconds;
    long long nanoseconds;
};

/* Linux x86_64 struct stat (144 bytes); the kernel writes this layout. */
struct zos_stat {
    unsigned long device;
    unsigned long inode;
    unsigned long nlink;
    unsigned int mode;
    unsigned int uid;
    unsigned int gid;
    unsigned int pad0;
    unsigned long rdev;
    long long size;
    long long blksize;
    long long blocks;
    long long atime_seconds;
    long long atime_nanoseconds;
    long long mtime_seconds;
    long long mtime_nanoseconds;
    long long ctime_seconds;
    long long ctime_nanoseconds;
    long long reserved[3];
};

struct zos_iovec {
    unsigned long base;
    unsigned long length;
};

/* statx UAPI (Linux x86_64 layout, 256 bytes). */
struct zos_statx_timestamp {
    long long seconds;
    unsigned int nanoseconds;
    int reserved;
};

struct zos_statx {
    unsigned int mask;
    unsigned int blksize;
    unsigned long attributes;
    unsigned int nlink;
    unsigned int uid;
    unsigned int gid;
    unsigned short mode;
    unsigned short spare0;
    unsigned long inode;
    unsigned long size;
    unsigned long blocks;
    unsigned long attributes_mask;
    struct zos_statx_timestamp atime;
    struct zos_statx_timestamp btime;
    struct zos_statx_timestamp ctime;
    struct zos_statx_timestamp mtime;
    unsigned int rdev_major;
    unsigned int rdev_minor;
    unsigned int dev_major;
    unsigned int dev_minor;
    unsigned long spare2[14];
};

struct zos_timeval {
    long long seconds;
    long long microseconds;
};

struct zos_open_how {
    unsigned long flags;
    unsigned long mode;
    unsigned long resolve;
};

struct zos_statfs {
    long long type;
    long long block_size;
    unsigned long blocks;
    unsigned long blocks_free;
    unsigned long blocks_available;
    unsigned long files;
    unsigned long files_free;
    int fsid[2];
    long long name_length;
    long long fragment_size;
    long long flags;
    long long spare[4];
};

/* sysinfo UAPI (104 bytes on x86_64). */
struct zos_sysinfo {
    long long uptime;
    unsigned long loads[3];
    unsigned long totalram;
    unsigned long freeram;
    unsigned long sharedram;
    unsigned long bufferram;
    unsigned long totalswap;
    unsigned long freeswap;
    unsigned short procs;
    unsigned short pad;
    unsigned long totalhigh;
    unsigned long freehigh;
    unsigned int mem_unit;
};

struct zos_tms {
    long long utime;
    long long stime;
    long long cutime;
    long long cstime;
};

struct zos_stack {
    unsigned long sp;
    int flags;
    unsigned int pad;
    unsigned long size;
};

struct zos_linux_dirent64 {
    unsigned long inode;
    long long offset;
    unsigned short record_length;
    unsigned char type;
    char name[];
} __attribute__((packed));

#define AT_FDCWD (-100)
#define AT_REMOVEDIR 0x200
#define AT_EMPTY_PATH 0x1000
#define DT_DIR 4
#define DT_REG 8

#define WNOHANG 1

struct zos_itimerspec {
    struct zos_timespec interval;
    struct zos_timespec value;
};

struct zos_epoll_event {
    unsigned int events;
    unsigned long long data;
} __attribute__((packed));

#define CMSG_ALIGN(length) (((length) + 7ul) & ~7ul)
#define CMSG_LEN(length) (sizeof(struct cmsghdr) + (length))
#define CMSG_SPACE(length) \
    (CMSG_ALIGN(sizeof(struct cmsghdr)) + CMSG_ALIGN(length))
#define CMSG_DATA(cmsg) ((unsigned char *)(cmsg) + sizeof(struct cmsghdr))

struct zos_fb_info {
    unsigned long address;
    unsigned long width;
    unsigned long height;
    unsigned long stride;
    unsigned long format;
};

static inline long syscall3(long number, long a, long b, long c)
{
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long syscall4(long number, long a, long b, long c, long d)
{
    register long r10 __asm__("r10") = d;
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long syscall5(long number, long a, long b, long c, long d,
                            long e)
{
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long syscall6(long number, long a, long b, long c, long d,
                            long e, long f)
{
    register long r10 __asm__("r10") = d;
    register long r8 __asm__("r8") = e;
    register long r9 __asm__("r9") = f;
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8),
                       "r"(r9)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long sys_write(int fd, const void *buffer, u64 length)
{
    return syscall3(SYS_WRITE, fd, (long)buffer, (long)length);
}

static inline long sys_open(const char *path, int flags)
{
    return syscall3(SYS_OPEN, (long)path, flags, 0);
}

static inline long sys_read(int fd, void *buffer, u64 length)
{
    return syscall3(SYS_READ, fd, (long)buffer, (long)length);
}

static inline long sys_close(int fd)
{
    return syscall3(SYS_CLOSE, fd, 0, 0);
}

static inline long sys_getpid(void)
{
    return syscall3(SYS_GETPID, 0, 0, 0);
}

/* Parent process id recorded when the kernel spawned this process. */
static inline long sys_getppid(void)
{
    return syscall3(SYS_GETPPID, 0, 0, 0);
}

static inline long sys_uptime(void)
{
    return syscall3(SYS_UPTIME, 0, 0, 0);
}

static inline long sys_spawn(const char *path)
{
    return syscall3(SYS_SPAWN, (long)path, 0, 0);
}

static inline long sys_spawn_arg(const char *path, const char *argument)
{
    return syscall3(SYS_SPAWN_ARG, (long)path, (long)argument, 0);
}

static inline long sys_wait(long pid, int *status)
{
    return syscall3(SYS_WAIT, pid, (long)status, 0);
}

/* POSIX process control.  fork() returns 0 in the child and the new pid in
 * the parent; execv() replaces the image and only returns on failure. */
static inline long sys_fork(void)
{
    return syscall3(SYS_FORK, 0, 0, 0);
}

static inline long sys_execv(const char *path, char *const argv[])
{
    int argc = 0;
    if (argv) {
        while (argv[argc] && argc < 16)
            argc++;
    }
    return syscall3(SYS_EXEC, (long)path, (long)argv, argc);
}

/* POSIX pipes and descriptor duplication.  Descriptor numbers are in the
 * zfd range (64 and above), matching sockets and memfds. */
static inline long sys_pipe(int fds[2])
{
    return syscall3(SYS_PIPE, (long)fds, 0, 0);
}

static inline long sys_dup2(int oldfd, int newfd)
{
    return syscall3(SYS_DUP2, oldfd, newfd, 0);
}

/* Terminal control for fd 0/1/2; returns -1 when the descriptor has been
 * redirected to a pipe or socket. */
static inline long sys_ioctl(int fd, unsigned long request, void *argument)
{
    return syscall3(SYS_IOCTL, fd, (long)request, (long)argument);
}

static inline int sys_isatty(int fd)
{
    struct termios termios;
    return sys_ioctl(fd, TCGETS, &termios) == 0;
}

static inline long sys_port_listen(const char *name)
{
    return syscall3(SYS_PORT_LISTEN, (long)name, 0, 0);
}

static inline long sys_port_connect(const char *name)
{
    return syscall3(SYS_PORT_CONNECT, (long)name, 0, 0);
}

static inline long sys_port_accept(long port)
{
    return syscall3(SYS_PORT_ACCEPT, port, 0, 0);
}

static inline long sys_port_send(long channel, long type, const void *data,
                                 long length)
{
    return syscall4(SYS_PORT_SEND, channel, type, (long)data, length);
}

static inline long sys_port_recv(long channel, unsigned long *type, void *data,
                                 long capacity)
{
    return syscall4(SYS_PORT_RECV, channel, (long)type, (long)data, capacity);
}

static inline long sys_port_close(long handle)
{
    return syscall3(SYS_PORT_CLOSE, handle, 0, 0);
}

static inline long sys_shm_create(unsigned long size)
{
    return syscall3(SYS_SHM_CREATE, (long)size, 0, 0);
}

static inline long sys_shm_map(long id)
{
    return syscall3(SYS_SHM_MAP, id, 0, 0);
}

static inline long sys_shm_unmap(long id)
{
    return syscall3(SYS_SHM_UNMAP, id, 0, 0);
}

static inline long sys_shm_close(long id)
{
    return syscall3(SYS_SHM_CLOSE, id, 0, 0);
}

static inline long sys_fb_map(struct zos_fb_info *info)
{
    return syscall3(SYS_FB_MAP, (long)info, 0, 0);
}

static inline long sys_mouse(unsigned long state[3])
{
    return syscall3(SYS_MOUSE, (long)state, 0, 0);
}

static inline long sys_key(void)
{
    return syscall3(SYS_KEY, 0, 0, 0);
}

static inline long sys_sleep(unsigned long milliseconds)
{
    return syscall3(SYS_SLEEP, (long)milliseconds, 0, 0);
}

static inline long sys_cpus(void)
{
    return syscall3(SYS_CPUS, 0, 0, 0);
}

static inline long sys_rtc(void *time)
{
    return syscall3(SYS_RTC, (long)time, 0, 0);
}

static inline long sys_read_path(const char *path, void *buffer,
                                 unsigned long capacity)
{
    return syscall3(SYS_READ_PATH, (long)path, (long)buffer, (long)capacity);
}

static inline long sys_port_try_accept(long port, unsigned long *channel)
{
    return syscall3(SYS_PORT_TRY_ACCEPT, port, (long)channel, 0);
}

static inline long sys_port_try_recv(long channel, unsigned long *type,
                                     void *data, long capacity)
{
    return syscall4(SYS_PORT_TRY_RECV, channel, (long)type, (long)data,
                    capacity);
}

static inline long sys_serial_write(const void *data, unsigned long length)
{
    return syscall3(SYS_SERIAL_WRITE, (long)data, (long)length, 0);
}

static inline long sys_readdir(const char *path, void *buffer,
                               unsigned long capacity)
{
    return syscall3(SYS_READDIR, (long)path, (long)buffer, (long)capacity);
}

static inline long sys_disks(void *buffer, unsigned long capacity)
{
    return syscall3(SYS_DISKS, (long)buffer, (long)capacity, 0);
}

static inline long sys_install(long target, long gpt)
{
    return syscall3(SYS_INSTALL, target, gpt, 0);
}

static inline long sys_write_file(const char *path, const void *data,
                                  unsigned long size)
{
    return syscall3(SYS_WRITE_FILE, (long)path, (long)data, (long)size);
}

static inline long sys_unlink(const char *path)
{
    return syscall3(SYS_UNLINK, (long)path, 0, 0);
}

static inline long sys_data_volume(void)
{
    return syscall3(SYS_DATA_VOLUME, 0, 0, 0);
}

static inline unsigned long sys_dev_alloc_page(void)
{
    return (unsigned long)syscall3(SYS_DEV_ALLOC, 0, 0, 0);
}

static inline long sys_boot_font(void *buffer, unsigned long capacity)
{
    return syscall3(SYS_BOOT_FONT, (long)buffer, (long)capacity, 0);
}

static inline long sys_boot_wallpaper(void *buffer, unsigned long capacity)
{
    return syscall3(SYS_BOOT_WALLPAPER, (long)buffer, (long)capacity, 0);
}

/* Display service only: physical address of one memfd page. */
static inline long sys_memfd_phys(long fd, unsigned long index)
{
    return syscall3(SYS_MEMFD_PHYS, fd, index, 0);
}

/* Trusted display and driver services: map a device MMIO BAR into the
 * caller's address space and return the user virtual address. */
static inline long sys_map_phys(unsigned long physical, unsigned long size)
{
    return syscall3(SYS_MAP_PHYS, (long)physical, (long)size, 0);
}

/* ZXE v1.1 userland dynamic linker: executable stub pages.  Allocate RW,
 * write the push/jmp stubs, then seal RX. */
static inline long sys_zxe_stub_alloc(unsigned long pages)
{
    return syscall3(SYS_ZXE_STUB_ALLOC, (long)pages, 0, 0);
}

static inline long sys_zxe_stub_seal(unsigned long address,
                                     unsigned long pages)
{
    return syscall3(SYS_ZXE_STUB_SEAL, (long)address, (long)pages, 0);
}

static inline void sys_exit(int status)
{
    syscall3(SYS_EXIT, status, 0, 0);
    for (;;)
        __asm__ volatile("hlt");
}

/* Trusted whole-device block I/O; only /bin/ext4fs holds the capability. */
static inline long sys_blk_count(void)
{
    return syscall3(SYS_BLK_COUNT, 0, 0, 0);
}

static inline long sys_blk_info(int disk, u64 *sectors, u64 *port)
{
    return syscall3(SYS_BLK_INFO, disk, (long)sectors, (long)port);
}

static inline long sys_blk_read(int disk, u64 lba, u32 count, void *buffer)
{
    return syscall4(SYS_BLK_READ, disk, (long)lba, count, (long)buffer);
}

static inline long sys_blk_write(int disk, u64 lba, u32 count,
                                 const void *buffer)
{
    return syscall4(SYS_BLK_WRITE, disk, (long)lba, count, (long)buffer);
}

static inline long sys_blk_flush(int disk)
{
    return syscall3(SYS_BLK_FLUSH, disk, 0, 0);
}

/* AF_UNIX + memfd + poll (Wayland transport).  Descriptors returned here
 * start at 64 and are closed with the ordinary sys_close(). */
static inline long sys_socket(int domain, int type, int protocol)
{
    return syscall3(SYS_SOCKET, domain, type, protocol);
}

static inline long sys_socketpair(int domain, int type, int protocol,
                                  int descriptors[2])
{
    return syscall4(SYS_SOCKETPAIR, domain, type, protocol,
                    (long)descriptors);
}

static inline long sys_bind(long fd, const struct sockaddr_un *address,
                            unsigned long length)
{
    return syscall3(SYS_BIND, fd, (long)address, length);
}

static inline long sys_listen(long fd, int backlog)
{
    return syscall3(SYS_LISTEN, fd, backlog, 0);
}

static inline long sys_accept(long fd, struct sockaddr_un *address,
                              unsigned int *length)
{
    return syscall3(SYS_ACCEPT, fd, (long)address, (long)length);
}

static inline long sys_connect(long fd, const struct sockaddr_un *address,
                               unsigned long length)
{
    return syscall3(SYS_CONNECT, fd, (long)address, length);
}

static inline long sys_sendmsg(long fd, const struct msghdr *message,
                               int flags)
{
    return syscall3(SYS_SENDMSG, fd, (long)message, flags);
}

static inline long sys_recvmsg(long fd, struct msghdr *message, int flags)
{
    return syscall3(SYS_RECVMSG, fd, (long)message, flags);
}

static inline long sys_poll(struct pollfd *fds, unsigned long count,
                            int timeout)
{
    return syscall3(SYS_POLL, (long)fds, count, timeout);
}

static inline long sys_memfd_create(const char *name, unsigned int flags)
{
    return syscall3(SYS_MEMFD_CREATE, (long)name, flags, 0);
}

static inline long sys_ftruncate(long fd, unsigned long size)
{
    return syscall3(SYS_FTRUNCATE, fd, size, 0);
}

static inline long sys_lseek(long fd, long offset, int whence)
{
    return syscall3(SYS_LSEEK, fd, offset, whence);
}

static inline long sys_mmap(struct zos_mmap_args *arguments)
{
    return syscall3(SYS_MMAP, (long)arguments, 0, 0);
}

static inline long sys_munmap(void *address, unsigned long length)
{
    return syscall3(SYS_MUNMAP, (long)address, length, 0);
}

/* Query (NULL) or move the program break. */
static inline long sys_brk(void *address)
{
    return syscall3(SYS_BRK, (long)address, 0, 0);
}

/* Change protection on an existing mapping; returns 0 or -errno. */
static inline long sys_mprotect(void *address, unsigned long length, int prot)
{
    return syscall3(SYS_MPROTECT, (long)address, length, prot);
}

/* Advise the kernel about a mapping; returns 0 or -errno. */
static inline long sys_madvise(void *address, unsigned long length, int advice)
{
    return syscall3(SYS_MADVISE, (long)address, length, advice);
}

/* Move the thread-local storage base (arch_prctl SET_FS/GET_FS). */
static inline long sys_arch_prctl(int code, void *address)
{
    return syscall3(SYS_ARCH_PRCTL, code, (long)address, 0);
}

/* Sleep or wake on a shared 32-bit word (futex). */
static inline long sys_futex(volatile int *address, int operation, int value,
                             const struct zos_timespec *timeout, int bitset)
{
    return syscall5(SYS_FUTEX, (long)address, operation, value,
                    (long)timeout, bitset);
}

/* Install or query a signal action (32-byte record, 8-byte mask). */
static inline long sys_rt_sigaction(int signal_number,
                                    const struct zos_sigaction *action,
                                    struct zos_sigaction *old)
{
    return syscall4(SYS_RT_SIGACTION, signal_number, (long)action,
                    (long)old, 8);
}

/* Read or change the blocked-signal mask. */
static inline long sys_rt_sigprocmask(int how, const unsigned long *set,
                                      unsigned long *old)
{
    return syscall4(SYS_RT_SIGPROCMASK, how, (long)set, (long)old, 8);
}

/* Send a signal to one process. */
static inline long sys_kill(long pid, int signal_number)
{
    return syscall3(SYS_KILL, pid, signal_number, 0);
}

/* Send a signal to one thread of a process. */
static inline long sys_tgkill(long tgid, long tid, int signal_number)
{
    return syscall3(SYS_TGKILL, tgid, tid, signal_number);
}

static inline long sys_gettid(void)
{
    return syscall3(SYS_GETTID, 0, 0, 0);
}

/* Register the word the kernel zeroes when this thread exits. */
static inline long sys_set_tid_address(int *tid_word)
{
    return syscall3(SYS_SET_TID_ADDRESS, (long)tid_word, 0, 0);
}

/* End the whole process with `status`. */
static inline long sys_exit_group(int status)
{
    return syscall3(SYS_EXIT_GROUP, status, 0, 0);
}

static inline long sys_getrandom(void *buffer, unsigned long length,
                                 unsigned int flags)
{
    return syscall3(SYS_GETRANDOM, (long)buffer, (long)length, flags);
}

static inline long sys_clock_gettime(int clock_id, struct zos_timespec *time)
{
    return syscall3(SYS_CLOCK_GETTIME, clock_id, (long)time, 0);
}

static inline long sys_uname(struct zos_utsname *name)
{
    return syscall3(SYS_UNAME, (long)name, 0, 0);
}

static inline long sys_access(const char *path, int mode)
{
    return syscall3(SYS_ACCESS, (long)path, mode, 0);
}

static inline long sys_readlink(const char *path, char *buffer,
                                unsigned long capacity)
{
    return syscall3(SYS_READLINK, (long)path, (long)buffer, (long)capacity);
}

static inline long sys_getrlimit(int resource, struct zos_rlimit64 *limit)
{
    return syscall3(SYS_GETRLIMIT, resource, (long)limit, 0);
}

/* ---- Linux ABI batch (118-146) ---- */

static inline long sys_openat(int dirfd, const char *path, int flags,
                              int mode)
{
    return syscall4(SYS_OPENAT, dirfd, (long)path, flags, mode);
}

static inline long sys_newfstatat(int dirfd, const char *path,
                                  struct zos_stat *stat, int flags)
{
    return syscall4(SYS_NEWFSTATAT, dirfd, (long)path, (long)stat, flags);
}

static inline long sys_fstat(int fd, struct zos_stat *stat)
{
    return syscall3(SYS_FSTAT, fd, (long)stat, 0);
}

static inline long sys_getdents64(int fd, void *buffer, unsigned long count)
{
    return syscall3(SYS_GETDENTS64, fd, (long)buffer, (long)count);
}

static inline long sys_readv(int fd, const struct zos_iovec *vectors,
                             int count)
{
    return syscall3(SYS_READV, fd, (long)vectors, count);
}

static inline long sys_writev(int fd, const struct zos_iovec *vectors,
                              int count)
{
    return syscall3(SYS_WRITEV, fd, (long)vectors, count);
}

static inline long sys_ppoll(struct pollfd *fds, unsigned long count,
                             const struct zos_timespec *timeout,
                             const unsigned long *sigmask,
                             unsigned long sigsetsize)
{
    return syscall5(SYS_PPOLL, (long)fds, (long)count, (long)timeout,
                    (long)sigmask, (long)sigsetsize);
}

static inline long sys_sched_yield(void)
{
    return syscall3(SYS_SCHED_YIELD, 0, 0, 0);
}

static inline long sys_getcwd(char *buffer, unsigned long capacity)
{
    return syscall3(SYS_GETCWD, (long)buffer, (long)capacity, 0);
}

static inline long sys_chdir(const char *path)
{
    return syscall3(SYS_CHDIR, (long)path, 0, 0);
}

static inline long sys_getuid(void)
{
    return syscall3(SYS_GETUID, 0, 0, 0);
}

static inline long sys_geteuid(void)
{
    return syscall3(SYS_GETEUID, 0, 0, 0);
}

static inline long sys_getgid(void)
{
    return syscall3(SYS_GETGID, 0, 0, 0);
}

static inline long sys_getegid(void)
{
    return syscall3(SYS_GETEGID, 0, 0, 0);
}

static inline long sys_nanosleep(const struct zos_timespec *request,
                                 struct zos_timespec *remain)
{
    return syscall3(SYS_NANOSLEEP, (long)request, (long)remain, 0);
}

static inline long sys_clock_getres(int clock_id, struct zos_timespec *time)
{
    return syscall3(SYS_CLOCK_GETRES, clock_id, (long)time, 0);
}

static inline long sys_mremap(unsigned long old_address,
                              unsigned long old_size,
                              unsigned long new_size, int flags,
                              unsigned long new_address)
{
    return syscall5(SYS_MREMAP, (long)old_address, (long)old_size,
                    (long)new_size, flags, (long)new_address);
}

static inline long sys_prctl(int option, unsigned long arg2,
                             unsigned long arg3, unsigned long arg4,
                             unsigned long arg5)
{
    return syscall5(SYS_PRCTL, option, (long)arg2, (long)arg3,
                    (long)arg4, (long)arg5);
}

static inline long sys_sigaltstack(const struct zos_stack *new_stack,
                                   struct zos_stack *old_stack)
{
    return syscall3(SYS_SIGALTSTACK, (long)new_stack, (long)old_stack, 0);
}

static inline long sys_unlinkat(int dirfd, const char *path, int flags)
{
    return syscall3(SYS_UNLINKAT, dirfd, (long)path, flags);
}

static inline long sys_mkdirat(int dirfd, const char *path, int mode)
{
    return syscall3(SYS_MKDIRAT, dirfd, (long)path, mode);
}

static inline long sys_renameat(int old_dirfd, const char *old_path,
                                int new_dirfd, const char *new_path)
{
    return syscall4(SYS_RENAMEAT, old_dirfd, (long)old_path, new_dirfd,
                    (long)new_path);
}

static inline long sys_faccessat(int dirfd, const char *path, int mode,
                                 int flags)
{
    return syscall4(SYS_FACCESSAT, dirfd, (long)path, mode, flags);
}

static inline long sys_dup3(int oldfd, int newfd, int flags)
{
    return syscall3(SYS_DUP3, oldfd, newfd, flags);
}

static inline long sys_pipe2(int *fds, int flags)
{
    return syscall3(SYS_PIPE2, (long)fds, flags, 0);
}

static inline long sys_wait4(int pid, int *status, int options,
                             void *usage)
{
    return syscall4(SYS_WAIT4, pid, (long)status, options, (long)usage);
}

static inline long sys_getpgid(int pid)
{
    return syscall3(SYS_GETPGID, pid, 0, 0);
}

static inline long sys_setpgid(int pid, int group)
{
    return syscall3(SYS_SETPGID, pid, group, 0);
}

static inline long sys_setsid(void)
{
    return syscall3(SYS_SETSID, 0, 0, 0);
}

/* ---- Linux ABI second batch (148-188) ---- */

static inline long sys_statx(int dirfd, const char *path, int flags,
                             unsigned int mask, struct zos_statx *buffer)
{
    return syscall5(SYS_STATX, dirfd, (long)path, flags, mask,
                    (long)buffer);
}

static inline long sys_utimensat(int dirfd, const char *path,
                                 const struct zos_timespec times[2],
                                 int flags)
{
    return syscall4(SYS_UTIMENSAT, dirfd, (long)path, (long)times, flags);
}

static inline long sys_fchmod(int fd, int mode)
{
    return syscall3(SYS_FCHMOD, fd, mode, 0);
}

static inline long sys_fchmodat(int dirfd, const char *path, int mode,
                                int flags)
{
    return syscall4(SYS_FCHMODAT, dirfd, (long)path, mode, flags);
}

static inline long sys_readlinkat(int dirfd, const char *path, char *buffer,
                                  unsigned long capacity)
{
    return syscall4(SYS_READLINKAT, dirfd, (long)path, (long)buffer,
                    (long)capacity);
}

static inline long sys_symlinkat(const char *target, int dirfd,
                                 const char *link_path)
{
    return syscall3(SYS_SYMLINKAT, (long)target, dirfd, (long)link_path);
}

static inline long sys_sendfile(int out_fd, int in_fd, unsigned long *offset,
                                unsigned long count)
{
    return syscall4(SYS_SENDFILE, out_fd, in_fd, (long)offset,
                    (long)count);
}

static inline long sys_gettimeofday(struct zos_timeval *time, void *timezone)
{
    return syscall3(SYS_GETTIMEOFDAY, (long)time, (long)timezone, 0);
}

static inline long sys_getrusage(int who, void *usage)
{
    return syscall3(SYS_GETRUSAGE, who, (long)usage, 0);
}

static inline long sys_sched_getaffinity(int pid, unsigned long size,
                                         void *mask)
{
    return syscall4(SYS_SCHED_GETAFFINITY, pid, (long)size, (long)mask, 0);
}

static inline long sys_sched_setaffinity(int pid, unsigned long size,
                                         const void *mask)
{
    return syscall4(SYS_SCHED_SETAFFINITY, pid, (long)size, (long)mask, 0);
}

static inline long sys_epoll_pwait(int epfd, void *events, int max_events,
                                   int timeout, const void *sigmask,
                                   unsigned long sigsetsize)
{
    return syscall6(SYS_EPOLL_PWAIT, epfd, (long)events, max_events, timeout,
                    (long)sigmask, (long)sigsetsize);
}

static inline long sys_rt_sigpending(void *set, unsigned long size)
{
    return syscall3(SYS_RT_SIGPENDING, (long)set, (long)size, 0);
}

static inline long sys_rt_sigsuspend(const void *set, unsigned long size)
{
    return syscall3(SYS_RT_SIGSUSPEND, (long)set, (long)size, 0);
}

static inline long sys_rt_sigtimedwait(const void *set, void *info,
                                       const struct zos_timespec *timeout,
                                       unsigned long size)
{
    return syscall4(SYS_RT_SIGTIMEDWAIT, (long)set, (long)info,
                    (long)timeout, (long)size);
}

static inline long sys_fallocate(int fd, int mode, unsigned long offset,
                                 unsigned long length)
{
    return syscall4(SYS_FALLOCATE, fd, mode, (long)offset, (long)length);
}

static inline long sys_openat2(int dirfd, const char *path,
                               const struct zos_open_how *how,
                               unsigned long how_size)
{
    return syscall4(SYS_OPENAT2, dirfd, (long)path, (long)how,
                    (long)how_size);
}

static inline long sys_fstatfs(int fd, struct zos_statfs *buffer)
{
    return syscall3(SYS_FSTATFS, fd, (long)buffer, 0);
}

static inline long sys_statfs(const char *path, struct zos_statfs *buffer)
{
    return syscall3(SYS_STATFS, (long)path, (long)buffer, 0);
}

static inline long sys_umask(int mask)
{
    return syscall3(SYS_UMASK, mask, 0, 0);
}

static inline long sys_fchdir(int fd)
{
    return syscall3(SYS_FCHDIR, fd, 0, 0);
}

static inline long sys_fsync(int fd)
{
    return syscall3(SYS_FSYNC, fd, 0, 0);
}

static inline long sys_fdatasync(int fd)
{
    return syscall3(SYS_FDATASYNC, fd, 0, 0);
}

static inline long sys_msync(unsigned long address, unsigned long length,
                             int flags)
{
    return syscall3(SYS_MSYNC, (long)address, (long)length, flags);
}

static inline long sys_mlock(const void *address, unsigned long length)
{
    return syscall3(SYS_MLOCK, (long)address, (long)length, 0);
}

static inline long sys_munlock(const void *address, unsigned long length)
{
    return syscall3(SYS_MUNLOCK, (long)address, (long)length, 0);
}

static inline long sys_mincore(unsigned long address, unsigned long length,
                               unsigned char *vector)
{
    return syscall3(SYS_MINCORE, (long)address, (long)length, (long)vector);
}

static inline long sys_pread64(int fd, void *buffer, unsigned long count,
                               unsigned long offset)
{
    return syscall5(SYS_PREAD64, fd, (long)buffer, (long)count, (long)offset,
                    0);
}

static inline long sys_pwrite64(int fd, const void *buffer,
                                unsigned long count, unsigned long offset)
{
    return syscall5(SYS_PWRITE64, fd, (long)buffer, (long)count, (long)offset,
                    0);
}

static inline long sys_preadv(int fd, const struct iovec *iovecs, int count,
                              unsigned long offset)
{
    return syscall4(SYS_PREADV, fd, (long)iovecs, count, (long)offset);
}

static inline long sys_pwritev(int fd, const struct iovec *iovecs, int count,
                               unsigned long offset)
{
    return syscall4(SYS_PWRITEV, fd, (long)iovecs, count, (long)offset);
}

static inline long sys_times(struct zos_tms *tms)
{
    return syscall3(SYS_TIMES, (long)tms, 0, 0);
}

static inline long sys_getcpu(unsigned int *cpu, unsigned int *node,
                              void *cache)
{
    return syscall3(SYS_GETCPU, (long)cpu, (long)node, (long)cache);
}

static inline long sys_sched_getparam(int pid, int *priority)
{
    return syscall3(SYS_SCHED_GETPARAM, pid, (long)priority, 0);
}

static inline long sys_sched_getscheduler(int pid)
{
    return syscall3(SYS_SCHED_GETSCHEDULER, pid, 0, 0);
}

static inline long sys_getpriority(int which, int who)
{
    return syscall3(SYS_GETPRIORITY, which, who, 0);
}

static inline long sys_setpriority(int which, int who, int value)
{
    return syscall3(SYS_SETPRIORITY, which, who, value);
}

static inline long sys_clock_nanosleep(int clock_id, int flags,
                                       const struct zos_timespec *request,
                                       struct zos_timespec *remain)
{
    return syscall4(SYS_CLOCK_NANOSLEEP, clock_id, flags, (long)request,
                    (long)remain);
}

static inline long sys_sysinfo(struct zos_sysinfo *info)
{
    return syscall3(SYS_SYSINFO, (long)info, 0, 0);
}

static inline long sys_rt_tgsigqueueinfo(int tgid, int tid, int signal,
                                         const void *info)
{
    return syscall4(SYS_RT_TGSIGQUEUEINFO, tgid, tid, signal, (long)info);
}

/* Consume the errno recorded for the previous legacy (0-85) syscall. */
static inline long sys_last_error(void)
{
    return syscall3(SYS_LAST_ERROR, 0, 0, 0);
}

static inline long sys_fcntl(long fd, int command, long argument)
{
    return syscall3(SYS_FCNTL, fd, command, argument);
}

static inline long sys_eventfd(unsigned int initial, int flags)
{
    return syscall3(SYS_EVENTFD, initial, flags, 0);
}

static inline long sys_timerfd_create(int clock_id, int flags)
{
    return syscall3(SYS_TIMERFD_CREATE, clock_id, flags, 0);
}

static inline long sys_timerfd_settime(int fd, int flags,
                                       const struct zos_itimerspec *new_value,
                                       struct zos_itimerspec *old_value)
{
    return syscall4(SYS_TIMERFD_SETTIME, fd, flags, (long)new_value,
                    (long)old_value);
}

static inline long sys_timerfd_gettime(int fd, struct zos_itimerspec *current)
{
    return syscall3(SYS_TIMERFD_GETTIME, fd, (long)current, 0);
}

static inline long sys_epoll_create1(int flags)
{
    return syscall3(SYS_EPOLL_CREATE1, flags, 0, 0);
}

static inline long sys_epoll_ctl(int epfd, int op, int fd,
                                 struct zos_epoll_event *event)
{
    return syscall4(SYS_EPOLL_CTL, epfd, op, fd, (long)event);
}

static inline long sys_epoll_wait(int epfd, struct zos_epoll_event *events,
                                  int max_events, int timeout)
{
    return syscall4(SYS_EPOLL_WAIT, epfd, (long)events, max_events, timeout);
}

static inline long sys_install_error(char *buffer, unsigned long capacity)
{
    return syscall3(SYS_INSTALL_ERROR, (long)buffer, (long)capacity, 0);
}

/* Installer UI and worker share this page through shm.  The kernel updates
 * done/total after each coarse stage; the worker fills the result fields. */
struct zos_install_progress {
    volatile unsigned int done;
    volatile unsigned int total;
    volatile unsigned int finished;
    volatile int result;
    char error[128];
};

static inline long sys_install_progress(long target, long gpt,
                                        struct zos_install_progress *progress)
{
    return syscall4(SYS_INSTALL_PROGRESS, target, gpt, (long)progress,
                    sizeof(*progress));
}

/* Custom partition layout for SYS_INSTALL_CONFIG; sizes are in MiB. */
struct zos_install_config {
    unsigned long target;
    unsigned long gpt;
    struct zos_install_progress *progress;
    unsigned long progress_capacity;
    unsigned long esp_mib;
    unsigned long data_mib;
};

static inline long sys_install_config(struct zos_install_config *config)
{
    return syscall3(SYS_INSTALL_CONFIG, (long)config, 0, 0);
}

/* Mirrors enum console_color in kernel/include/console.h. */
enum user_console_color {
    USER_COLOR_BLACK = 0,
    USER_COLOR_BLUE,
    USER_COLOR_GREEN,
    USER_COLOR_CYAN,
    USER_COLOR_RED,
    USER_COLOR_MAGENTA,
    USER_COLOR_BROWN,
    USER_COLOR_LIGHT_GRAY,
    USER_COLOR_DARK_GRAY,
    USER_COLOR_LIGHT_BLUE,
    USER_COLOR_LIGHT_GREEN,
    USER_COLOR_LIGHT_CYAN,
    USER_COLOR_LIGHT_RED,
    USER_COLOR_LIGHT_MAGENTA,
    USER_COLOR_YELLOW,
    USER_COLOR_WHITE
};

/* Paint the text console (setup uses white on blue, like XP setup). */
static inline long sys_console_color(unsigned long fg, unsigned long bg)
{
    return syscall3(SYS_CONSOLE_COLOR, (long)fg, (long)bg, 0);
}

/* Clear the text console and home its cursor (the setup disc's fbcon). */
static inline long sys_console_clear(void)
{
    return syscall3(SYS_CONSOLE_CLEAR, 0, 0, 0);
}

/* Create a pseudo-terminal pair: fds = {master_read, slave_write,
 * slave_read, master_write}.  The child dup2()s the slave pair onto 0/1/2. */
static inline long sys_pty(int fds[4])
{
    return syscall3(SYS_PTY, (long)fds, 0, 0);
}

/* Reboot the machine (keyboard-controller reset with a triple-fault fallback). */
static inline void sys_reboot(void)
{
    syscall3(SYS_REBOOT, 0, 0, 0);
    for (;;)
        __asm__ volatile("hlt");
}

void u_puts(const char *text);
void u_putn(long value);
void u_puthex(u64 value);
u64 u_strlen(const char *text);
int u_strcmp(const char *a, const char *b);

int user_main(long *stack);

#endif
