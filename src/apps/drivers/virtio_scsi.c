/*
 * Zhaoxu OS - virtio-scsi host driver (Ring 3).
 *
 * The driver negotiates the modern virtio-pci transport (PCI capability
 * windows plus VIRTIO_F_VERSION_1), enables the control, event and request
 * queues, and issues INQUIRY / READ CAPACITY / READ(10) / WRITE(10) /
 * SYNCHRONIZE CACHE(10) on the request queue.  Every direct-access target
 * becomes one block disk.  Queue pages and data buffers are physical
 * addresses because the Ring3 driver service runs with an identity map.
 */
#include <dev.h>
#include <io.h>
#include <types.h>

extern u32 pci_config_read32(u32 bus, u32 slot, u32 function, u32 offset);
extern void pci_config_write32(u32 bus, u32 slot, u32 function, u32 offset,
                               u32 value);
extern u64 pmm_alloc_page(void);
extern u64 driver_map_phys(u64 physical, u64 size);
extern void buffer_zero(void *destination, u32 bytes);
extern void console_write(const char *text);
extern void console_write_dec(u32 value);

#define VIRTIO_PCI_CAP_VENDOR 0x09
#define VIRTIO_PCI_CAP_COMMON 1
#define VIRTIO_PCI_CAP_NOTIFY 2
#define VIRTIO_PCI_CAP_ISR 3
#define VIRTIO_PCI_CAP_DEVICE 4

#define VIRTIO_STATUS_ACK 1
#define VIRTIO_STATUS_DRIVER 2
#define VIRTIO_STATUS_DRIVER_OK 4
#define VIRTIO_STATUS_FEATURES_OK 8
#define VIRTIO_STATUS_FAILED 128

#define VIRTIO_F_VERSION_1 32

#define VIRTQ_DESC_F_NEXT 1
#define VIRTQ_DESC_F_WRITE 2

#define VSCSI_QUEUE_CTRL 0
#define VSCSI_QUEUE_EVENT 1
#define VSCSI_QUEUE_REQUEST 2
#define VSCSI_QUEUE_COUNT 3
#define VSCSI_MAX_DEVICES 8
#define VSCSI_MAX_TARGETS 16
#define VSCSI_QUEUE_DEPTH 64
#define VSCSI_SECTOR 512

/* Modern virtio-pci common configuration (little endian). */
struct virtio_pci_common {
    u32 device_feature_select;
    u32 device_feature;
    u32 driver_feature_select;
    u32 driver_feature;
    u16 msix_config;
    u16 num_queues;
    u8 device_status;
    u8 config_generation;
    u16 queue_select;
    u16 queue_size;
    u16 queue_msix_vector;
    u16 queue_enable;
    u16 queue_notify_off;
    u64 queue_desc;
    u64 queue_driver;
    u64 queue_device;
    u16 queue_notif_config_data;
    u8 queue_reset;
    u8 padding[5];
} __attribute__((packed));

struct virtio_scsi_req_cmd {
    u8 lun[8];
    u64 id;
    u8 task_attr;
    u8 prio;
    u8 crn;
    u8 cdb[32];
} __attribute__((packed));

struct virtio_scsi_resp_cmd {
    u32 sense_len;
    u32 residual;
    u16 status_qualifier;
    u8 status;
    u8 response;
    u8 sense[96];
} __attribute__((packed));

struct virtq_desc {
    u64 address;
    u32 length;
    u16 flags;
    u16 next;
} __attribute__((packed));

struct virtq_avail {
    u16 flags;
    u16 index;
    u16 ring[VSCSI_QUEUE_DEPTH];
} __attribute__((packed));

struct virtq_used_elem {
    u32 id;
    u32 length;
} __attribute__((packed));

struct virtq_used {
    u16 flags;
    u16 index;
    struct virtq_used_elem ring[VSCSI_QUEUE_DEPTH];
} __attribute__((packed));

struct vscsi_disk {
    u16 target;
    u16 lun;
    u64 sectors;
    char model[41];
};

