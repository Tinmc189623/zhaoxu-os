#ifndef ZHAOXU_ZHAOXULIB_H
#define ZHAOXU_ZHAOXULIB_H

/*
 * zhaoxulib - the native userland runtime library for Zhaoxu OS.
 *
 * The library is packed as a ZXE v1.1 shared image (soname libzhaoxu.zxe)
 * and imported by applications through the ZXE dynamic linker.  It keeps a
 * small, stable ABI over the int 0x80 surface so programs do not have to
 * hard-code syscall numbers.
 */

#define ZHAOXULIB_ABI_MAJOR 1
#define ZHAOXULIB_ABI_MINOR 1

/* Return the packed ABI version (major << 16 | minor). */
unsigned long zxlib_version(void);

/* One-time library initialisation; returns 0. */
int zxlib_init(void);

/* Console/file I/O. */
long zxlib_write(int descriptor, const void *buffer, unsigned long length);
long zxlib_read(int descriptor, void *buffer, unsigned long length);
long zxlib_open(const char *path, int flags);
int zxlib_close(int descriptor);
void zxlib_puts(const char *text);
void zxlib_putn(long value);

/* Anonymous memory. */
void *zxlib_map(unsigned long length);
int zxlib_unmap(void *address, unsigned long length);

/* Process control. */
long zxlib_spawn(const char *path, int argc, char *const *argv);
long zxlib_wait(long pid, int *status);

/* Monotonic milliseconds since boot. */
unsigned long zxlib_uptime_ms(void);

#endif
