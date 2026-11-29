/* Zhaoxu OS - SDHCI driver bundle entry (one driver per .udrv, rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int sdhci_init(void);
extern int sdhci_disk_count(void);
extern u64 sdhci_disk_sectors(void);
extern const char *sdhci_disk_model(void);
extern int sdhci_disk_read(u64 lba, u32 count, void *buffer);
extern int sdhci_disk_write(u64 lba, u32 count, const void *buffer);
extern int sdhci_disk_flush(void);

static int sdhci_start(struct dev_header *header)
{
    driver_pci_init(header);
    if (sdhci_init() != 0)
        return 0;
    int count = sdhci_disk_count();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, disk, sdhci_disk_sectors(),
                        sdhci_disk_model());
    return count;
}

static int sdhci_read(int disk, u64 lba, u32 count, void *buffer)
{
    (void)disk;
    return sdhci_disk_read(lba, count, buffer);
}

static int sdhci_write(int disk, u64 lba, u32 count, const void *buffer)
{
    (void)disk;
    return sdhci_disk_write(lba, count, buffer);
}

static int sdhci_flush(int disk)
{
    (void)disk;
    return sdhci_disk_flush();
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "sdhci", DEV_CAP_BLOCK, 0, sdhci_start, 0,
        sdhci_read, sdhci_write, sdhci_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
