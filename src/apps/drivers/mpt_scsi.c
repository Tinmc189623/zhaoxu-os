/*
 * Zhaoxu OS - LSI Fusion-MPT SCSI host driver (Ring 3).
 *
 * VMware's lsilogic controller is an LSI 53C1030 (PCI 1000:0030). QEMU's
 * mptsas1068 (1000:0054) speaks the same MPI doorbell, request FIFO and
 * SCSI I/O messages, so one driver covers both. virtio-scsi is a different
 * transport and stays in virtio_scsi.c.
 */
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

#define MPT_DOORBELL 0x00
#define MPT_WRITE_SEQ 0x04
#define MPT_DIAG 0x08
#define MPT_HIS 0x30
#define MPT_HIM 0x34
#define MPT_REQ_POST 0x40
#define MPT_REPLY 0x44

#define MPT_DOORBELL_ACTIVE 0x08000000u
#define MPT_STATE_MASK 0xF0000000u
#define MPT_STATE_READY 0x10000000u
#define MPT_STATE_OPERATIONAL 0x20000000u
#define MPT_STATE_FAULT 0x40000000u
#define MPT_HIS_IOP_DOORBELL 0x80000000u
#define MPT_HIS_REPLY 0x00000008u
#define MPT_HIS_DOORBELL 0x00000001u
#define MPT_HIM_RIM 0x00000008u
#define MPT_HIM_DIM 0x00000001u
#define MPT_DIAG_RESET 0x00000004u
#define MPT_ADDRESS_REPLY 0x80000000u

#define MPT_FN_SCSI_IO 0x00
#define MPT_FN_IOC_INIT 0x02
#define MPT_FN_IOC_FACTS 0x03
#define MPT_FN_PORT_ENABLE 0x06
#define MPT_FN_HANDSHAKE 0x42
#define MPT_FN_MU_RESET 0x40

#define MPT_WHOINIT_HOST 0x04
#define MPT_CTL_WRITE 0x01000000u
#define MPT_CTL_READ 0x02000000u
#define MPT_SGE_LAST 0x80u
#define MPT_SGE_EOB 0x40u
#define MPT_SGE_SIMPLE 0x10u
#define MPT_SGE_OUT 0x04u
#define MPT_SGE_EOL 0x01u

#define MPT_MAX_DISKS 8
#define MPT_MAX_TARGETS 16
#define MPT_FRAME 128
#define MPT_SECTOR 512

struct mpt_disk {
    u8 target;
    u64 sectors;
    char model[48];
};

static volatile u8 *g_mmio;
static u16 g_io;
static int g_use_io;
static u64 g_request_phys;
static u64 g_reply_phys;
static u64 g_data_phys;
static u64 g_sense_phys;
static u8 *g_request;
static u8 *g_data;
static u32 g_context;
static u8 g_last_scsi;
static struct mpt_disk g_disks[MPT_MAX_DISKS];
static int g_disk_count;
static int g_ready;

/* Read one MPI system register. */
static u32 reg_read(u32 offset)
{
    if (g_use_io)
        return inl((u16)(g_io + offset));
    return *(volatile u32 *)(g_mmio + offset);
}

/* Write one MPI system register. */
static void reg_write(u32 offset, u32 value)
{
    if (g_use_io)
        outl((u16)(g_io + offset), value);
    else
        *(volatile u32 *)(g_mmio + offset) = value;
}

/* IOC state from the doorbell, valid when a handshake is not active. */
static u32 ioc_state(void)
{
    return reg_read(MPT_DOORBELL) & MPT_STATE_MASK;
}

/* Map a memory BAR, or remember an I/O BAR. */
static int map_bar(u32 bar)
{
    if (bar & 1u) {
        g_io = (u16)(bar & ~3u);
        g_use_io = 1;
        g_mmio = 0;
        return g_io ? 0 : -1;
    }
    u64 address = bar & ~0xFu;
    if (!address)
        return -1;
    if (address >= 0x100000000ull) {
        u64 mapped = driver_map_phys(address, 0x4000);
        if (!mapped)
            return -1;
        g_mmio = (volatile u8 *)(uintptr_t)mapped;
    } else {
        g_mmio = (volatile u8 *)(uintptr_t)address;
    }
    g_use_io = 0;
    return 0;
}

