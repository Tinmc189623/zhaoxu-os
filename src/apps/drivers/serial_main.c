/* Zhaoxu OS - 16550 serial driver bundle entry; it also drains the shared
 * kernel log page (one driver per .udrv, rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern void serial_init(u32 baud);
extern int serial_getc(void);

static int serial_start(struct dev_header *header)
{
    (void)header;
    serial_init(115200);
    return 0;
}

static void serial_poll(struct dev_header *header)
{
    (void)header;
    for (int i = 0; i < 32; i++) {
        int c = serial_getc();
        if (c < 0)
            break;
        if (c == 13)
            c = 10;
        driver_push_key((char)c);
    }
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "serial", DEV_CAP_INPUT | DEV_CAP_LOG, 1, serial_start, serial_poll,
        0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