static volatile u8 *g_common;
static volatile u8 *g_notify;
static volatile u8 *g_isr;
static volatile u8 *g_devcfg;
static u32 g_notify_multiplier;
static u64 g_desc_phys[VSCSI_QUEUE_COUNT];
static u64 g_avail_phys[VSCSI_QUEUE_COUNT];
static u64 g_used_phys[VSCSI_QUEUE_COUNT];
static u16 g_queue_size[VSCSI_QUEUE_COUNT];
static u16 g_notify_off[VSCSI_QUEUE_COUNT];
static u64 g_req_phys;
static u64 g_resp_phys;
static u64 g_data_phys;
static u16 g_used_index;
static u16 g_next_desc;
static struct vscsi_disk g_disks[VSCSI_MAX_DEVICES];
static int g_disk_count;
static int g_ready;

static u8 common8(u32 offset)
{
    return *(volatile u8 *)(g_common + offset);
}

static u16 common16(u32 offset)
{
    return *(volatile u16 *)(g_common + offset);
}

static u32 common32(u32 offset)
{
    return *(volatile u32 *)(g_common + offset);
}

static void common_set8(u32 offset, u8 value)
{
    *(volatile u8 *)(g_common + offset) = value;
}

static void common_set16(u32 offset, u16 value)
{
    *(volatile u16 *)(g_common + offset) = value;
}

static void common_set32(u32 offset, u32 value)
{
    *(volatile u32 *)(g_common + offset) = value;
}

static u16 mmio16(volatile u8 *base, u32 offset)
{
    return *(volatile u16 *)(base + offset);
}

/* Locate the four PCI capability windows of one virtio function. */
static int map_capabilities(u32 bus, u32 slot, u32 function)
{
    u32 status = pci_config_read32(bus, slot, function, 0x04) >> 16;
    if (!(status & 0x10))
        return -1;
    u32 command = pci_config_read32(bus, slot, function, 0x04);
    pci_config_write32(bus, slot, function, 0x04, command | 0x6);

    u32 capability = pci_config_read32(bus, slot, function, 0x34) & 0xFCu;
    for (int guard = 0; capability >= 0x40 && guard < 48; guard++) {
        u32 header = pci_config_read32(bus, slot, function, capability);
        u32 id = header & 0xFFu;
        u32 next = (header >> 8) & 0xFCu;
        u32 length = (header >> 16) & 0xFFu;
        if (id == VIRTIO_PCI_CAP_VENDOR && length >= 16) {
            /* Configuration cycles are dword aligned: cfg_type is byte 3
             * of the same dword that carries id/next/len. */
            u8 type = (u8)((header >> 24) & 0xFF);
            u8 bar = (u8)(pci_config_read32(bus, slot, function,
                                            capability + 4) & 0xFF);
            u32 offset = pci_config_read32(bus, slot, function,
                                           capability + 8);
            u32 bar_low = pci_config_read32(bus, slot, function,
                                            0x10 + bar * 4);
            u64 bar_base = bar_low & 0xFFFFFFF0u;
            if ((bar_low & 0x6u) == 0x4u) {
                u32 bar_high = pci_config_read32(bus, slot, function,
                                                 0x10 + bar * 4 + 4);
                bar_base |= (u64)bar_high << 32;
            }
            /* The Ring3 identity map covers the first 4 GiB only.  QEMU and
             * VMware put 64-bit prefetchable BARs above it, so a virtio
             * window there must be mapped explicitly or the first MMIO
             * access faults and takes the whole driver service down. */
            if (bar_base >= 0x100000000ULL) {
                u64 mapped = driver_map_phys(bar_base, 0x10000);
                if (!mapped) {
                    console_write("[vscsi] BAR mapping failed\n");
                    return -1;
                }
                bar_base = mapped;
            }
            volatile u8 *window = (volatile u8 *)(uintptr_t)(bar_base + offset);
            if (type == VIRTIO_PCI_CAP_COMMON)
                g_common = window;
            else if (type == VIRTIO_PCI_CAP_NOTIFY) {
                g_notify = window;
                g_notify_multiplier =
                    pci_config_read32(bus, slot, function, capability + 16);
            } else if (type == VIRTIO_PCI_CAP_ISR) {
                g_isr = window;
            } else if (type == VIRTIO_PCI_CAP_DEVICE) {
                g_devcfg = window;
            }
        }
        if (!next || next == capability)
            break;
        capability = next;
    }
    return g_common && g_notify && g_devcfg ? 0 : -1;
}

