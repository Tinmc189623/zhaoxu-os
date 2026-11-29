/* Zhaoxu OS - EHCI USB 2.0 driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int ehci_init(void);

static int ehci_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)ehci_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "ehci", 0, 0, ehci_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