/* True when this device id is a Fusion-MPT SPI or SAS HBA we speak. */
static int known_device(u16 device)
{
    return device == 0x0030 || device == 0x0050 || device == 0x0054 ||
           device == 0x0056 || device == 0x0058;
}

/* Find the first LSI Fusion-MPT controller and enable its BAR. */
static int find_controller(void)
{
    for (u32 bus = 0; bus < 256; bus++) {
        for (u32 slot = 0; slot < 32; slot++) {
            u32 id = pci_config_read32(bus, slot, 0, 0);
            if ((id & 0xFFFFu) != 0x1000u)
                continue;
            if (!known_device((u16)(id >> 16)))
                continue;
            u32 bar0 = pci_config_read32(bus, slot, 0, 0x10);
            u32 bar1 = pci_config_read32(bus, slot, 0, 0x14);
            u32 command = pci_config_read32(bus, slot, 0, 0x04);
            pci_config_write32(bus, slot, 0, 0x04, command | 0x7u);
            /* Memory window is easier to use; the I/O BAR is the fallback
             * VMware programs on the 53C1030. */
            if ((bar1 & 1u) == 0 && (bar1 & ~0xFu) != 0 && map_bar(bar1) == 0)
                return 0;
            if (map_bar(bar0) == 0)
                return 0;
        }
    }
    return -1;
}

/* Force the IOC back to READY. VMware requires the write-sequence keys. */
static void reset_ioc(void)
{
    static const u32 keys[5] = {0x04, 0x0B, 0x02, 0x07, 0x0D};
    reg_write(MPT_HIM, MPT_HIM_DIM | MPT_HIM_RIM);
    for (int i = 0; i < 5; i++)
        reg_write(MPT_WRITE_SEQ, keys[i]);
    reg_write(MPT_DIAG, MPT_DIAG_RESET);
    for (int spin = 0; spin < 100000; spin++) {
        if (reg_read(MPT_DIAG) & MPT_DIAG_RESET)
            continue;
        u32 state = ioc_state();
        if (state == MPT_STATE_READY || state == 0)
            break;
    }
    reg_write(MPT_DOORBELL, MPT_FN_MU_RESET << 24);
    for (int spin = 0; spin < 100000; spin++) {
        u32 state = ioc_state();
        if (state == MPT_STATE_READY || state == 0)
            return;
    }
}

/* Send one request through the doorbell and copy the 16-bit reply. */
static int handshake(const void *request, u32 bytes, u8 *reply, u32 reply_cap)
{
    u32 words = bytes / 4;
    const u32 *req = request;
    if (!words || (bytes & 3u))
        return -1;
    reg_write(MPT_HIS, 0xFFFFFFFFu);
    reg_write(MPT_DOORBELL, (MPT_FN_HANDSHAKE << 24) | (words << 16));
    if (reg_read(MPT_HIS) & MPT_HIS_DOORBELL)
        reg_write(MPT_HIS, 0xFFFFFFFFu);
    for (u32 i = 0; i < words; i++) {
        for (int spin = 0; spin < 100000; spin++) {
            if ((reg_read(MPT_HIS) & MPT_HIS_IOP_DOORBELL) == 0)
                break;
        }
        reg_write(MPT_DOORBELL, req[i]);
        if (reg_read(MPT_HIS) & MPT_HIS_DOORBELL)
            reg_write(MPT_HIS, 0xFFFFFFFFu);
    }

    u16 piece[96];
    u32 count = 0;
    while (count < 96) {
        u32 door = reg_read(MPT_DOORBELL);
        if ((door & MPT_DOORBELL_ACTIVE) == 0)
            break;
        piece[count++] = (u16)door;
        reg_write(MPT_HIS, 0xFFFFFFFFu);
    }
    if (count < 2)
        return -1;
    /* Real HBAs prefix the reply with its length. QEMU's mptsas returns
     * the reply body directly. Keep whichever layout puts Function at
     * byte 3. */
    u32 start = 0;
    if (count >= 4) {
        u8 function = (u8)(piece[1] >> 8);
        if (function != ((const u8 *)request)[3] && piece[0] < 64 &&
            count > piece[0])
            start = 1;
    }
    u32 stored = 0;
    for (u32 i = start; i < count && stored + 1 < reply_cap; i++) {
        reply[stored++] = (u8)piece[i];
        reply[stored++] = (u8)(piece[i] >> 8);
    }
    return stored >= 4 && reply[3] == ((const u8 *)request)[3] ? 0 : -1;
}

