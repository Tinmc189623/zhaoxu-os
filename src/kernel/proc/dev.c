/*
 * Zhaoxu OS - kernel side of the Ring3 driver bundles.
 *
 * Rule 60: one driver per .udrv.  The kernel therefore keeps one channel per
 * driver bundle: a header page (requests + that driver's disk table), a 4 KiB
 * DMA page, an input page (keyboard/mouse rings) and a shared log page.  A
 * block request is routed to the channel that owns the global disk number;
 * input and RTC requests go to the channel advertising that capability.
 */
#include <console.h>
#include <dev.h>
#include <kprintf.h>
#include <mem.h>
#include <process.h>
#include <rtc.h>
#include <spinlock.h>
#include <string.h>
#include <thread.h>
#include <timer.h>
#include <types.h>

#define DEV_IO_SECTORS 8
#define DEV_WAIT_MS 3000
#define DEV_MAX_CHANNELS 24
#define DEV_MAX_DISKS 64
#define DEV_DISKS_PER_CHANNEL 16

struct dev_channel {
    struct dev_header *header;
    u8 *data;
    struct dev_input *input;
    u64 header_phys;
    u32 caps;
    u32 disks;
    u32 disk_base;
    volatile int busy;
    int ready;
    char name[24];
};

static struct dev_channel g_channels[DEV_MAX_CHANNELS];
static int g_channel_count;
static struct {
    int channel;
    int local;
} g_disk_map[DEV_MAX_DISKS];
static int g_disk_count;
static struct dev_log *g_log;
static u64 g_log_phys;
static spinlock_t g_log_lock = SPINLOCK_INIT;
static int g_dev_ready;

/* One bundle per driver (rule 60).  Serial first so its log drain and input
 * ring come up before the rest; ps2 second for the keyboard. */
static const char *const g_bundles[] = {
    "/bin/drivers/serial.udrv",
    "/bin/drivers/ps2.udrv",
    "/bin/drivers/rtc.udrv",
    "/bin/drivers/ahci.udrv",
    "/bin/drivers/ide.udrv",
    "/bin/drivers/nvme.udrv",
    "/bin/drivers/sdhci.udrv",
    "/bin/drivers/usb_msc.udrv",
    "/bin/drivers/virtio_scsi.udrv",
    "/bin/drivers/mpt_scsi.udrv",
    "/bin/drivers/e1000.udrv",
    "/bin/drivers/hda.udrv",
    "/bin/drivers/ehci.udrv",
    "/bin/drivers/ohci.udrv",
    "/bin/drivers/i2c.udrv",
    "/bin/drivers/spi.udrv",
    "/bin/drivers/acpi.udrv",
};

static void *phys_ptr(u64 physical)
{
    return (void *)(uintptr_t)physical;
}

/* Allocate the one shared log page; channels are allocated in dev_start. */
void dev_memory_init(void)
{
    u64 log_phys = pmm_alloc_page();
    if (!log_phys)
        return;
    g_log = phys_ptr(log_phys);
    g_log_phys = log_phys;
    memset(g_log, 0, PAGE_SIZE);
}

void dev_log_write(const char *text, usize length)
{
    if (!g_log || !text || !length)
        return;

    u64 flags = spin_lock_irqsave(&g_log_lock);
    for (usize i = 0; i < length; i++) {
        u32 next = (g_log->head + 1) % DEV_LOG_SIZE;
        if (next == g_log->tail)
            break;
        g_log->data[g_log->head] = text[i];
        g_log->head = next;
    }
    spin_unlock_irqrestore(&g_log_lock, flags);
}

static void channel_copy_to(struct dev_channel *channel, const void *source,
                            u64 length)
{
    if (length > PAGE_SIZE)
        length = PAGE_SIZE;
    memcpy(channel->data, source, (usize)length);
}

static void channel_copy_from(struct dev_channel *channel, void *destination,
                              u64 length)
{
    if (length > PAGE_SIZE)
        length = PAGE_SIZE;
    memcpy(destination, channel->data, (usize)length);
}

