/* Zhaoxu OS - AHCI driver bundle entry (one driver per .udrv, rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int ahci_init(void);
extern int ahci_disk_count(void);
extern u64 ahci_disk_sectors(int disk);
extern int ahci_disk_port(int disk);
extern const char *ahci_disk_model(int disk);
extern int ahci_disk_read(int disk, u64 lba, u32 count, void *buffer);
extern int ahci_disk_write(int disk, u64 lba, u32 count, const void *buffer);
extern int ahci_disk_flush(int disk);

static int ahci_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)ahci_init();
    int count = ahci_disk_count();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, ahci_disk_port(disk),
                        ahci_disk_sectors(disk), ahci_disk_model(disk));
    return count;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "ahci", DEV_CAP_BLOCK, 0, ahci_start, 0,
        ahci_disk_read, ahci_disk_write, ahci_disk_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
