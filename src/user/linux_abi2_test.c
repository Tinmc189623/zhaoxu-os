/* Zhaoxu OS - Linux ABI second batch regression (148-187).
 *
 * Covers statx, utimensat, fchmod, positional I/O on VFS files and memfds,
 * sendfile into a pipe, file-system statistics, affinity, epoll_pwait,
 * real-time signal waits, openat2, umask, fchdir, mmap residency, the
 * scheduler/nice queries, clock_nanosleep and sysinfo.
 */
#include "userlib.h"

#define O_RDONLY    0
#define O_DIRECTORY 0x10000
#define AT_FDCWD (-100)
#define UTIME_OMIT 0x3ffffffe
#define STATX_TYPE 0x0001u

#define MAP_PRIVATE   0x2
#define MAP_ANONYMOUS 0x20

static int fail(const char *reason)
{
    u_puts("[labi2] FAIL: ");
    u_puts(reason);
    u_puts("\n");
    return 1;
}

static long map_anon(unsigned long length)
{
    struct zos_mmap_args args;
    args.address = 0;
    args.length = length;
    args.protection = 1 | 2;
    args.flags = MAP_PRIVATE | MAP_ANONYMOUS;
    args.fd = -1;
    args.offset = 0;
    return sys_mmap(&args);
}

