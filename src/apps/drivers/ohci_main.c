/* Zhaoxu OS - OHCI USB 1.1 driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int ohci_init(void);

static int ohci_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)ohci_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "ohci", 0, 0, ohci_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
