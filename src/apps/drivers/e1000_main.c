/* Zhaoxu OS - Intel e1000 network driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int e1000_init(void);

static int e1000_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)e1000_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "e1000", 0, 0, e1000_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