/* Serialise one channel, copy the payload inside the busy window, then wait
 * for the driver to flip the state back. */
static long channel_call(struct dev_channel *channel, u32 op, u32 disk,
                         u64 lba, u32 count, const void *send,
                         u64 send_length, void *recv, u64 recv_length)
{
    if (!channel || !channel->ready)
        return -1;
    while (__atomic_test_and_set((int *)&channel->busy, __ATOMIC_ACQUIRE))
        thread_sleep_ms(1);

    if (send)
        channel_copy_to(channel, send, send_length);

    channel->header->op = op;
    channel->header->status = 0;
    channel->header->disk = disk;
    channel->header->count = count;
    channel->header->lba = lba;
    __sync_synchronize();
    channel->header->state = DEV_STATE_REQUEST;
    __sync_synchronize();

    /* The driver answers in microseconds; spin briefly so a block burst does
     * not pay one scheduler quantum per 8-sector request. */
    for (volatile int spin = 0; spin < 2000; spin++) {
        if (channel->header->state == DEV_STATE_DONE)
            break;
        cpu_relax();
    }

    u64 waited = 0;
    while (channel->header->state != DEV_STATE_DONE) {
        if (waited >= DEV_WAIT_MS) {
            kprintf("[dev ] %s timeout op %u disk %u\n", channel->name, op,
                    disk);
            channel->header->state = DEV_STATE_IDLE;
            __atomic_clear((int *)&channel->busy, __ATOMIC_RELEASE);
            return -1;
        }
        thread_sleep_ms(1);
        waited++;
    }

    long result = channel->header->status;
    if (result == 0 && recv)
        channel_copy_from(channel, recv, recv_length);
    channel->header->state = DEV_STATE_IDLE;
    __atomic_clear((int *)&channel->busy, __ATOMIC_RELEASE);
    return result;
}

static u64 disk_sectors(const struct dev_header *header, u32 local)
{
    return local < 8 ? header->sectors[local]
                     : header->sectors_ext[local - 8];
}

static u32 disk_port(const struct dev_header *header, u32 local)
{
    return local < 8 ? header->ports[local] : header->ports_ext[local - 8];
}

static const char *disk_model(const struct dev_header *header, u32 local)
{
    return local < 8 ? header->models[local] : header->models_ext[local - 8];
}

/* Build the global disk table from every ready block channel. */
static void build_disk_table(void)
{
    g_disk_count = 0;
    for (int i = 0; i < g_channel_count; i++) {
        struct dev_channel *channel = &g_channels[i];
        if (!channel->ready || !(channel->caps & DEV_CAP_BLOCK))
            continue;
        u32 count = channel->header->disk_count;
        if (count > DEV_DISKS_PER_CHANNEL)
            count = DEV_DISKS_PER_CHANNEL;
        channel->disks = count;
        channel->disk_base = (u32)g_disk_count;
        for (u32 d = 0; d < count && g_disk_count < DEV_MAX_DISKS; d++) {
            g_disk_map[g_disk_count].channel = i;
            g_disk_map[g_disk_count].local = (int)d;
            g_disk_count++;
        }
    }
}

/* Wait for one driver to report READY.  A driver that fails or is absent
 * costs one timeout; the rest of the system still comes up. */
static int wait_ready(struct dev_channel *channel)
{
    u64 waited = 0;
    while (channel->header->state != DEV_STATE_READY) {
        if (waited >= DEV_WAIT_MS) {
            kprintf("[dev ] %s did not become ready\n", channel->name);
            return -1;
        }
        thread_sleep_ms(1);
        waited++;
    }
    return 0;
}

/* Allocate one channel and spawn its bundle with the header physical address
 * as argv[0], exactly the protocol the old single service used. */
static struct dev_channel *start_channel(const char *bundle)
{
    if (g_channel_count >= DEV_MAX_CHANNELS)
        return 0;

    u64 header_phys = pmm_alloc_page();
    u64 data_phys = pmm_alloc_page();
    u64 input_phys = pmm_alloc_page();
    if (!header_phys || !data_phys || !input_phys)
        return 0;

