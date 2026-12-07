/* Zhaoxu OS - Linux ABI syscall regression (118-146).
 *
 * Covers openat/getdents64/fstat on a real directory, readv/writev over a
 * pipe2 pair, ppoll timeouts, getcwd/chdir, the identity calls,
 * nanosleep/clock_getres, mremap with MREMAP_MAYMOVE, prctl names,
 * sigaltstack, the *at() family and wait4.
 */
#include "userlib.h"

#define O_RDONLY    0
#define O_WRONLY    1
#define O_CREAT     0x40
#define O_TRUNC     0x200
#define O_APPEND    0x400
#define O_DIRECTORY 0x10000
#define O_CLOEXEC   0x80000
#define O_NONBLOCK  0x800

#define MAP_PRIVATE   0x2
#define MAP_ANONYMOUS 0x20
#define MREMAP_MAYMOVE 1

#define PR_SET_NAME 15
#define PR_GET_NAME 16

#define SS_DISABLE 2

static int fail(const char *reason)
{
    u_puts("[labi] FAIL: ");
    u_puts(reason);
    u_puts("\n");
    return 1;
}

static int bytes_equal(const unsigned char *a, const unsigned char *b,
                       unsigned long length)
{
    for (unsigned long i = 0; i < length; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static int string_equal(const char *a, const char *b)
{
    return u_strcmp(a, b) == 0;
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

    /* getcwd / chdir */
    if (sys_getcwd(buffer, sizeof(buffer)) <= 0 || !string_equal(buffer, "/"))
        return fail("getcwd-root");
    if (sys_chdir("/data") != 0)
        return fail("chdir-data");
    if (sys_getcwd(buffer, sizeof(buffer)) <= 0 ||
        !string_equal(buffer, "/data"))
        return fail("getcwd-data");
    if (sys_chdir("/") != 0)
        return fail("chdir-root");
    if (sys_chdir("/no/such/dir") != -2)
        return fail("chdir-missing");
    u_puts("[labi] cwd PASS\n");

    /* identity and session calls */
    if (sys_getuid() != 0 || sys_geteuid() != 0 || sys_getgid() != 0 ||
        sys_getegid() != 0)
        return fail("identity");
    if (sys_getpgid(0) <= 0 || sys_setsid() <= 0)
        return fail("session");
    u_puts("[labi] identity PASS\n");

    /* openat + fstat on the test image itself */
    const char *self = "/data/LINUX_ABI_TEST.ZXE";
    long file = sys_openat(AT_FDCWD, self, O_RDONLY, 0);
    if (file < 3)
        return fail("openat-self");
    struct zos_stat stat;
    if (sys_fstat((int)file, &stat) != 0)
        return fail("fstat-self");
    if ((stat.mode & 0170000u) != 0100000u || stat.size <= 0)
        return fail("fstat-mode");
    if (sys_newfstatat(AT_FDCWD, self, &stat, 0) != 0 ||
        (stat.mode & 0170000u) != 0100000u)
        return fail("newfstatat");
    if (sys_newfstatat(AT_FDCWD, self, &stat, AT_EMPTY_PATH) != 0)
        return fail("fstatat-flags");
    if (sys_close((int)file) != 0)
        return fail("close-self");
    if (sys_openat(AT_FDCWD, "/no/such/file", O_RDONLY, 0) != -2)
        return fail("openat-missing");
    u_puts("[labi] openat PASS\n");

    /* Directory descriptor + getdents64 + dirfd-relative openat */
    long dir = sys_openat(AT_FDCWD, "/data", O_RDONLY | O_DIRECTORY, 0);
    if (dir < 3)
        return fail("openat-dir");
    char entries[1024];
    long used = sys_getdents64((int)dir, entries, sizeof(entries));
    if (used <= 0)
        return fail("getdents");
    int seen_self = 0;
    for (long offset = 0; offset < used;) {
        struct zos_linux_dirent64 *entry =
            (struct zos_linux_dirent64 *)(entries + offset);
        if (entry->record_length == 0)
            return fail("dirent-length");
        if (string_equal(entry->name, "LINUX_ABI_TEST.ZXE"))
            seen_self = 1;
        offset += entry->record_length;
    }
    if (!seen_self)
        return fail("dirent-self");
    long relative = sys_openat((int)dir, "LINUX_ABI_TEST.ZXE", O_RDONLY, 0);
    if (relative < 3)
        return fail("openat-relative");
    if (sys_close((int)relative) != 0 || sys_close((int)dir) != 0)
        return fail("close-dir");
    u_puts("[labi] getdents PASS\n");

    /* pipe2 + writev/readv + ppoll */
    int pipe_fds[2];
    if (sys_pipe2(pipe_fds, O_CLOEXEC | O_NONBLOCK) != 0)
        return fail("pipe2");
    struct pollfd poll_fds;
    poll_fds.fd = pipe_fds[0];
    poll_fds.events = POLLIN;
    poll_fds.revents = 0;
    struct zos_timespec timeout;
    timeout.seconds = 0;
    timeout.nanoseconds = 1000000;
    if (sys_ppoll(&poll_fds, 1, &timeout, 0, 8) != 0)
        return fail("ppoll-empty");

    char *part1 = "hello ";
    char *part2 = "linux-abi";
    struct zos_iovec output[2];
    output[0].base = (unsigned long)part1;
    output[0].length = 6;
    output[1].base = (unsigned long)part2;
    output[1].length = 9;
    if (sys_writev(pipe_fds[1], output, 2) != 15)
        return fail("writev");

    if (sys_ppoll(&poll_fds, 1, 0, 0, 8) != 1 ||
        !(poll_fds.revents & POLLIN))
        return fail("ppoll-ready");

    char input_a[4];
    char input_b[8];
    struct zos_iovec input[2];
    input[0].base = (unsigned long)input_a;
    input[0].length = sizeof(input_a);
    input[1].base = (unsigned long)input_b;
    input[1].length = sizeof(input_b);
    if (sys_readv(pipe_fds[0], input, 2) != 12)
        return fail("readv");
    if (!bytes_equal((unsigned char *)input_a, (unsigned char *)"hell", 4) ||
        !bytes_equal((unsigned char *)input_b, (unsigned char *)"o linux-", 8))
        return fail("readv-content");
    sys_close(pipe_fds[0]);
    sys_close(pipe_fds[1]);
    u_puts("[labi] vectors PASS\n");

    /* dup3 across the zfd range */
    if (sys_pipe2(pipe_fds, 0) != 0)
        return fail("pipe2-blocking");
    long duplicated = sys_dup3(pipe_fds[0], 90, O_CLOEXEC);
    if (duplicated != 90)
        return fail("dup3");
    if (sys_dup3(pipe_fds[0], pipe_fds[0], 0) != -22)
        return fail("dup3-same");
    sys_close(90);
    sys_close(pipe_fds[0]);
    sys_close(pipe_fds[1]);
    u_puts("[labi] dup3 PASS\n");

    /* sched_yield */
    if (sys_sched_yield() != 0)
        return fail("sched-yield");
    u_puts("[labi] yield PASS\n");

    /* nanosleep + clock_getres */
    struct zos_timespec nap;
    nap.seconds = 0;
    nap.nanoseconds = 5000000;
    if (sys_nanosleep(&nap, 0) != 0)
        return fail("nanosleep");
    struct zos_timespec resolution;
    if (sys_clock_getres(1, &resolution) != 0 ||
        (resolution.seconds == 0 && resolution.nanoseconds == 0))
        return fail("clock-getres");
    u_puts("[labi] time PASS\n");

    /* prctl names */
    char name[16];
    const char *wanted = "linux-abi";
    for (int i = 0; i < 16; i++)
        name[i] = 0;
    for (int i = 0; wanted[i] && i < 15; i++)
        name[i] = wanted[i];
    if (sys_prctl(PR_SET_NAME, (unsigned long)name, 0, 0, 0) != 0)
        return fail("prctl-set-name");
    char readback[16];
    if (sys_prctl(PR_GET_NAME, (unsigned long)readback, 0, 0, 0) != 0 ||
        !string_equal(readback, "linux-abi"))
        return fail("prctl-get-name");
    u_puts("[labi] prctl PASS\n");

    /* sigaltstack */
    static char altstack[4096];
    struct zos_stack stack_state;
    stack_state.sp = (unsigned long)altstack;
    stack_state.flags = 0;
    stack_state.pad = 0;
    stack_state.size = sizeof(altstack);
    if (sys_sigaltstack(&stack_state, 0) != 0)
        return fail("sigaltstack-set");
    struct zos_stack previous;
    if (sys_sigaltstack(0, &previous) != 0 ||
        previous.sp != (unsigned long)altstack ||
        previous.size != sizeof(altstack))
        return fail("sigaltstack-get");
    stack_state.flags = SS_DISABLE;
    stack_state.size = 0;
    if (sys_sigaltstack(&stack_state, 0) != 0)
        return fail("sigaltstack-disable");
    u_puts("[labi] altstack PASS\n");

    /* mremap: grow 3 pages to 6 and keep the contents */
    long mapped = map_anon(3 * 4096);
    if (mapped <= 0)
        return fail("map");
    unsigned char *bytes = (unsigned char *)mapped;
    bytes[0] = 0x11;
    bytes[4096 + 7] = 0x22;
    bytes[2 * 4096 + 15] = 0x33;
    long moved = sys_mremap((unsigned long)mapped, 3 * 4096, 6 * 4096,
                            MREMAP_MAYMOVE, 0);
    if (moved <= 0)
        return fail("mremap-grow");
    bytes = (unsigned char *)moved;
    if (bytes[0] != 0x11 || bytes[4096 + 7] != 0x22 ||
        bytes[2 * 4096 + 15] != 0x33)
        return fail("mremap-content");
    bytes[5 * 4096] = 0x44;
    if (bytes[5 * 4096] != 0x44)
        return fail("mremap-writable");
    if (sys_munmap((void *)moved, 6 * 4096) != 0)
        return fail("munmap");
    u_puts("[labi] mremap PASS\n");

    /* *at() family on a directory that exists nowhere in the initramfs */
    const char *first = "/abi_linux_test";
    const char *second = "/abi_linux_test2";
    if (sys_mkdirat(AT_FDCWD, first, 0755) != 0)
        return fail("mkdirat");
    if (sys_faccessat(AT_FDCWD, first, 0, 0) != 0)
        return fail("faccessat");
    if (sys_renameat(AT_FDCWD, first, AT_FDCWD, second) != 0)
        return fail("renameat");
    if (sys_newfstatat(AT_FDCWD, second, &stat, 0) != 0 ||
        (stat.mode & 0170000u) != 0040000u)
        return fail("fstatat-dir");
    if (sys_unlinkat(AT_FDCWD, second, AT_REMOVEDIR) != 0)
        return fail("unlinkat");
    if (sys_faccessat(AT_FDCWD, second, 0, 0) != -2)
        return fail("faccessat-gone");
    u_puts("[labi] at-family PASS\n");

    /* write-mode openat + write + O_APPEND */
    const char *file_path = "/abi_linux_file";
    long write_fd = sys_openat(AT_FDCWD, file_path,
                               O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (write_fd < 3)
        return fail("openat-create");
    if (sys_write((int)write_fd, "hello", 5) != 5)
        return fail("write");
    if (sys_close((int)write_fd) != 0)
        return fail("close-write");
    write_fd = sys_openat(AT_FDCWD, file_path, O_WRONLY | O_APPEND, 0);
    if (write_fd < 3)
        return fail("openat-append");
    if (sys_write((int)write_fd, "-abi", 4) != 4)
        return fail("append");
    sys_close((int)write_fd);

    long read_fd = sys_openat(AT_FDCWD, file_path, O_RDONLY, 0);
    if (read_fd < 3)
        return fail("openat-readback");
    char content[16];
    long got = sys_read((int)read_fd, content, sizeof(content));
    if (got != 9 || !bytes_equal((unsigned char *)content,
                                 (unsigned char *)"hello-abi", 9))
        return fail("readback");
    if (sys_fstat((int)read_fd, &stat) != 0 || stat.size != 9)
        return fail("readback-size");
    sys_close((int)read_fd);
    if (sys_unlinkat(AT_FDCWD, file_path, 0) != 0)
        return fail("unlink-file");
    u_puts("[labi] write PASS\n");

    /* wait4 */
    long child = sys_fork();
    if (child < 0)
        return fail("fork");
    if (child == 0) {
        syscall3(SYS_EXIT, 7, 0, 0);
        for (;;)
            ;
    }
    int status = -1;
    if (sys_wait4((int)child, &status, 0, 0) != child)
        return fail("wait4");
    if (status != 7)
        return fail("wait4-status");
    if (sys_wait4((int)child, &status, 0, 0) != -10)
        return fail("wait4-echild");
    u_puts("[labi] wait4 PASS\n");

    u_puts("[labi] LINUX_ABI_TEST exit 0\n");
    return 0;
}
