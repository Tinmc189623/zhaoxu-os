#ifndef ZHAOXU_KEXT_H
#define ZHAOXU_KEXT_H

/*
 * Zhaoxu OS - OS_5P kernel extension (kext) loader ABI, rule 50.
 *
 * A kext is a bundle with a manifest and a statically linked ELF64 payload.
 * The payload is linked at one fixed slot inside the kext window, so loading
 * maps its PT_LOAD segments at their link addresses and needs no runtime
 * relocation.  Payload code never links against core symbols: every core
 * entry point arrives through struct kext_env, which carries the versioned
 * core service table and the IO/287 ops table.  A kext registers its driver
 * families through env->io287->register_driver().
 *
 * The window sits between the kernel stack window (ends 0xffffffff87f00000)
 * and the kernel heap (starts 0xffffffff90000000): eight 16 MiB slots.
 */

#include <personality/freebsd/core_abi.h>
#include <types.h>

#define KEXT_ABI_VERSION 1
#define KEXT_BASE 0xFFFFFFFF88000000ULL
#define KEXT_SLOT_STRIDE (16ULL * 1024ULL * 1024ULL)
#define KEXT_MAX_SLOTS 8
#define KEXT_ENV_MAGIC 0x4B58454EULL /* "KXN\0" little endian */
#define KEXT_NAME_MAX 32
#define KEXT_MANIFEST_MAX 1024
#define KEXT_PAYLOAD_MAX (4ULL * 1024ULL * 1024ULL)

/* The only surface a kext may use.  `log` writes one line to the kernel log
 * ring; `io287` is the same versioned table the FreeBSD personality binds. */
struct kext_env {
    u64 magic;
    u32 abi_version;
    u32 slot;
    /* NULL in a standalone KERNEL.ELF (FREEBSD_PERSONALITY=0); the combined
     * OS_5P image fills it from freebsd_core_services(). */
    const struct zx_core_services *core;
    const struct zx_io287_ops *io287;
    void (*log)(const char *text);
    void (*set_shutdown)(void (*fn)(void));
    /* Records the driver against this slot so unload can retire it.  Kexts
     * use this instead of calling io287->register_driver directly. */
    int (*register_driver)(const void *driver);
    u64 reserved[1];
};

typedef int (*kext_entry_fn)(struct kext_env *env);

/* Validate the window and reset the slot table.  Safe to call once. */
int kext_init(void);
/* Load <bundle>/manifest and <bundle>/payload into the declared slot.
 * Returns the slot number or a negative errno-style value. */
int kext_load(const char *bundle_path, int slot);
/* Load every bundle directory under /lib/kext.  Rule 62 keeps kernel
 * extensions out of /boot, which carries only boot assets. */
int kext_load_all(void);
/* Run the kext's shutdown hook, retire every driver it registered, then
 * unmap and free its image. */
int kext_unload(int slot);
int kext_count(void);
/* Boot-time proof: load /lib/kext/selftest.kext, verify its driver matched a
 * PCI node, then report.  Returns 0 on PASS. */
int kext_selftest(void);

#endif
