/* Zhaoxu OS - virtio-scsi driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int virtio_scsi_init(void);
extern int virtio_scsi_disk_count(void);
extern u64 virtio_scsi_disk_sectors(int disk);
extern int virtio_scsi_disk_port(int disk);
extern const char *virtio_scsi_disk_model(int disk);
extern int virtio_scsi_disk_read(int disk, u64 lba, u32 count, void *buffer);
extern int virtio_scsi_disk_write(int disk, u64 lba, u32 count,
                                  const void *buffer);
extern int virtio_scsi_disk_flush(int disk);

static int vscsi_start(struct dev_header *header)
{
    driver_pci_init(header);
    if (virtio_scsi_init() != 0)
        return 0;
    int count = virtio_scsi_disk_count();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, virtio_scsi_disk_port(disk),
                        virtio_scsi_disk_sectors(disk),
                        virtio_scsi_disk_model(disk));
    return count;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "virtio_scsi", DEV_CAP_BLOCK, 0, vscsi_start, 0,
        virtio_scsi_disk_read, virtio_scsi_disk_write,
        virtio_scsi_disk_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