/* Doorbell request with Function at byte 3 and no payload. */
static int handshake_simple(u8 function)
{
    u8 request[16];
    u8 reply[128];
    buffer_zero(request, sizeof(request));
    request[3] = function;
    return handshake(request, sizeof(request), reply, sizeof(reply));
}

/* IOCInit: host driver, 16 targets, 128-byte reply frames, frames below 4 GiB. */
static int ioc_init(void)
{
    u8 request[64];
    u8 reply[128];
    buffer_zero(request, sizeof(request));
    request[0] = MPT_WHOINIT_HOST;
    request[3] = MPT_FN_IOC_INIT;
    request[5] = MPT_MAX_TARGETS;
    request[6] = 1;
    request[0x0C] = 128;
    request[0x24] = 0x05;
    request[0x25] = 0x01;
    if (handshake(request, sizeof(request), reply, sizeof(reply)) != 0)
        return -1;
    return ioc_state() == MPT_STATE_OPERATIONAL ||
                   ioc_state() == MPT_STATE_READY
               ? 0
               : -1;
}

/* Give the IOC empty reply frames. An address reply consumes one. */
static void post_reply_frames(void)
{
    for (u32 i = 0; i < 8; i++)
        reg_write(MPT_REPLY, (u32)(g_reply_phys + i * MPT_FRAME));
}

/* Wait until the reply FIFO has a completion for this message context. */
static int poll_reply(u32 context)
{
    for (int spin = 0; spin < 200000; spin++) {
        u32 door = reg_read(MPT_DOORBELL);
        if ((door & MPT_STATE_MASK) == MPT_STATE_FAULT)
            return -1;
        u32 fifo = reg_read(MPT_REPLY);
        if (fifo == 0xFFFFFFFFu)
            continue;
        if ((fifo & MPT_ADDRESS_REPLY) == 0) {
            g_last_scsi = 0;
            return fifo == context ? 0 : -1;
        }
        u32 phys = (fifo & ~MPT_ADDRESS_REPLY) << 1;
        u8 scsi_status = 0xFFu;
        u16 status = 0xFFFFu;
        if (phys) {
            scsi_status = *(volatile u8 *)(uintptr_t)(phys + 0x0C);
            status = *(volatile u16 *)(uintptr_t)(phys + 0x0E);
        }
        reg_write(MPT_REPLY, phys);
        g_last_scsi = scsi_status;
        /* 0x0045 is DATA_UNDERRUN. QEMU reports it whenever the device
         * transfers fewer bytes than requested; a good SCSI status still
         * means the buffer holds the reply. */
        u16 code = status & 0x7FFFu;
        if (scsi_status == 0 && (code == 0 || code == 0x0045))
            return 0;
        return -1;
    }
    return -1;
}

