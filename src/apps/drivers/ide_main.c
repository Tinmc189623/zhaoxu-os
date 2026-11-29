/* Zhaoxu OS - IDE/ATA driver bundle entry (one driver per .udrv, rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int ide_init(void);
extern int ide_drive_count(void);
extern int ide_drive_atapi(int drive);
extern u64 ide_drive_sectors(int drive);
extern int ide_drive_bus(int drive);
extern const char *ide_drive_model(int drive);
extern int ide_drive_read(int drive, u64 lba, u32 count, void *buffer);
extern int ide_drive_write(int drive, u64 lba, u32 count, const void *buffer);
extern int ide_drive_flush(int drive);

static int g_drives[16];

static int ide_start(struct dev_header *header)
{
    driver_pci_init(header);
    int total = ide_init();
    if (total < 0)
        total = 0;
    int count = 0;
    for (int drive = 0; drive < total && count < 16; drive++) {
        /* ATAPI is a packet device; this bundle exposes ATA disks only. */
        if (ide_drive_atapi(drive))
            continue;
        g_drives[count] = drive;
        driver_set_disk(header, count, ide_drive_bus(drive),
                        ide_drive_sectors(drive), ide_drive_model(drive));
        count++;
    }
    return count;
}

static int ide_read(int disk, u64 lba, u32 count, void *buffer)
{
    return ide_drive_read(g_drives[disk], lba, count, buffer);
}

static int ide_write(int disk, u64 lba, u32 count, const void *buffer)
{
    return ide_drive_write(g_drives[disk], lba, count, buffer);
}

static int ide_flush(int disk)
{
    return ide_drive_flush(g_drives[disk]);
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "ide", DEV_CAP_BLOCK, 0, ide_start, 0,
        ide_read, ide_write, ide_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