/* Allocate the three rings of one queue and program the common config. */
static int setup_queue(u32 index, u16 requested)
{
    common_set16(0x16, (u16)index); /* queue_select */
    u16 maximum = common16(0x18);
    if (!maximum)
        return -1;
    u16 size = maximum < requested ? maximum : requested;
    if (size > VSCSI_QUEUE_DEPTH)
        size = VSCSI_QUEUE_DEPTH;
    u64 desc = pmm_alloc_page();
    u64 avail = pmm_alloc_page();
    u64 used = pmm_alloc_page();
    if (!desc || !avail || !used)
        return -1;
    buffer_zero((void *)(uintptr_t)desc, 4096);
    buffer_zero((void *)(uintptr_t)avail, 4096);
    buffer_zero((void *)(uintptr_t)used, 4096);
    g_desc_phys[index] = desc;
    g_avail_phys[index] = avail;
    g_used_phys[index] = used;
    g_queue_size[index] = size;
    g_notify_off[index] = common16(0x1E);
    common_set16(0x18, size);
    common_set16(0x1A, 0xFFFF); /* queue_msix_vector: interrupt not used */
    /* queue_desc/queue_driver/queue_device live at 0x20..0x38. */
    *(volatile u64 *)(g_common + 0x20) = desc;
    *(volatile u64 *)(g_common + 0x28) = avail;
    *(volatile u64 *)(g_common + 0x30) = used;
    common_set16(0x1C, 1); /* queue_enable */
    return 0;
}

/* Ring the doorbell for queue index. */
static void notify_queue(u32 index)
{
    u32 offset = (u32)g_notify_off[index] * g_notify_multiplier;
    *(volatile u16 *)(g_notify + offset) = (u16)index;
}

static struct virtq_desc *descriptors(u32 index)
{
    return (struct virtq_desc *)(uintptr_t)g_desc_phys[index];
}

static struct virtq_avail *avail_ring(u32 index)
{
    return (struct virtq_avail *)(uintptr_t)g_avail_phys[index];
}

static struct virtq_used *used_ring(u32 index)
{
    return (struct virtq_used *)(uintptr_t)g_used_phys[index];
}

