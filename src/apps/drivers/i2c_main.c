/* Zhaoxu OS - DesignWare I2C driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int i2c_dw_init(void);

static int i2c_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)i2c_dw_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "i2c", 0, 0, i2c_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
