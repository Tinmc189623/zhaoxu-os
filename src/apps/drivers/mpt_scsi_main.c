/* Zhaoxu OS - LSI Fusion-MPT driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int mpt_scsi_init(void);
extern int mpt_scsi_disk_count(void);
extern u64 mpt_scsi_disk_sectors(int disk);
extern int mpt_scsi_disk_port(int disk);
extern const char *mpt_scsi_disk_model(int disk);
extern int mpt_scsi_disk_read(int disk, u64 lba, u32 count, void *buffer);
extern int mpt_scsi_disk_write(int disk, u64 lba, u32 count,
                               const void *buffer);
extern int mpt_scsi_disk_flush(int disk);

static int mpt_start(struct dev_header *header)
{
    driver_pci_init(header);
    if (mpt_scsi_init() != 0)
        return 0;
    int count = mpt_scsi_disk_count();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, mpt_scsi_disk_port(disk),
                        mpt_scsi_disk_sectors(disk),
                        mpt_scsi_disk_model(disk));
    return count;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "mpt_scsi", DEV_CAP_BLOCK, 0, mpt_start, 0,
        mpt_scsi_disk_read, mpt_scsi_disk_write, mpt_scsi_disk_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
