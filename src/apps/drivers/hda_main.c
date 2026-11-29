/* Zhaoxu OS - Intel HDA audio driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int hda_init(void);

static int hda_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)hda_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "hda", 0, 0, hda_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
