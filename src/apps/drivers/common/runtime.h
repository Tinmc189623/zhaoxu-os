#ifndef ZHAOXU_DRIVER_RUNTIME_H
#define ZHAOXU_DRIVER_RUNTIME_H

/*
 * Shared runtime for one-driver .udrv bundles (rule 60).
 *
 * Each bundle links this file plus its own driver source and exposes exactly
 * one struct driver_ops.  The runtime owns the channel protocol: it parses
 * the header page the kernel passes in argv[0], publishes the driver's disk
 * table, answers block/RTC requests and drives the optional poll hook.
 */

#include <dev.h>
#include <rtc.h>
#include <types.h>

struct driver_ops {
    const char *name;
    u32 caps;
    int drain_log;   /* only serial.udrv drains the shared log page */
    int (*init)(struct dev_header *header);
    void (*poll)(struct dev_header *header);
    int (*read)(int disk, u64 lba, u32 count, void *buffer);
    int (*write)(int disk, u64 lba, u32 count, const void *buffer);
    int (*flush)(int disk);
    int (*rtc)(struct rtc_time *time);
};

int driver_runtime_main(long *stack, const struct driver_ops *ops);
/* Fill one disk row; driver init calls this before returning its count. */
void driver_set_disk(struct dev_header *header, int index, int port,
                     u64 sectors, const char *model);
void driver_push_key(char c);
void driver_set_mouse(int x, int y, u32 buttons, int ready);
/* Bring up ACPI MCFG ECAM in this driver process before any config access.
 * Does not enumerate (IO/287 in the kernel already owns the tree). */
void driver_pci_init(struct dev_header *header);

#endif