    struct dev_channel *channel = &g_channels[g_channel_count];
    memset(channel, 0, sizeof(*channel));
    channel->header = phys_ptr(header_phys);
    channel->data = phys_ptr(data_phys);
    channel->input = phys_ptr(input_phys);
    channel->header_phys = header_phys;
    memset(channel->header, 0, PAGE_SIZE);
    memset(channel->data, 0, PAGE_SIZE);
    memset(channel->input, 0, PAGE_SIZE);

    const struct boot_info *bi = boot_get_info();
    channel->header->magic = DEV_MAGIC;
    channel->header->state = DEV_STATE_IDLE;
    channel->header->data_phys = data_phys;
    channel->header->input_phys = input_phys;
    channel->header->log_phys = g_log_phys;
    channel->header->width = bi->width;
    channel->header->height = bi->height;
    channel->header->rsdp = bi->rsdp;

    static char argument[32];
    usize length = 0;
    argument[length++] = '0';
    argument[length++] = 'x';
    static const char digits[] = "0123456789abcdef";
    for (int shift = 60; shift >= 0; shift -= 4)
        argument[length++] = digits[(header_phys >> shift) & 0xF];
    argument[length] = 0;
    char *argv[1] = {argument};
    u64 pid = process_spawn(bundle, 1, argv);
    if (!pid) {
        kprintf("[dev ] bundle %s missing\n", bundle);
        return 0;
    }

    /* Short name from the bundle path for logs. */
    const char *base = bundle;
    for (const char *p = bundle; *p; p++)
        if (*p == '/')
            base = p + 1;
    usize n = 0;
    while (base[n] && base[n] != '.' && n + 1 < sizeof(channel->name)) {
        channel->name[n] = base[n];
        n++;
    }
    channel->name[n] = 0;

    if (wait_ready(channel) != 0)
        return 0;
    channel->ready = 1;
    channel->caps = channel->header->caps;
    g_channel_count++;
    kprintf("[dev ] %s ready, caps %u, disks %u\n", channel->name,
            channel->caps, channel->header->disk_count);
    return channel;
}

int dev_start(void)
{
    if (!g_log)
        return -1;
    for (u32 i = 0; i < sizeof(g_bundles) / sizeof(g_bundles[0]); i++)
        (void)start_channel(g_bundles[i]);
    build_disk_table();
    g_dev_ready = g_channel_count > 0;
    kprintf("[dev ] %d driver(s), %d block disk(s)\n", g_channel_count,
            g_disk_count);
    return g_dev_ready ? 0 : -1;
}

static struct dev_channel *disk_channel(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return 0;
    return &g_channels[g_disk_map[disk].channel];
}

int dev_disk_count(void)
{
    return g_disk_count;
}

u64 dev_disk_sectors(int disk)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return 0;
    return disk_sectors(channel->header, (u32)g_disk_map[disk].local);
}

int dev_disk_port(int disk)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return -1;
    return (int)disk_port(channel->header, (u32)g_disk_map[disk].local);
}

const char *dev_disk_model(int disk)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return "";
    return disk_model(channel->header, (u32)g_disk_map[disk].local);
}

