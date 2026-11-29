/* Zhaoxu OS - PS/2 keyboard and mouse driver bundle entry (rule 60). */
#include <dev.h>
#include <types.h>

#include "common/runtime.h"

extern int ps2_init(void);
extern u8 ps2_status(void);
extern int mouse_init(int width, int height);
extern void mouse_irq(void);
extern int mouse_x(void);
extern int mouse_y(void);
extern int mouse_buttons(void);
extern int mouse_ready(void);
extern void keyboard_init(void);
extern void keyboard_poll(void);

static int ps2_start(struct dev_header *header)
{
    ps2_init();
    keyboard_init();
    (void)mouse_init((int)header->width, (int)header->height);
    return 0;
}

static void ps2_poll(struct dev_header *header)
{
    (void)header;
    /* Drain the 8042 completely each pass: a 1-byte controller buffer loses
     * mouse packets if only one byte is read per millisecond. */
    for (int i = 0; i < 64; i++) {
        u8 status = ps2_status();
        if ((status & 1) == 0)
            break;
        if (status & 0x20)
            mouse_irq();
        else
            keyboard_poll();
    }
    driver_set_mouse(mouse_x(), mouse_y(), (u32)mouse_buttons(),
                     mouse_ready());
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "ps2", DEV_CAP_INPUT, 0, ps2_start, ps2_poll, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
