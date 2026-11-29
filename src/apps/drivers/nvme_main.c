/* Zhaoxu OS - NVMe driver bundle entry (one driver per .udrv, rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int nvme_init(void);
extern int nvme_disk_count(void);
extern u64 nvme_disk_sectors(void);
extern const char *nvme_disk_model(void);
extern int nvme_disk_read(u64 lba, u32 count, void *buffer);
extern int nvme_disk_write(u64 lba, u32 count, const void *buffer);
extern int nvme_disk_flush(void);

static int nvme_start(struct dev_header *header)
{
    driver_pci_init(header);
    if (nvme_init() != 0)
        return 0;
    int count = nvme_disk_count();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, disk, nvme_disk_sectors(),
                        nvme_disk_model());
    return count;
}

static int nvme_read(int disk, u64 lba, u32 count, void *buffer)
{
    (void)disk;
    return nvme_disk_read(lba, count, buffer);
}

static int nvme_write(int disk, u64 lba, u32 count, const void *buffer)
{
    (void)disk;
    return nvme_disk_write(lba, count, buffer);
}

static int nvme_flush(int disk)
{
    (void)disk;
    return nvme_disk_flush();
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "nvme", DEV_CAP_BLOCK, 0, nvme_start, 0,
        nvme_read, nvme_write, nvme_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