/* Issue one SCSI command over the request queue and wait for completion. */
static int scsi_command(u16 target, u16 lun, const u8 *cdb, u32 data_length,
                        void *data, int data_in)
{
    if (!g_ready || !cdb)
        return -1;
    if (data_length > 4096)
        return -1;

    struct virtio_scsi_req_cmd *request =
        (struct virtio_scsi_req_cmd *)(uintptr_t)g_req_phys;
    struct virtio_scsi_resp_cmd *response =
        (struct virtio_scsi_resp_cmd *)(uintptr_t)g_resp_phys;
    buffer_zero(request, sizeof(*request));
    buffer_zero(response, sizeof(*response));
    /* Flat-space LUN: byte 0 selects the format, byte 1 is the target. */
    request->lun[0] = 1;
    request->lun[1] = (u8)target;
    request->lun[2] = (u8)(lun >> 8);
    request->lun[3] = (u8)lun;
    request->id = ((u64)target << 32) | lun;
    for (int i = 0; i < 32; i++)
        request->cdb[i] = cdb[i];
    if (data && data_length && data_in)
        buffer_zero(data, data_length);
    if (data && data_length && !data_in) {
        u8 *destination = (u8 *)(uintptr_t)g_data_phys;
        const u8 *source = (const u8 *)data;
        for (u32 i = 0; i < data_length; i++)
            destination[i] = source[i];
    }

    u32 index = VSCSI_QUEUE_REQUEST;
    struct virtq_desc *desc = descriptors(index);
    u16 head = g_next_desc;
    u16 second = (u16)((head + 1) % g_queue_size[index]);
    u16 third = (u16)((head + 2) % g_queue_size[index]);
    desc[head].address = g_req_phys;
    desc[head].length = (u32)sizeof(*request);
    desc[head].flags = VIRTQ_DESC_F_NEXT;
    desc[head].next = second;
    /* QEMU without VIRTIO_F_ANY_LAYOUT treats the first writable
     * descriptor as the response header.  Reads therefore put the
     * response first and the data payload after it; writes keep the
     * request header first, then data-out, then the response. */
    if (data_length == 0) {
        /* No payload (TEST UNIT READY, SYNCHRONIZE CACHE): request and
         * response only.  QEMU never completes a chain whose data
         * descriptor has length zero. */
        desc[second].address = g_resp_phys;
        desc[second].length = (u32)sizeof(*response);
        desc[second].flags = VIRTQ_DESC_F_WRITE;
        desc[second].next = 0;
    } else if (data_in) {
        desc[second].address = g_resp_phys;
        desc[second].length = (u32)sizeof(*response);
        desc[second].flags = VIRTQ_DESC_F_NEXT | VIRTQ_DESC_F_WRITE;
        desc[second].next = third;
        desc[third].address = g_data_phys;
        desc[third].length = data_length;
        desc[third].flags = VIRTQ_DESC_F_WRITE;
        desc[third].next = 0;
    } else {
        desc[second].address = g_data_phys;
        desc[second].length = data_length;
        desc[second].flags = VIRTQ_DESC_F_NEXT;
        desc[second].next = third;
        desc[third].address = g_resp_phys;
        desc[third].length = (u32)sizeof(*response);
        desc[third].flags = VIRTQ_DESC_F_WRITE;
        desc[third].next = 0;
    }

    struct virtq_avail *avail = avail_ring(index);
    struct virtq_used *used = used_ring(index);
    int result = -2;
    /* UNIT ATTENTION (sense key 6) is a one-shot report: retry the same
     * command until the device is ready. */
    for (u32 attempt = 0; attempt < 3; attempt++) {
        buffer_zero(response, sizeof(*response));
        u16 avail_index = *(volatile u16 *)&avail->index;
        avail->ring[avail_index % g_queue_size[index]] = head;
        __sync_synchronize();
        *(volatile u16 *)&avail->index = (u16)(avail_index + 1);
        notify_queue(index);

        int completed = 0;
        for (u32 spin = 0; spin < 50000000u; spin++) {
            __sync_synchronize();
            if (*(volatile u16 *)&used->index != g_used_index) {
                completed = 1;
                break;
            }
        }
        if (!completed) {
            result = -2;
            break;
        }
        g_used_index = *(volatile u16 *)&used->index;
        if (response->status == 0 && response->response == 0) {
            result = 0;
            break;
        }
        if (response->status == 2 && (response->sense[2] & 0x0F) == 6) {
            result = -3;
            continue;
        }
        result = -3;
        break;
    }
    g_next_desc = (u16)((head + 3) % g_queue_size[index]);
    if (result != 0)
        return result;
    if (data && data_length && data_in) {
        u8 *source = (u8 *)(uintptr_t)g_data_phys;
        u8 *destination = (u8 *)data;
        for (u32 i = 0; i < data_length; i++)
            destination[i] = source[i];
    }
    return 0;
}

/* Vendor ++ product, trailing blanks removed. */
static void copy_model(const u8 *inquiry, char *out)
{
    int n = 0;
    for (int i = 8; i < 24 && n < 40; i++) {
        if (inquiry[i] == 0)
            break;
        out[n++] = (char)inquiry[i];
    }
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == 0))
        n--;
    out[n] = 0;
}

/* INQUIRY and READ CAPACITY(10); returns 0 for a direct-access target. */
static int probe_target(u16 target, struct vscsi_disk *disk)
{
    u8 cdb[32];
    u8 inquiry[36];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x12;
    cdb[4] = sizeof(inquiry);
    if (scsi_command(target, 0, cdb, sizeof(inquiry), inquiry, 1) != 0)
        return -1;
    if ((inquiry[0] & 0x1F) != 0x00)
        return -1;

    u8 capacity[8];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x25;
    if (scsi_command(target, 0, cdb, sizeof(capacity), capacity, 1) != 0)
        return -1;
    u64 last_lba = ((u64)capacity[0] << 24) | ((u64)capacity[1] << 16) |
                   ((u64)capacity[2] << 8) | capacity[3];
    u32 block_size = ((u32)capacity[4] << 24) | ((u32)capacity[5] << 16) |
                     ((u32)capacity[6] << 8) | capacity[7];
    if (block_size != VSCSI_SECTOR)
        return -1;

    disk->target = target;
    disk->lun = 0;
    disk->sectors = last_lba + 1;
    copy_model(inquiry, disk->model);
    return 0;
}

