/* Zhaoxu OS - USB mass-storage driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int usb_msc_init(void);
extern u64 usb_msc_disk_sectors(int disk);
extern int usb_msc_disk_port(int disk);
extern const char *usb_msc_disk_model(int disk);
extern int usb_msc_disk_read(int disk, u64 lba, u32 count, void *buffer);
extern int usb_msc_disk_write(int disk, u64 lba, u32 count,
                              const void *buffer);
extern int usb_msc_disk_flush(int disk);

static int usb_msc_start(struct dev_header *header)
{
    driver_pci_init(header);
    int count = usb_msc_init();
    if (count < 0)
        count = 0;
    if (count > 16)
        count = 16;
    for (int disk = 0; disk < count; disk++)
        driver_set_disk(header, disk, usb_msc_disk_port(disk),
                        usb_msc_disk_sectors(disk),
                        usb_msc_disk_model(disk));
    return count;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "usb_msc", DEV_CAP_BLOCK, 0, usb_msc_start, 0,
        usb_msc_disk_read, usb_msc_disk_write, usb_msc_disk_flush, 0
    };
    return driver_runtime_main(stack, &ops);
}
