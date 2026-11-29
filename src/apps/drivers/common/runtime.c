/*
 * Zhaoxu OS - one-driver bundle runtime (rule 60).
 *
 * The kernel passes one channel header physical address in argv[0].  This
 * file maps it through the identity map, fills the driver identity and disk
 * rows, reports READY, then serves requests until the machine stops.  It is
 * linked into every driver .udrv together with exactly one driver source.
 */
#include <dev.h>
#include <io.h>
#include <rtc.h>
#include <types.h>
#include <userlib.h>

#include "runtime.h"

/* Only serial.udrv drains the log page; it writes COM1 directly so no bundle
 * depends on the Ada serial package to link. */
static void com1_putc(u8 value)
{
    while ((inb(0x3F8 + 5) & 0x20) == 0)
        ;
    outb(0x3F8, value);
}

/* Every bundle links pci/pcie so no dynamic import is left for zxe-pack;
 * only the PCI drivers call this, but the symbol must resolve in all. */
extern void pcie_init(u64 rsdp);

void driver_pci_init(struct dev_header *header)
{
    if (header)
        pcie_init(header->rsdp);
}

static struct dev_header *g_header;
static u8 *g_data;
static struct dev_input *g_input;
static struct dev_log *g_log;

static u64 parse_hex(const char *text)
{
    u64 value = 0;
    if (text && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
        text += 2;
    for (; text && *text; text++) {
        char c = *text;
        u64 digit;
        if (c >= '0' && c <= '9')
            digit = (u64)(c - '0');
        else if (c >= 'a' && c <= 'f')
            digit = (u64)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            digit = (u64)(c - 'A' + 10);
        else
            break;
        value = (value << 4) | digit;
    }
    return value;
}

static void copy_text(char *dst, u32 capacity, const char *src)
{
    u32 i = 0;
    if (!capacity)
        return;
    while (src && src[i] && i + 1 < capacity) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

/* The serial bundle is the only log drainer; every other process leaves the
 * shared ring alone. */
static void drain_log(void)
{
    if (!g_log)
        return;
    while (g_log->tail != g_log->head) {
        char c = g_log->data[g_log->tail];
        g_log->tail = (g_log->tail + 1) % DEV_LOG_SIZE;
        com1_putc((u8)c);
    }
}

void driver_set_disk(struct dev_header *header, int index, int port,
                     u64 sectors, const char *model)
{
    if (!header || index < 0 || index >= 16)
        return;
    if (index < 8) {
        header->ports[index] = (u32)port;
        header->sectors[index] = sectors;
        copy_text(header->models[index], sizeof(header->models[index]),
                  model ? model : "disk");
    } else {
        header->ports_ext[index - 8] = (u32)port;
        header->sectors_ext[index - 8] = sectors;
        copy_text(header->models_ext[index - 8],
                  sizeof(header->models_ext[index - 8]),
                  model ? model : "disk");
    }
}

void driver_push_key(char c)
{
    if (!g_input)
        return;
    u32 head = __atomic_load_n(&g_input->head, __ATOMIC_RELAXED);
    u32 tail = __atomic_load_n(&g_input->tail, __ATOMIC_ACQUIRE);
    u32 next = (head + 1) % sizeof(g_input->keys);
    if (next == tail)
        return;
    g_input->keys[head] = c;
    __atomic_store_n(&g_input->head, next, __ATOMIC_RELEASE);
}

void driver_set_mouse(int x, int y, u32 buttons, int ready)
{
    if (!g_input)
        return;
    g_input->mouse_x = x;
    g_input->mouse_y = y;
    g_input->mouse_buttons = buttons;
    g_input->mouse_ready = (u32)ready;
}

/* One request from the kernel; disk numbers are local to this driver. */
static int handle_request(const struct driver_ops *ops)
{
    if (g_header->state != DEV_STATE_REQUEST)
        return 0;

    __sync_synchronize();
    int status = 0;
    int disk = (int)g_header->disk;
    int valid = disk >= 0 && disk < (int)g_header->disk_count;
    switch (g_header->op) {
    case DEV_OP_READ:
        status = valid && ops->read
                     ? ops->read(disk, g_header->lba, g_header->count, g_data)
                     : -1;
        break;
    case DEV_OP_WRITE:
        status = valid && ops->write
                     ? ops->write(disk, g_header->lba, g_header->count, g_data)
                     : -1;
        break;
    case DEV_OP_FLUSH:
        status = valid && ops->flush ? ops->flush(disk) : -1;
        break;
    case DEV_OP_INFO:
        status = 0;
        break;
    case DEV_OP_RTC:
        status = ops->rtc ? ops->rtc((struct rtc_time *)g_data) : -1;
        break;
    default:
        status = -1;
        break;
    }
    g_header->status = status;
    __sync_synchronize();
    g_header->state = DEV_STATE_DONE;
    __sync_synchronize();
    return 1;
}

int driver_runtime_main(long *stack, const struct driver_ops *ops)
{
    long argc = stack[0];
    const char **argv = (const char **)(stack + 1);
    if (!ops || argc < 1)
        return 1;

    g_header = (struct dev_header *)(u64)parse_hex(argv[0]);
    if (!g_header || g_header->magic != DEV_MAGIC)
        return 2;
    g_data = (u8 *)(u64)g_header->data_phys;
    g_input = (struct dev_input *)(u64)g_header->input_phys;
    g_log = (struct dev_log *)(u64)g_header->log_phys;

    g_header->caps = ops->caps;
    copy_text(g_header->driver, sizeof(g_header->driver), ops->name);

    int disks = ops->init ? ops->init(g_header) : 0;
    if (disks < 0)
        disks = 0;
    if (disks > 16)
        disks = 16;
    g_header->disk_count = (u32)disks;

    g_header->state = DEV_STATE_READY;
    __sync_synchronize();

    int active = 0;
    for (;;) {
        if (ops->drain_log)
            drain_log();
        if (ops->poll)
            ops->poll(g_header);
        if (handle_request(ops) != 0) {
            /* A block burst is back to back: stay hot for the next request
             * instead of paying a scheduling quantum, but fall back to sleep
             * as soon as the burst ends so idle drivers do not burn CPUs. */
            active = 1;
            continue;
        }
        if (active) {
            for (volatile int spin = 0; spin < 200000; spin++) {
                if (g_header->state == DEV_STATE_REQUEST)
                    break;
            }
            if (g_header->state == DEV_STATE_REQUEST)
                continue;
            active = 0;
        }
        sys_sleep(1);
    }
}