int virtio_scsi_init(void)
{
    u32 bus = 0;
    u32 slot = 0;
    u32 function = 0;
    int found = 0;
    for (bus = 0; bus < 256 && !found; bus++) {
        for (slot = 0; slot < 32 && !found; slot++) {
            u32 id = pci_config_read32(bus, slot, 0, 0);
            if (id == 0xFFFFFFFFu || id == 0)
                continue;
            if ((id & 0xFFFFu) != 0x1AF4u)
                continue;
            /* 0x1004 is the transitional virtio-scsi PCI ID; 0x1048 is the
             * modern-only one (the spec device id 8 added to 0x1040). */
            u32 device = id >> 16;
            if (device != 0x1004u && device != 0x1048u)
                continue;
            function = 0;
            found = 1;
        }
    }
    if (!found)
        return -1;
    bus--;
    slot--;
    console_write("[vscsi] found\n");
    if (map_capabilities(bus, slot, function) != 0) {
        console_write("[vscsi] capability windows missing\n");
        return -1;
    }
    console_write("[vscsi] caps ok\n");

    common_set8(0x14, 0); /* device_status: reset */
    for (u32 wait = 0; common8(0x14) != 0 && wait < 10000000u; wait++)
        ;
    console_write("[vscsi] reset ok\n");
    common_set8(0x14, VIRTIO_STATUS_ACK);
    common_set8(0x14, VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER);

    common_set32(0x00, 0);
    u32 features_low = common32(0x04);
    common_set32(0x00, 1);
    u32 features_high = common32(0x04);
    if (!(features_high & (1u << (VIRTIO_F_VERSION_1 - 32)))) {
        console_write("[vscsi] VIRTIO_F_VERSION_1 missing\n");
        return -1;
    }
    (void)features_low;
    common_set32(0x08, 1);
    common_set32(0x0C, 1u << (VIRTIO_F_VERSION_1 - 32));
    common_set32(0x08, 0);
    common_set32(0x0C, 0);
    common_set8(0x14, VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                           VIRTIO_STATUS_FEATURES_OK);
    if (!(common8(0x14) & VIRTIO_STATUS_FEATURES_OK)) {
        console_write("[vscsi] FEATURES_OK rejected\n");
        return -1;
    }
    if (common16(0x12) < VSCSI_QUEUE_COUNT) {
        console_write("[vscsi] too few queues\n");
        return -1;
    }
    console_write("[vscsi] features ok\n");

    if (setup_queue(VSCSI_QUEUE_CTRL, 4) != 0 ||
        setup_queue(VSCSI_QUEUE_EVENT, 4) != 0 ||
        setup_queue(VSCSI_QUEUE_REQUEST, VSCSI_QUEUE_DEPTH) != 0) {
        console_write("[vscsi] queue setup failed\n");
        return -1;
    }
    console_write("[vscsi] queues ok\n");
    g_req_phys = pmm_alloc_page();
    g_resp_phys = pmm_alloc_page();
    g_data_phys = pmm_alloc_page();
    if (!g_req_phys || !g_resp_phys || !g_data_phys)
        return -1;
    buffer_zero((void *)(uintptr_t)g_req_phys, 4096);
    buffer_zero((void *)(uintptr_t)g_resp_phys, 4096);
    buffer_zero((void *)(uintptr_t)g_data_phys, 4096);
    g_used_index = 0;
    g_next_desc = 0;

    common_set8(0x14, VIRTIO_STATUS_ACK | VIRTIO_STATUS_DRIVER |
                           VIRTIO_STATUS_FEATURES_OK |
                           VIRTIO_STATUS_DRIVER_OK);
    g_ready = 1;

    u16 maximum_target = mmio16(g_devcfg, 30);
    u32 targets = maximum_target ? (u32)maximum_target : VSCSI_MAX_TARGETS;
    if (targets > VSCSI_MAX_TARGETS)
        targets = VSCSI_MAX_TARGETS;

    console_write("[vscsi] probe\n");
    g_disk_count = 0;
    for (u32 target = 0; target < targets; target++) {
        struct vscsi_disk disk;
        if (g_disk_count >= VSCSI_MAX_DEVICES)
            break;
        if (probe_target((u16)target, &disk) != 0)
            continue;
        g_disks[g_disk_count++] = disk;
    }
    return g_disk_count > 0 ? 0 : -1;
}