int dev_disk_read(int disk, u64 lba, u32 count, void *buffer)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return -1;
    u32 local = (u32)g_disk_map[disk].local;
    u8 *out = buffer;
    while (count) {
        u32 chunk = count > DEV_IO_SECTORS ? DEV_IO_SECTORS : count;
        if (channel_call(channel, DEV_OP_READ, local, lba, chunk, NULL, 0,
                         out, (u64)chunk * 512) != 0)
            return -1;
        out += (u64)chunk * 512;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

int dev_disk_write(int disk, u64 lba, u32 count, const void *buffer)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return -1;
    u32 local = (u32)g_disk_map[disk].local;
    const u8 *in = buffer;
    while (count) {
        u32 chunk = count > DEV_IO_SECTORS ? DEV_IO_SECTORS : count;
        if (channel_call(channel, DEV_OP_WRITE, local, lba, chunk, in,
                         (u64)chunk * 512, NULL, 0) != 0)
            return -1;
        in += (u64)chunk * 512;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

int dev_disk_flush(int disk)
{
    struct dev_channel *channel = disk_channel(disk);
    if (!channel)
        return -1;
    return channel_call(channel, DEV_OP_FLUSH,
                        (u32)g_disk_map[disk].local, 0, 0, NULL, 0, NULL,
                        0) == 0
               ? 0
               : -1;
}

static struct dev_channel *capability_channel(u32 cap)
{
    for (int i = 0; i < g_channel_count; i++)
        if (g_channels[i].ready && (g_channels[i].caps & cap))
            return &g_channels[i];
    return 0;
}

int dev_rtc_read(struct rtc_time *time)
{
    static struct rtc_time cached;
    static u64 cached_tick;
    static int valid;

    u64 now = timer_ticks();
    if (!valid || now - cached_tick >= 500) {
        struct dev_channel *channel = capability_channel(DEV_CAP_RTC);
        if (!channel ||
            channel_call(channel, DEV_OP_RTC, 0, 0, 0, NULL, 0, &cached,
                         sizeof(cached)) != 0)
            return -1;
        cached_tick = now;
        valid = 1;
    }
    *time = cached;
    return 0;
}

u32 dev_sensor_temp(void)
{
    for (int i = 0; i < g_channel_count; i++)
        if (g_channels[i].ready &&
            (g_channels[i].caps & DEV_CAP_SENSOR) &&
            g_channels[i].header->sensor_ready)
            return g_channels[i].header->sensor_temp_milli;
    return 0;
}

int dev_sensor_ready(void)
{
    for (int i = 0; i < g_channel_count; i++)
        if (g_channels[i].ready &&
            (g_channels[i].caps & DEV_CAP_SENSOR) &&
            g_channels[i].header->sensor_ready)
            return 1;
    return 0;
}

int dev_key_pop(void)
{
    for (int i = 0; i < g_channel_count; i++) {
        struct dev_channel *channel = &g_channels[i];
        if (!channel->ready || !(channel->caps & DEV_CAP_INPUT) ||
            !channel->input)
            continue;
        u32 head = __atomic_load_n(&channel->input->head, __ATOMIC_ACQUIRE);
        u32 tail = __atomic_load_n(&channel->input->tail, __ATOMIC_RELAXED);
        if (tail == head)
            continue;
        char c = channel->input->keys[tail];
        __atomic_store_n(&channel->input->tail,
                         (tail + 1) % sizeof(channel->input->keys),
                         __ATOMIC_RELEASE);
        return (int)(u8)c;
    }
    return -1;
}

int dev_key_has_input(void)
{
    for (int i = 0; i < g_channel_count; i++) {
        struct dev_channel *channel = &g_channels[i];
        if (channel->ready && (channel->caps & DEV_CAP_INPUT) &&
            channel->input &&
            __atomic_load_n(&channel->input->head, __ATOMIC_ACQUIRE) !=
                __atomic_load_n(&channel->input->tail, __ATOMIC_RELAXED))
            return 1;
    }
    return 0;
}

void dev_mouse_state(u64 state[3], int *ready)
{
    struct dev_channel *best = 0;
    for (int i = 0; i < g_channel_count; i++) {
        struct dev_channel *channel = &g_channels[i];
        if (channel->ready && (channel->caps & DEV_CAP_INPUT) &&
            channel->input && channel->input->mouse_ready)
            best = channel;
    }
    if (!best) {
        state[0] = state[1] = state[2] = 0;
        if (ready)
            *ready = 0;
        return;
    }
    state[0] = (u64)(i64)best->input->mouse_x;
    state[1] = (u64)(i64)best->input->mouse_y;
    state[2] = best->input->mouse_buttons;
    if (ready)
        *ready = 1;
}

int dev_ready(void)
{
    return g_dev_ready;
}

u64 dev_alloc_page(void)
{
    u64 physical = pmm_alloc_page();
    if (physical)
        memset((void *)(uintptr_t)physical, 0, PAGE_SIZE);
    return physical;
}
