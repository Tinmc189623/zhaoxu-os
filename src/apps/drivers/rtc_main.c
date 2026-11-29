/* Zhaoxu OS - CMOS RTC driver bundle entry (one driver per .udrv, rule 60). */
#include <dev.h>
#include <rtc.h>
#include <types.h>

#include "common/runtime.h"

static int rtc_start(struct dev_header *header)
{
    (void)header;
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "rtc", DEV_CAP_RTC, 0, rtc_start, 0, 0, 0, 0, rtc_read
    };
    return driver_runtime_main(stack, &ops);
}
