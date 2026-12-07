/*
 * zhaoxulib - native userland runtime, packed as a ZXE v1.1 shared library.
 *
 * Every entry point is a thin, documented wrapper over the kernel's int 0x80
 * surface.  The library owns no state beyond its ABI version, so it can be
 * shared by every ZXE client the kernel loads.
 */
#include "zhaoxulib.h"

#define ZX_SYS_WRITE   1
#define ZX_SYS_READ    4
#define ZX_SYS_CLOSE   5
#define ZX_SYS_UPTIME  6
#define ZX_SYS_SPAWN   7
#define ZX_SYS_WAIT    8
#define ZX_SYS_MMAP    54
#define ZX_SYS_MUNMAP  55
#define ZX_SYS_OPENAT  118

#define ZX_AT_FDCWD (-100)
#define ZX_MAP_PRIVATE   0x2
#define ZX_MAP_ANONYMOUS 0x20
#define ZX_PROT_READ     0x1
#define ZX_PROT_WRITE    0x2

struct zx_mmap_args {
    unsigned long address;
    unsigned long length;
    unsigned long protection;
    unsigned long flags;
    long fd;
    unsigned long offset;
};

static long zx_syscall3(long number, long a, long b, long c)
{
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c)
                     : "rcx", "r11", "memory");
    return result;
}

static long zx_syscall4(long number, long a, long b, long c, long d)
{
    register long r10 __asm__("r10") = d;
    long result;
    __asm__ volatile("int $0x80"
                     : "=a"(result)
                     : "a"(number), "D"(a), "S"(b), "d"(c), "r"(r10)
                     : "rcx", "r11", "memory");
    return result;
}

static unsigned long zx_strlen(const char *text)
{
    unsigned long length = 0;
    if (!text)
        return 0;
    while (text[length])
        length++;
    return length;
}

__asm__(
    ".section .zxe.soname,\"\",@progbits\n"
    ".ascii \"\\\"libzhaoxu.zxe\\\"\"\n"
    ".previous\n");

__asm__(
    ".section .zxe.exports,\"\",@progbits\n"
    ".ascii \"["
    "{\\\"name\\\":\\\"zxlib_version\\\",\\\"symbol\\\":\\\"zxlib_version\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_init\\\",\\\"symbol\\\":\\\"zxlib_init\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_write\\\",\\\"symbol\\\":\\\"zxlib_write\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_read\\\",\\\"symbol\\\":\\\"zxlib_read\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_open\\\",\\\"symbol\\\":\\\"zxlib_open\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_close\\\",\\\"symbol\\\":\\\"zxlib_close\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_puts\\\",\\\"symbol\\\":\\\"zxlib_puts\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_putn\\\",\\\"symbol\\\":\\\"zxlib_putn\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_map\\\",\\\"symbol\\\":\\\"zxlib_map\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_unmap\\\",\\\"symbol\\\":\\\"zxlib_unmap\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_spawn\\\",\\\"symbol\\\":\\\"zxlib_spawn\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_wait\\\",\\\"symbol\\\":\\\"zxlib_wait\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"},"
    "{\\\"name\\\":\\\"zxlib_uptime_ms\\\",\\\"symbol\\\":\\\"zxlib_uptime_ms\\\",\\\"abi_major\\\":1,\\\"type\\\":\\\"function\\\"}"
    "]\"\n"
    ".previous\n");

__asm__(
    ".section .zxe.versions,\"\",@progbits\n"
    ".ascii \"["
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_version\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_init\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_write\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_read\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_open\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_close\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_puts\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_putn\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_map\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_unmap\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_spawn\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_wait\\\",\\\"minor\\\":1},"
    "{\\\"kind\\\":\\\"export\\\",\\\"symbol\\\":\\\"zxlib_uptime_ms\\\",\\\"minor\\\":1}"
    "]\"\n"
    ".previous\n");

unsigned long zxlib_version(void)
{
    return ((unsigned long)ZHAOXULIB_ABI_MAJOR << 16) |
           (unsigned long)ZHAOXULIB_ABI_MINOR;
}

int zxlib_init(void)
{
    return 0;
}

long zxlib_write(int descriptor, const void *buffer, unsigned long length)
{
    return zx_syscall3(ZX_SYS_WRITE, descriptor, (long)buffer, (long)length);
}

long zxlib_read(int descriptor, void *buffer, unsigned long length)
{
    return zx_syscall3(ZX_SYS_READ, descriptor, (long)buffer, (long)length);
}

long zxlib_open(const char *path, int flags)
{
    return zx_syscall4(ZX_SYS_OPENAT, ZX_AT_FDCWD, (long)path, flags, 0);
}

int zxlib_close(int descriptor)
{
    return (int)zx_syscall3(ZX_SYS_CLOSE, descriptor, 0, 0);
}

void zxlib_puts(const char *text)
{
    zxlib_write(1, text, zx_strlen(text));
}

void zxlib_putn(long value)
{
    char buffer[24];
    int at = (int)sizeof(buffer) - 1;
    unsigned long magnitude;
    int negative = value < 0;
    magnitude = negative ? (unsigned long)(-value) : (unsigned long)value;
    buffer[at] = 0;
    if (magnitude == 0)
        buffer[--at] = '0';
    while (magnitude) {
        buffer[--at] = (char)('0' + magnitude % 10);
        magnitude /= 10;
    }
    if (negative)
        buffer[--at] = '-';
    zxlib_write(1, buffer + at, (unsigned long)((int)sizeof(buffer) - 1 - at));
}

void *zxlib_map(unsigned long length)
{
    struct zx_mmap_args args;
    args.address = 0;
    args.length = length;
    args.protection = ZX_PROT_READ | ZX_PROT_WRITE;
    args.flags = ZX_MAP_PRIVATE | ZX_MAP_ANONYMOUS;
    args.fd = -1;
    args.offset = 0;
    long mapped = zx_syscall3(ZX_SYS_MMAP, (long)&args, 0, 0);
    return mapped < 0 ? (void *)0 : (void *)(unsigned long)mapped;
}

int zxlib_unmap(void *address, unsigned long length)
{
    return (int)zx_syscall3(ZX_SYS_MUNMAP, (long)address, (long)length, 0);
}

long zxlib_spawn(const char *path, int argc, char *const *argv)
{
    return zx_syscall3(ZX_SYS_SPAWN, (long)path, argc, (long)argv);
}

long zxlib_wait(long pid, int *status)
{
    return zx_syscall3(ZX_SYS_WAIT, pid, (long)status, 0);
}

unsigned long zxlib_uptime_ms(void)
{
    return (unsigned long)zx_syscall3(ZX_SYS_UPTIME, 0, 0, 0);
}
