#ifndef ZHAOXU_CORE_ABI_H
#define ZHAOXU_CORE_ABI_H

/*
 * Shared ABI between the Yuanshuo core and the FreeBSD kernel build (M2).
 *
 * This header is compiled on both sides: the core includes it with its own
 * types.h, and the FreeBSD build includes it with _KERNEL defined.  Nothing
 * from either kernel's private headers leaks across the boundary; the table
 * below is the whole contract.
 */

#if defined(_KERNEL) && !defined(ZHAOXU_KERNEL)
#include <sys/types.h>
typedef uint8_t zx_u8;
typedef uint32_t zx_u32;
typedef uint64_t zx_u64;
#else
#include <types.h>
typedef u8 zx_u8;
typedef u32 zx_u32;
typedef u64 zx_u64;
#endif

#define ZX_CORE_SERVICES_VERSION 8
#define ZX_IDENTITY_LIMIT (64ULL * 1024ULL * 1024ULL * 1024ULL)
#define ZX_IO287_NONE 0xFFFFFFFFu
#define ZX_IO287_MAX_BARS 6

typedef int (*zx_trap_fn)(void *frame, void *ctx);
typedef void (*zx_timer_fn)(void *ctx);
typedef void (*zx_task_fn)(void *arg);

typedef void (*zx_list_fn)(const char *name, zx_u64 size, int is_dir,
                           void *context);

/* Rule 51: VFS belongs to the BSD layer.  The personality registers this
 * provider once its vnode layer is up; until then the core provider serves
 * the live root. */
struct zx_vfs_provider {
    const char *name;
    int (*list)(const char *path, zx_list_fn callback, void *context);
    int (*stat)(const char *path, int *is_dir, zx_u64 *size);
    int (*read_at)(const char *path, zx_u64 offset, zx_u8 *dst, zx_u64 cap,
                   zx_u64 *read_out);
    int (*write_file)(const char *path, const zx_u8 *data, zx_u64 size);
    int (*unlink)(const char *path);
    int (*mkdir)(const char *path);
    int (*rmdir)(const char *path);
    int (*rename)(const char *from, const char *to);
};

/* IO/287 device view for the BSD personality.  Rule 51 keeps hardware
 * ownership in IO/287; the personality reads this table to create newbus
 * children (BARs, IRQ, IDs) instead of probing PCI itself. */
struct zx_io287_resource {
    zx_u64 base;
    zx_u64 size;
    zx_u32 flags;
    zx_u32 reserved;
};

struct zx_io287_info {
    zx_u32 id;
    zx_u32 parent;
    zx_u32 bus_kind;
    zx_u32 class_id;
    zx_u32 state;
    zx_u32 vendor;
    zx_u32 device;
    zx_u32 class_code;
    zx_u32 revision;
    zx_u32 prog_if;
    zx_u32 subsystem_vendor;
    zx_u32 subsystem_device;
    zx_u32 bar_count;
    zx_u32 irq_line;
    zx_u32 irq_pin;
    zx_u32 msi;
    zx_u32 msix;
    char name[32];
    char compatible[48];
    struct zx_io287_resource bars[ZX_IO287_MAX_BARS];
};

/* A BSD-side driver attaches to IO/287 nodes through these callbacks; the
 * framework matches the client's class filter and calls start()/stop() with
 * the node id.  This is the IOKit provider/client shape without newbus. */
typedef int (*zx_io287_start_fn)(zx_u32 id, void *context);
typedef void (*zx_io287_stop_fn)(zx_u32 id, void *context);

struct zx_io287_ops {
    zx_u32 (*count)(void);
    int (*info)(zx_u32 index, struct zx_io287_info *out);
    int (*get_u64)(zx_u32 index, const char *name, zx_u64 *value);
    int (*get_text)(zx_u32 index, const char *name, char *out,
                    zx_u32 capacity);
    zx_u32 (*find_service)(const char *service);
    zx_u32 (*first_of_class)(zx_u32 class_id);
    int (*set_power_state)(zx_u32 index, zx_u32 state);
    /* Register a personality-side driver for one class family (0 = any). */
    int (*register_client)(const char *name, zx_u32 class_id,
                           zx_io287_start_fn start, zx_io287_stop_fn stop,
                           void *context);
    /* Run matching now; returns the number of devices started. */
    int (*probe)(void);

    /* v7: IOKit-style client lifetime and registry traversal.  Plane 0 is
     * the device tree, plane 1 the started-service view. */
    int (*open)(zx_u32 index, zx_u32 type);
    int (*close)(zx_u32 index, zx_u32 type);
    zx_u32 (*wait_for_service)(const char *service, zx_u32 timeout_ms);
    zx_u32 (*plane_root)(zx_u32 plane);
    zx_u32 (*first_child)(zx_u32 index, zx_u32 plane);
    zx_u32 (*next_sibling)(zx_u32 index, zx_u32 plane);
    zx_u32 (*parent)(zx_u32 index);
    zx_u32 (*open_count)(zx_u32 index);

    /* v8: kext driver registration.  The argument is a const struct
     * io287_driver * from io287.h; it is opaque here so this header stays
     * free of the C++ framework's private tree.  Force unregistration stops
     * every device the driver owns before retiring it, which is what an
     * unloaded kext needs. */
    int (*register_driver)(const void *driver);
    int (*unregister_driver)(const void *driver, zx_u32 force);
};

struct zx_core_services {
    zx_u32 version;
    zx_u32 page_size;
    zx_u64 kernel_va_base;   /* first kernel virtual address */
    zx_u64 kernel_va_end;    /* end of the kernel image window */
    zx_u64 identity_limit;   /* physical memory reachable at its own address */

    /* Output for the personality's cn(4) backend. */
    void (*console_write)(const char *text, zx_u32 length);

    /* The VM window the core grants the personality. */
    zx_u64 (*vm_base)(void);
    zx_u32 (*vm_pages)(void);
    int (*vm_map)(zx_u32 index, zx_u64 flags);
    int (*vm_unmap)(zx_u32 index);
    int (*vm_phys)(zx_u32 index, zx_u64 *physical);

    /* Scheduling, traps, timers, IPC: the M1 personality API. */
    void *(*task_create)(const char *name, zx_task_fn entry, void *arg);
    int (*trap_register)(zx_u8 vector, zx_trap_fn fn, void *ctx);
    int (*timer_register)(zx_u32 period_ticks, zx_timer_fn fn, void *ctx);
    zx_u64 (*ipc_create)(zx_u64 *peer);
    int (*ipc_send)(zx_u64 endpoint, zx_u64 type, const void *data,
                    zx_u32 length);
    int (*ipc_recv)(zx_u64 endpoint, zx_u64 *type, void *data,
                    zx_u32 capacity, zx_u32 timeout_ms);

    /* BSD VFS takeover (rule 51).  Passing NULL hands the path operations
     * back to the core provider. */
    int (*vfs_register)(const struct zx_vfs_provider *provider);

    /* IO/287 device tree: the personality's newbus bridge enumerates these
     * nodes and never touches PCI configuration space itself. */
    const struct zx_io287_ops *io287;

    /* Non-zero when the cmdline asked for the full FreeBSD mi_startup()
     * (bsd=full).  Without it the port runs the IO/287 device bridge and
     * hands the CPU back so the core desktop can start; the FreeBSD VM is
     * still the remaining machine-port gate. */
    zx_u32 bsd_full;
    zx_u32 reserved1;
};

#endif
