/* Zhaoxu OS - PCH SPI driver bundle entry (one driver per .udrv). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int spi_pch_init(void);

static int spi_start(struct dev_header *header)
{
    driver_pci_init(header);
    (void)spi_pch_init();
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "spi", 0, 0, spi_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
