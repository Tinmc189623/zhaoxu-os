/*
 * zhaoxulib client: imports the native runtime library as a ZXE v1.1
 * dependency and exercises the version, I/O, memory and process surface.
 */
#include "userlib.h"

__asm__(
    ".section .zxe.deps,\"\",@progbits\n"
    ".ascii \"[{\\\"name\\\":\\\"libzhaoxu.zxe\\\",\\\"abi_major\\\":1}]\"\n"
    ".previous\n");

#define ZX_IMPORT(name) \
    "{\\\"dependency_index\\\":0,\\\"name\\\":\\\"" name "\\\"," \
    "\\\"abi_major\\\":1}"

__asm__(
    ".section .zxe.imports,\"\",@progbits\n"
    ".ascii \"["
    ZX_IMPORT("zxlib_version") ","
    ZX_IMPORT("zxlib_init") ","
    ZX_IMPORT("zxlib_write") ","
    ZX_IMPORT("zxlib_read") ","
    ZX_IMPORT("zxlib_open") ","
    ZX_IMPORT("zxlib_close") ","
    ZX_IMPORT("zxlib_puts") ","
    ZX_IMPORT("zxlib_putn") ","
    ZX_IMPORT("zxlib_map") ","
    ZX_IMPORT("zxlib_unmap") ","
    ZX_IMPORT("zxlib_uptime_ms")
    "]\"\n"
    ".previous\n");

#define ZX_VER(name) \
    "{\\\"kind\\\":\\\"import\\\",\\\"symbol\\\":\\\"" name "\\\",\\\"minor\\\":1}"

__asm__(
    ".section .zxe.versions,\"\",@progbits\n"
    ".ascii \"["
    ZX_VER("zxlib_version") ","
    ZX_VER("zxlib_init") ","
    ZX_VER("zxlib_write") ","
    ZX_VER("zxlib_read") ","
    ZX_VER("zxlib_open") ","
    ZX_VER("zxlib_close") ","
    ZX_VER("zxlib_puts") ","
    ZX_VER("zxlib_putn") ","
    ZX_VER("zxlib_map") ","
    ZX_VER("zxlib_unmap") ","
    ZX_VER("zxlib_uptime_ms")
    "]\"\n"
    ".previous\n");

/* Resolved by the kernel from libzhaoxu.zxe. */
extern unsigned long zxlib_version(void);
extern int zxlib_init(void);
extern long zxlib_write(int descriptor, const void *buffer,
                        unsigned long length);
extern long zxlib_read(int descriptor, void *buffer, unsigned long length);
extern long zxlib_open(const char *path, int flags);
extern int zxlib_close(int descriptor);
extern void zxlib_puts(const char *text);
extern void zxlib_putn(long value);
extern void *zxlib_map(unsigned long length);
extern int zxlib_unmap(void *address, unsigned long length);
extern unsigned long zxlib_uptime_ms(void);

int user_main(long *stack)
{
    (void)stack;
    u_puts("[zhaoxulib] entered\n");
    zxlib_init();
    if (zxlib_version() != 0x00010001UL) {
        zxlib_puts("[zhaoxulib] FAIL: version\n");
        return 1;
    }
    zxlib_puts("[zhaoxulib] version 1.1 OK\n");

    char *page = (char *)zxlib_map(4096);
    if (!page) {
        zxlib_puts("[zhaoxulib] FAIL: map\n");
        return 2;
    }
    page[0] = 'Z';
    if (page[0] != 'Z' || zxlib_unmap(page, 4096) != 0) {
        zxlib_puts("[zhaoxulib] FAIL: memory\n");
        return 3;
    }
    zxlib_puts("[zhaoxulib] map/unmap OK\n");

    long fd = zxlib_open("/etc/version", 0);
    if (fd >= 0) {
        char buffer[64];
        long got = zxlib_read((int)fd, buffer, sizeof(buffer) - 1);
        zxlib_close((int)fd);
        if (got > 0)
            zxlib_puts("[zhaoxulib] file read OK\n");
    }

    zxlib_puts("[zhaoxulib] uptime ms ");
    zxlib_putn((long)zxlib_uptime_ms());
    zxlib_puts("\n[zhaoxulib] DEMO PASS\n");
    return 0;
}