/* Post one SCSI I/O request and wait for its reply. */
static int scsi_io(u8 target, const u8 *cdb, u8 cdb_len, u32 control,
                   void *data, u32 length, int write)
{
    u8 *frame = g_request;
    buffer_zero(frame, MPT_FRAME);
    frame[0] = target;
    frame[3] = MPT_FN_SCSI_IO;
    frame[4] = cdb_len;
    frame[5] = 32;
    g_context = g_context == 0x1FFFFFFFu ? 1 : g_context + 1;
    *(u32 *)(frame + 8) = g_context;
    for (u8 i = 0; i < cdb_len && i < 16; i++)
        frame[0x18 + i] = cdb[i];
    *(u32 *)(frame + 0x14) = control;
    *(u32 *)(frame + 0x28) = length;
    *(u32 *)(frame + 0x2C) = (u32)g_sense_phys;
    if (length) {
        u32 flags = MPT_SGE_LAST | MPT_SGE_EOB | MPT_SGE_SIMPLE | MPT_SGE_EOL;
        if (write)
            flags |= MPT_SGE_OUT;
        *(u32 *)(frame + 0x30) = (flags << 24) | length;
        *(u32 *)(frame + 0x34) = (u32)g_data_phys;
        if (write) {
            const u8 *source = data;
            for (u32 i = 0; i < length; i++)
                g_data[i] = source[i];
        } else {
            buffer_zero(g_data, length);
        }
    }
    __sync_synchronize();
    reg_write(MPT_REQ_POST, (u32)g_request_phys);
    if (poll_reply(g_context) != 0) {
        /* Reset leaves a unit-attention sense. Autosense delivers it once;
         * the same command then succeeds. */
        u8 key = (*(volatile u8 *)(uintptr_t)(g_sense_phys + 2)) & 0x0Fu;
        if (g_last_scsi != 2 || key != 6)
            return -1;
        reg_write(MPT_REQ_POST, (u32)g_request_phys);
        if (poll_reply(g_context) != 0)
            return -1;
    }
    if (length && !write && data) {
        u8 *destination = data;
        for (u32 i = 0; i < length; i++)
            destination[i] = g_data[i];
    }
    return 0;
}

/* Copy one INQUIRY field into the model, skipping a repeated vendor. */
static void model_from_inquiry(const u8 *inquiry, char *model)
{
    char vendor[9];
    char product[17];
    int n = 0;
    for (int i = 0; i < 8; i++) {
        char c = (char)inquiry[8 + i];
        vendor[n++] = c >= 32 && c < 127 ? c : ' ';
    }
    while (n > 0 && vendor[n - 1] == ' ')
        n--;
    vendor[n] = 0;
    n = 0;
    for (int i = 0; i < 16; i++) {
        char c = (char)inquiry[16 + i];
        product[n++] = c >= 32 && c < 127 ? c : ' ';
    }
    while (n > 0 && product[n - 1] == ' ')
        n--;
    product[n] = 0;
    int same = vendor[0] && product[0];
    for (int i = 0; same && vendor[i]; i++)
        same = product[i] == vendor[i];
    const char *text = product[0] && same ? product
                       : product[0] && vendor[0] ? 0
                       : product[0] ? product
                       : vendor;
    if (!text) {
        int at = 0;
        for (int i = 0; vendor[i] && at < 46; i++)
            model[at++] = vendor[i];
        if (at < 46)
            model[at++] = ' ';
        for (int i = 0; product[i] && at < 47; i++)
            model[at++] = product[i];
        model[at] = 0;
        return;
    }
    int at = 0;
    for (int i = 0; text[i] && at < 47; i++)
        model[at++] = text[i];
    model[at] = 0;
    if (!model[0]) {
        model[0] = 's';
        model[1] = 'c';
        model[2] = 's';
        model[3] = 'i';
        model[4] = 0;
    }
}

/* INQUIRY plus READ CAPACITY(10) for one target. */
static int probe_target(u8 target)
{
    u8 inquiry[36];
    u8 cdb[16];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x12;
    cdb[4] = sizeof(inquiry);
    if (scsi_io(target, cdb, 6, MPT_CTL_READ, inquiry, sizeof(inquiry), 0) !=
        0)
        return -1;
    if ((inquiry[0] & 0xE0u) != 0 || (inquiry[0] & 0x1Fu) != 0)
        return -1;
    u8 capacity[8];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x25;
    if (scsi_io(target, cdb, 10, MPT_CTL_READ, capacity, sizeof(capacity),
                0) != 0)
        return -1;
    u32 last = ((u32)capacity[0] << 24) | ((u32)capacity[1] << 16) |
               ((u32)capacity[2] << 8) | capacity[3];
    u32 block = ((u32)capacity[4] << 24) | ((u32)capacity[5] << 16) |
                ((u32)capacity[6] << 8) | capacity[7];
    if (block != MPT_SECTOR || last == 0xFFFFFFFFu)
        return -1;
    struct mpt_disk *disk = &g_disks[g_disk_count];
    disk->target = target;
    disk->sectors = (u64)last + 1;
    model_from_inquiry(inquiry, disk->model);
    return 0;
}