int user_main(long *stack)
{
    (void)stack;
    char buffer[256];

    /* statx on a directory. */
    struct zos_statx stx;
    for (unsigned long i = 0; i < sizeof(stx); i++)
        ((unsigned char *)&stx)[i] = 0;
    if (sys_statx(AT_FDCWD, "/data", 0, 0, &stx) != 0)
        return fail("statx-data");
    if (!(stx.mask & STATX_TYPE) || (stx.mode & 0170000) != 0040000)
        return fail("statx-mode");
    u_puts("[labi2] statx PASS\n");

    /* openat2 and positional I/O over a real file. */
    struct zos_open_how how;
    how.flags = O_RDONLY;
    how.mode = 0;
    how.resolve = 0;
    long fd = sys_openat2(AT_FDCWD, "/data/INFO_TEST.ZXE", &how, sizeof(how));
    if (fd < 3)
        return fail("openat2");
    char head[16];
    if (sys_pread64((int)fd, head, sizeof(head), 0) <= 0)
        return fail("pread64");
    u_puts("[labi2] openat2/pread64 PASS\n");

    struct zos_statfs fs;
    if (sys_fstatfs((int)fd, &fs) != 0 || fs.blocks == 0 || fs.block_size != 4096)
        return fail("fstatfs");
    if (sys_fsync((int)fd) != 0 || sys_fdatasync((int)fd) != 0)
        return fail("fsync");
    if (sys_fchmod((int)fd, 0644) != 0)
        return fail("fchmod");
    u_puts("[labi2] fstatfs/fsync/fchmod PASS\n");

    /* sendfile from the file into a pipe. */
    int pipe_fds[2];
    if (sys_pipe2(pipe_fds, 0) != 0)
        return fail("pipe2");
    unsigned long offset = 0;
    long sent = sys_sendfile(pipe_fds[1], (int)fd, &offset, 32);
    if (sent != 32 || offset != 32)
        return fail("sendfile");
    if (sys_read(pipe_fds[0], buffer, 32) != 32)
        return fail("sendfile-read");
    u_puts("[labi2] sendfile PASS\n");
    sys_close(pipe_fds[0]);
    sys_close(pipe_fds[1]);

    /* fchdir through a directory descriptor. */
    long dir_fd = sys_openat(AT_FDCWD, "/", O_RDONLY | O_DIRECTORY, 0);
    if (dir_fd < 3)
        return fail("open-root");
    if (sys_fchdir((int)dir_fd) != 0)
        return fail("fchdir");
    if (sys_getcwd(buffer, sizeof(buffer)) <= 0 || buffer[0] != '/' ||
        buffer[1] != 0)
        return fail("fchdir-cwd");
    sys_close((int)dir_fd);
    u_puts("[labi2] fchdir PASS\n");

    /* utimensat with UTIME_OMIT is a validated no-op. */
    struct zos_timespec times[2];
    times[0].seconds = 0;
    times[0].nanoseconds = UTIME_OMIT;
    times[1].seconds = 0;
    times[1].nanoseconds = UTIME_OMIT;
    if (sys_utimensat(AT_FDCWD, "/data", times, 0) != 0)
        return fail("utimensat");

    /* readlinkat reports EINVAL on a non-symlink; symlinkat is ENOSYS on
     * the transitional VFS. */
    if (sys_readlinkat(AT_FDCWD, "/data", buffer, sizeof(buffer)) != -22)
        return fail("readlinkat");
    if (sys_symlinkat("/data", AT_FDCWD, "/link") != -38)
        return fail("symlinkat");
    u_puts("[labi2] utimensat/readlinkat PASS\n");

    /* memfd positional I/O and fallocate. */
    long memfd = sys_memfd_create("labi2", 0);
    if (memfd < 0)
        return fail("memfd");
    if (sys_pwrite64((int)memfd, "abcdef", 6, 0) != 6)
        return fail("pwrite64");
    char back[8];
    if (sys_pread64((int)memfd, back, 6, 0) != 6)
        return fail("memfd-pread64");
    for (int i = 0; i < 6; i++)
        if (back[i] != "abcdef"[i])
            return fail("memfd-content");
    if (sys_fallocate((int)memfd, 0, 0, 4096) != 0)
        return fail("fallocate");
    struct zos_stat size_stat;
    if (sys_fstat((int)memfd, &size_stat) != 0 || size_stat.size < 4096)
        return fail("fallocate-size");
    sys_close((int)memfd);
    u_puts("[labi2] memfd pread/pwrite/fallocate PASS\n");

    /* epoll_pwait with a zero timeout drains nothing. */
    long epfd = sys_epoll_create1(0);
    if (epfd < 0)
        return fail("epoll-create");
    struct zos_epoll_event events[2];
    if (sys_epoll_pwait((int)epfd, events, 2, 0, 0, 0) != 0)
        return fail("epoll-pwait");
    sys_close((int)epfd);
    u_puts("[labi2] epoll_pwait PASS\n");

    /* Real-time signal state and the nice/scheduler queries. */
    unsigned long pending = ~0ul;
    if (sys_rt_sigpending(&pending, sizeof(pending)) != 0 || pending != 0)
        return fail("rt-sigpending");
    int priority = -1;
    if (sys_sched_getparam(0, &priority) != 0 || priority != 0)
        return fail("sched-param");
    if (sys_sched_getscheduler(0) != 0)
        return fail("sched-scheduler");
    if (sys_getpriority(0, 0) != 0 || sys_setpriority(0, 0, 5) != 0)
        return fail("priority");
    u_puts("[labi2] rt_sigpending/scheduler PASS\n");

    /* Affinity mask, umask, time of day, times, getcpu, sysinfo. */
    unsigned long mask = 0;
    if (sys_sched_getaffinity(0, sizeof(mask), &mask) != (long)sizeof(mask) ||
        mask == 0)
        return fail("affinity");
    long old_mask = sys_umask(022);
    if (old_mask != 0 || sys_umask(0) != 022)
        return fail("umask");
    struct zos_timeval tv;
    if (sys_gettimeofday(&tv, 0) != 0 || tv.seconds <= 0)
        return fail("gettimeofday");
    struct zos_tms tms;
    if (sys_times(&tms) < 0)
        return fail("times");
    unsigned int cpu = ~0u, node = ~0u;
    if (sys_getcpu(&cpu, &node, 0) != 0 || cpu != 0 || node != 0)
        return fail("getcpu");
    struct zos_sysinfo info;
    if (sys_sysinfo(&info) != 0 || info.totalram == 0)
        return fail("sysinfo");
    u_puts("[labi2] affinity/umask/time/sysinfo PASS\n");

    /* Anonymous residency and memory hints. */
    long page = map_anon(4096);
    if (page < 0)
        return fail("mmap");
    unsigned char resident = 0;
    if (sys_mincore((unsigned long)page, 4096, &resident) != 0 ||
        !(resident & 1))
        return fail("mincore");
    if (sys_msync((unsigned long)page, 4096, 4) != 0)
        return fail("msync");
    if (sys_mlock((void *)(unsigned long)page, 4096) != 0 ||
        sys_munlock((void *)(unsigned long)page, 4096) != 0)
        return fail("mlock");
    u_puts("[labi2] mincore/msync/mlock PASS\n");

    /* clock_nanosleep relative and absolute. */
    struct zos_timespec nap;
    nap.seconds = 0;
    nap.nanoseconds = 1000000;
    if (sys_clock_nanosleep(CLOCK_MONOTONIC, 0, &nap, 0) != 0)
        return fail("clock-nanosleep");
    if (sys_clock_nanosleep(CLOCK_MONOTONIC, 1, &nap, 0) != 0)
        return fail("clock-abstime");
    u_puts("[labi2] clock_nanosleep PASS\n");

    sys_close((int)fd);
    u_puts("[labi2] STATX, SENDFILE, PREAD, AFFINITY, SYSINFO PASS\n");
    return 0;
}