int virtio_scsi_disk_count(void)
{
    return g_disk_count;
}

u64 virtio_scsi_disk_sectors(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return 0;
    return g_disks[disk].sectors;
}

int virtio_scsi_disk_port(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return -1;
    return g_disks[disk].target;
}

const char *virtio_scsi_disk_model(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return "scsi disk";
    return g_disks[disk].model;
}

/* READ(10) in page-sized chunks; the block service asks for at most eight
 * sectors per call, so one command normally covers the request. */
int virtio_scsi_disk_read(int disk, u64 lba, u32 count, void *buffer)
{
    if (disk < 0 || disk >= g_disk_count || !buffer)
        return -1;
    u8 *destination = (u8 *)buffer;
    u64 current = lba;
    u32 remaining = count;
    while (remaining > 0) {
        u32 chunk = remaining > 8 ? 8 : remaining;
        if (current + chunk > g_disks[disk].sectors)
            return -1;
        u8 cdb[32];
        buffer_zero(cdb, sizeof(cdb));
        cdb[0] = 0x28;
        cdb[2] = (u8)(current >> 24);
        cdb[3] = (u8)(current >> 16);
        cdb[4] = (u8)(current >> 8);
        cdb[5] = (u8)current;
        cdb[7] = (u8)(chunk >> 8);
        cdb[8] = (u8)chunk;
        if (scsi_command(g_disks[disk].target, g_disks[disk].lun, cdb,
                         chunk * VSCSI_SECTOR, destination, 1) != 0)
            return -1;
        destination += chunk * VSCSI_SECTOR;
        current += chunk;
        remaining -= chunk;
    }
    return 0;
}

int virtio_scsi_disk_write(int disk, u64 lba, u32 count, const void *buffer)
{
    if (disk < 0 || disk >= g_disk_count || !buffer)
        return -1;
    const u8 *input = (const u8 *)buffer;
    u64 current = lba;
    u32 remaining = count;
    while (remaining > 0) {
        u32 chunk = remaining > 8 ? 8 : remaining;
        if (current + chunk > g_disks[disk].sectors)
            return -1;
        u8 cdb[32];
        buffer_zero(cdb, sizeof(cdb));
        cdb[0] = 0x2A;
        cdb[2] = (u8)(current >> 24);
        cdb[3] = (u8)(current >> 16);
        cdb[4] = (u8)(current >> 8);
        cdb[5] = (u8)current;
        cdb[7] = (u8)(chunk >> 8);
        cdb[8] = (u8)chunk;
        if (scsi_command(g_disks[disk].target, g_disks[disk].lun, cdb,
                         chunk * VSCSI_SECTOR, (void *)input, 0) != 0)
            return -1;
        input += chunk * VSCSI_SECTOR;
        current += chunk;
        remaining -= chunk;
    }
    return 0;
}

int virtio_scsi_disk_flush(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return -1;
    u8 cdb[32];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x35;
    int result = scsi_command(g_disks[disk].target, g_disks[disk].lun, cdb,
                              0, 0, 0);
    if (result != 0) {
        struct virtio_scsi_resp_cmd *response =
            (struct virtio_scsi_resp_cmd *)(uintptr_t)g_resp_phys;
        console_write("[vscsi] flush failed status ");
        console_write_dec(response->status);
        console_write(" response ");
        console_write_dec(response->response);
        console_write(" sense ");
        console_write_dec((u32)(response->sense[2] & 0x0F));
        console_write("\n");
    }
    return result;
}