/* Bring up one Fusion-MPT HBA and remember its direct-access disks. */
int mpt_scsi_init(void)
{
    g_disk_count = 0;
    g_ready = 0;
    g_context = 0;
    if (find_controller() != 0)
        return -1;
    console_write("[mpt] controller ready\n");
    reset_ioc();
    if (handshake_simple(MPT_FN_IOC_FACTS) != 0) {
        console_write("[mpt] IOC facts failed\n");
        return -1;
    }
    if (ioc_init() != 0) {
        console_write("[mpt] IOC init failed\n");
        return -1;
    }
    if (handshake_simple(MPT_FN_PORT_ENABLE) != 0) {
        console_write("[mpt] port enable failed\n");
        return -1;
    }
    g_request_phys = pmm_alloc_page();
    g_reply_phys = pmm_alloc_page();
    g_data_phys = pmm_alloc_page();
    g_sense_phys = pmm_alloc_page();
    if (!g_request_phys || !g_reply_phys || !g_data_phys || !g_sense_phys)
        return -1;
    g_request = (u8 *)(uintptr_t)g_request_phys;
    g_data = (u8 *)(uintptr_t)g_data_phys;
    buffer_zero((void *)(uintptr_t)g_reply_phys, 4096);
    buffer_zero((void *)(uintptr_t)g_sense_phys, 4096);
    post_reply_frames();
    for (u8 target = 0; target < MPT_MAX_TARGETS && g_disk_count < MPT_MAX_DISKS;
         target++) {
        if (probe_target(target) != 0)
            continue;
        console_write("[mpt] ");
        console_write(g_disks[g_disk_count].model);
        console_write(" target ");
        console_write_dec(target);
        console_write(" sectors ");
        console_write_dec((u32)g_disks[g_disk_count].sectors);
        console_write("\n");
        g_disk_count++;
    }
    g_ready = g_disk_count > 0;
    return g_ready ? 0 : -1;
}

int mpt_scsi_disk_count(void)
{
    return g_disk_count;
}

u64 mpt_scsi_disk_sectors(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return 0;
    return g_disks[disk].sectors;
}

int mpt_scsi_disk_port(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return -1;
    return g_disks[disk].target;
}

const char *mpt_scsi_disk_model(int disk)
{
    if (disk < 0 || disk >= g_disk_count)
        return "scsi";
    return g_disks[disk].model;
}

/* Move up to one page per SCSI command. The block service asks for at most
 * eight sectors. */
static int transfer(int disk, u64 lba, u32 count, void *buffer, int write)
{
    if (!g_ready || disk < 0 || disk >= g_disk_count || !buffer)
        return -1;
    u8 *bytes = buffer;
    while (count) {
        u32 chunk = count > 8 ? 8 : count;
        if (lba + chunk > g_disks[disk].sectors || lba > 0xFFFFFFFFu)
            return -1;
        u8 cdb[16];
        buffer_zero(cdb, sizeof(cdb));
        cdb[0] = write ? 0x2A : 0x28;
        cdb[2] = (u8)(lba >> 24);
        cdb[3] = (u8)(lba >> 16);
        cdb[4] = (u8)(lba >> 8);
        cdb[5] = (u8)lba;
        cdb[7] = (u8)(chunk >> 8);
        cdb[8] = (u8)chunk;
        if (scsi_io(g_disks[disk].target, cdb, 10,
                    write ? MPT_CTL_WRITE : MPT_CTL_READ, bytes,
                    chunk * MPT_SECTOR, write) != 0)
            return -1;
        bytes += chunk * MPT_SECTOR;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

int mpt_scsi_disk_read(int disk, u64 lba, u32 count, void *buffer)
{
    return transfer(disk, lba, count, buffer, 0);
}

int mpt_scsi_disk_write(int disk, u64 lba, u32 count, const void *buffer)
{
    return transfer(disk, lba, count, (void *)buffer, 1);
}

int mpt_scsi_disk_flush(int disk)
{
    if (!g_ready || disk < 0 || disk >= g_disk_count)
        return -1;
    u8 cdb[16];
    buffer_zero(cdb, sizeof(cdb));
    cdb[0] = 0x35;
    return scsi_io(g_disks[disk].target, cdb, 10, 0, 0, 0, 0);
}
