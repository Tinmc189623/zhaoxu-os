/*
 * Zhaoxu OS - IO/287 PCI bus provider.
 *
 * Mechanism #1 configuration cycles (0xCF8/0xCFC) enumerate every bus,
 * device and function once at init.  Each function becomes an IO/287 node
 * under the "pci" bus node with its identity, decoded BARs (base and size),
 * interrupt line and MSI/MSI-X capability bits already filled in, so a
 * driver or the FreeBSD newbus bridge never re-reads configuration space to
 * discover resources.  ECAM is a later backend; the registry does not care
 * which one produced the node.
 */
#include <io.h>
#include <io287.h>
#include <types.h>

#include "internal.h"

extern "C" int kprintf(const char *format, ...);

#define PCI_CONFIG_ADDRESS 0xCF8
#define PCI_CONFIG_DATA 0xCFC
#define PCI_BAR_COUNT 6
#define PCI_CAP_MSI 0x05
#define PCI_CAP_MSIX 0x11
#define PCI_STATUS_CAP_LIST 0x0010u

static u32 g_pci_bus_node = IO287_NONE;

/* ACPI MCFG: the firmware's memory-mapped configuration window.  When it
 * exists, every access goes through ECAM, so devices behind PCIe bridges on
 * secondary buses are visible; without it the provider falls back to the
 * legacy 0xCF8/0xCFC pair, which only guarantees bus 0. */
static u64 g_ecam_base;
static u32 g_ecam_first_bus;
static u32 g_ecam_last_bus;
static u32 g_ecam_active;

/* One aligned 32-bit configuration dword through mechanism #1. */
static u32 cf8_read32(u32 bus, u32 slot, u32 function, u32 offset)
{
    u32 address = 0x80000000u | ((bus & 0xFF) << 16) |
                  ((slot & 0x1F) << 11) | ((function & 7) << 8) |
                  (offset & 0xFC);
    outl(PCI_CONFIG_ADDRESS, address);
    return inl(PCI_CONFIG_DATA | (offset & 3));
}

/* BAR sizing writes all-ones and restores the original value; the cycle must
 * be a dword write to an aligned address. */
static void cf8_write32(u32 bus, u32 slot, u32 function, u32 offset,
                        u32 value)
{
    u32 address = 0x80000000u | ((bus & 0xFF) << 16) |
                  ((slot & 0x1F) << 11) | ((function & 7) << 8) |
                  (offset & 0xFC);
    outl(PCI_CONFIG_ADDRESS, address);
    outl(PCI_CONFIG_DATA | (offset & 3), value);
}

/* ECAM: base + (bus << 20) + (slot << 15) + (function << 12) + offset. */
static u32 ecam_read32(u32 bus, u32 slot, u32 function, u32 offset)
{
    u64 address = g_ecam_base + ((u64)(bus - g_ecam_first_bus) << 20) +
                  ((u64)slot << 15) + ((u64)function << 12) +
                  (offset & 0xFFCu);
    return *(volatile u32 *)(uintptr_t)address;
}

static void ecam_write32(u32 bus, u32 slot, u32 function, u32 offset,
                         u32 value)
{
    u64 address = g_ecam_base + ((u64)(bus - g_ecam_first_bus) << 20) +
                  ((u64)slot << 15) + ((u64)function << 12) +
                  (offset & 0xFFCu);
    *(volatile u32 *)(uintptr_t)address = value;
}

static int ecam_covers(u32 bus)
{
    return g_ecam_active && bus >= g_ecam_first_bus &&
           bus <= g_ecam_last_bus;
}

static u32 config_read32(u32 bus, u32 slot, u32 function, u32 offset)
{
    if (ecam_covers(bus))
        return ecam_read32(bus, slot, function, offset);
    return cf8_read32(bus, slot, function, offset);
}

static void config_write32(u32 bus, u32 slot, u32 function, u32 offset,
                           u32 value)
{
    if (ecam_covers(bus))
        ecam_write32(bus, slot, function, offset, value);
    else
        cf8_write32(bus, slot, function, offset, value);
}

/* Compare a physical ACPI signature without assuming the buffer alignment. */
static int signature_at(u64 address, const char *want)
{
    const volatile char *bytes = (const volatile char *)(uintptr_t)address;
    for (int i = 0; i < 4; i++)
        if (bytes[i] != want[i])
            return 0;
    return 1;
}

/* Append an unsigned decimal number; returns the new end pointer. */
static char *append_dec(char *out, u32 value)
{
    char digits[10];
    int count = 0;
    if (!value) {
        *out++ = '0';
        return out;
    }
    while (value) {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (count)
        *out++ = digits[--count];
    return out;
}

/* Append four lowercase hex digits. */
static char *append_hex4(char *out, u32 value)
{
    static const char hex[] = "0123456789abcdef";
    for (int shift = 12; shift >= 0; shift -= 4)
        *out++ = hex[(value >> shift) & 0xF];
    return out;
}

/* Driver family from the PCI base class. */
static u32 class_id_for(u32 class_code)
{
    switch ((class_code >> 16) & 0xFF) {
    case 0x01:  /* mass storage controller */
        return IO287_CLASS_BLOCK;
    case 0x02:  /* network controller */
        return IO287_CLASS_NETWORK;
    case 0x03:  /* display controller */
        return IO287_CLASS_DISPLAY;
    case 0x06:  /* bridge / host bridge */
    case 0x08:  /* base system peripheral */
    case 0x0C:  /* serial bus controller */
        return IO287_CLASS_BUS;
    case 0x07:  /* simple communication controller */
        return IO287_CLASS_SERIAL;
    default:
        return IO287_CLASS_OTHER;
    }
}

/* Decode one BAR pair.  Returns the number of dwords consumed (1 or 2). */
static u32 read_bar(u32 bus, u32 slot, u32 function, u32 index,
                    struct io287_resource *out)
{
    u32 offset = 0x10 + index * 4;
    u32 original = config_read32(bus, slot, function, offset);
    out->base = 0;
    out->size = 0;
    out->flags = 0;
    out->reserved = 0;
    if (original == 0 || original == 0xFFFFFFFFu)
        return 1;

    if (original & 1) {
        /* I/O port BAR: bit 0 is set, the address occupies the upper bits. */
        config_write32(bus, slot, function, offset, 0xFFFFFFFFu);
        u32 mask = config_read32(bus, slot, function, offset) & ~0x3u;
        config_write32(bus, slot, function, offset, original);
        if (mask) {
            out->size = (~(u64)mask + 1) & 0xFFFFu;
            out->base = original & ~0x3u;
        }
        out->flags = IO287_RES_IO;
        return 1;
    }

    u32 type = (original >> 1) & 0x3u;
    if (type == 0x2 && index + 1 < PCI_BAR_COUNT) {
        /* 64-bit memory BAR: lower and upper dword form one address. */
        u32 upper = config_read32(bus, slot, function, offset + 4);
        config_write32(bus, slot, function, offset, 0xFFFFFFFFu);
        u32 mask_low = config_read32(bus, slot, function, offset);
        config_write32(bus, slot, function, offset, original);
        config_write32(bus, slot, function, offset + 4, 0xFFFFFFFFu);
        u32 mask_high = config_read32(bus, slot, function, offset + 4);
        config_write32(bus, slot, function, offset + 4, upper);

        u64 mask = ((u64)mask_high << 32) | (u64)(mask_low & ~0xFu);
        if (mask) {
            out->size = ~mask + 1;
            out->base = ((u64)(upper & ~0xFu) << 32) |
                        (u64)(original & ~0xFu);
        }
        out->flags = IO287_RES_64BIT;
        if ((original >> 3) & 1)
            out->flags |= IO287_RES_PREFETCH;
        return 2;
    }

    /* 32-bit memory BAR. */
    if (type == 0x0) {
        config_write32(bus, slot, function, offset, 0xFFFFFFFFu);
        u32 mask = config_read32(bus, slot, function, offset) & ~0xFu;
        config_write32(bus, slot, function, offset, original);
        if (mask) {
            out->size = (~(u64)mask + 1) & 0xFFFFFFFFu;
            out->base = original & ~0xFu;
        }
        if ((original >> 3) & 1)
            out->flags |= IO287_RES_PREFETCH;
    }
    return 1;
}

/* Walk the capability list for MSI and MSI-X. */
static void scan_capabilities(u32 bus, u32 slot, u32 function,
                              struct io287_irq *irq)
{
    u32 status = config_read32(bus, slot, function, 0x04) >> 16;
    if (!(status & PCI_STATUS_CAP_LIST))
        return;

    u32 capability = config_read32(bus, slot, function, 0x34) & 0xFCu;
    for (int guard = 0; capability >= 0x40 && guard < 48; guard++) {
        u32 header = config_read32(bus, slot, function, capability);
        u32 id = header & 0xFFu;
        if (id == PCI_CAP_MSI)
            irq->msi = 1;
        else if (id == PCI_CAP_MSIX)
            irq->msix = 1;
        u32 next = (header >> 8) & 0xFCu;
        if (next == 0 || next == capability)
            break;
        capability = next;
    }
}

/* Register one function of one PCI device. */
static void add_function(u32 bus, u32 slot, u32 function, u32 id,
                         u32 class_code)
{
    char name[IO287_NAME_MAX];
    char compatible[IO287_TEXT_MAX];
    char *p = name;
    *p++ = 'p';
    *p++ = 'c';
    *p++ = 'i';
    p = append_dec(p, bus);
    *p++ = ':';
    p = append_dec(p, slot);
    *p++ = '.';
    p = append_dec(p, function);
    *p = 0;

    u32 parent = g_pci_bus_node != IO287_NONE ? g_pci_bus_node : 0;
    u32 node = io287_add_device(name, parent, IO287_BUS_PCI, bus, slot,
                                function, id & 0xFFFFu, id >> 16, class_code);
    if (node == IO287_NONE)
        return;

    u32 header_type = (config_read32(bus, slot, function, 0x0C) >> 16) & 0xFFu;
    u32 class_revision = config_read32(bus, slot, function, 0x08);
    u32 revision = class_revision & 0xFFu;
    u32 prog_if = (class_revision >> 8) & 0xFFu;
    u32 subsystem_vendor = 0;
    u32 subsystem_device = 0;
    if ((header_type & 0x7Fu) == 0) {
        u32 subsystem = config_read32(bus, slot, function, 0x2C);
        subsystem_vendor = subsystem & 0xFFFFu;
        subsystem_device = subsystem >> 16;
    }
    io287_device_identity(node, revision, prog_if, subsystem_vendor,
                          subsystem_device);
    io287_device_class(node, class_id_for(class_code));

    u32 bar_limit = (header_type & 0x7Fu) == 1 ? 2 : PCI_BAR_COUNT;
    for (u32 index = 0; index < bar_limit;) {
        struct io287_resource resource;
        u32 consumed = read_bar(bus, slot, function, index, &resource);
        if (resource.size || resource.base)
            io287_device_bar(node, index, &resource);
        index += consumed;
    }

    struct io287_irq irq;
    u32 line_register = config_read32(bus, slot, function, 0x3C);
    irq.line = line_register & 0xFFu;
    irq.pin = (line_register >> 8) & 0xFFu;
    irq.msi = 0;
    irq.msix = 0;
    scan_capabilities(bus, slot, function, &irq);
    io287_device_irq(node, &irq);

    io287_device_prop_u64(node, "vendor", id & 0xFFFFu);
    io287_device_prop_u64(node, "device", id >> 16);
    io287_device_prop_u64(node, "class", class_code);
    io287_device_prop_u64(node, "revision", revision);
    io287_device_prop_u64(node, "prog_if", prog_if);
    io287_device_prop_u64(node, "subsystem_vendor", subsystem_vendor);
    io287_device_prop_u64(node, "subsystem_device", subsystem_device);

    char *c = compatible;
    *c++ = 'p';
    *c++ = 'c';
    *c++ = 'i';
    *c++ = ',';
    c = append_hex4(c, id & 0xFFFFu);
    *c++ = ',';
    c = append_hex4(c, id >> 16);
    *c = 0;
    io287_device_prop_text(node, "compatible", compatible);

    io287_device_publish(node);
}

/* Unaligned little-endian reads from an identity-mapped ACPI table. */
static u32 read32_at(u64 address)
{
    const volatile u8 *p = (const volatile u8 *)(uintptr_t)address;
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) |
           ((u32)p[3] << 24);
}

static u64 read64_at(u64 address)
{
    return (u64)read32_at(address) | ((u64)read32_at(address + 4) << 32);
}

/* Parse the RSDP -> XSDT/RSDT -> MCFG chain once.  Any table beyond the
 * identity limit is ignored: the provider never maps ACPI memory itself. */
void io287_pci_configure(u64 rsdp)
{
    g_ecam_active = 0;
    g_ecam_base = 0;
    if (!rsdp || rsdp >= 64ULL * 1024 * 1024 * 1024ULL ||
        !signature_at(rsdp, "RSD "))
        return;

    u8 revision = *(volatile u8 *)(uintptr_t)(rsdp + 15);
    u64 root = 0;
    u32 entry_size = 8;
    if (revision >= 2) {
        root = read64_at(rsdp + 24);
    } else {
        root = read32_at(rsdp + 16);
        entry_size = 4;
    }
    if (!root || root >= 64ULL * 1024 * 1024 * 1024ULL)
        return;
    int xsdt = signature_at(root, "XSDT");
    if (!xsdt && !signature_at(root, "RSDT"))
        return;

    u32 length = read32_at(root + 4);
    if (length < 36 || length > 1024 * 1024)
        return;
    u32 count = (length - 36) / entry_size;
    for (u32 i = 0; i < count && i < 256; i++) {
        u64 table = entry_size == 8
                        ? read64_at(root + 36 + (u64)i * 8)
                        : read32_at(root + 36 + (u64)i * 4);
        if (!table || table >= 64ULL * 1024 * 1024 * 1024ULL ||
            !signature_at(table, "MCFG"))
            continue;
        u32 table_length = read32_at(table + 4);
        if (table_length < 60 || table_length > 1024 * 1024)
            continue;
        for (u32 offset = 44; offset + 16 <= table_length; offset += 16) {
            u64 base = read64_at(table + offset);
            u32 first = *(volatile u8 *)(uintptr_t)(table + offset + 10);
            u32 last = *(volatile u8 *)(uintptr_t)(table + offset + 11);
            if (!base || last < first)
                continue;
            u64 span = ((u64)(last - first + 1)) << 20;
            if (base + span > 64ULL * 1024 * 1024 * 1024ULL)
                continue;
            g_ecam_base = base;
            g_ecam_first_bus = first;
            g_ecam_last_bus = last;
            g_ecam_active = 1;
            kprintf("[io287] ECAM %llx bus %u..%u\n",
                    (unsigned long long)base, first, last);
            return;
        }
    }
}

void io287_pci_reset(void)
{
    g_pci_bus_node = IO287_NONE;
}

void io287_pci_enumerate(void)
{
    /* One bus node keeps the tree root -> pci -> function, so the FreeBSD
     * bridge can attach a newbus bus at the "pci" node instead of the root. */
    if (g_pci_bus_node == IO287_NONE) {
        g_pci_bus_node = io287_add_device("pci", 0, IO287_BUS_ROOT, 0, 0, 0,
                                          0, 0, 0);
        if (g_pci_bus_node != IO287_NONE) {
            io287_device_class(g_pci_bus_node, IO287_CLASS_BUS);
            io287_device_prop_text(g_pci_bus_node, "compatible", "pci");
            io287_device_prop_text(g_pci_bus_node, "service", "io287-pci");
            io287_device_publish(g_pci_bus_node);
            io287_device_start_service(g_pci_bus_node);
        }
    }

    for (u32 bus = 0; bus < 256; bus++) {
        for (u32 slot = 0; slot < 32; slot++) {
            u32 id = config_read32(bus, slot, 0, 0x00);
            if (id == 0xFFFFFFFFu || (id & 0xFFFFu) == 0xFFFFu)
                continue;

            u32 header = (config_read32(bus, slot, 0, 0x0C) >> 16) & 0xFFu;
            u32 functions = (header & 0x80u) ? 8u : 1u;
            for (u32 function = 0; function < functions; function++) {
                u32 function_id = function
                                       ? config_read32(bus, slot, function, 0)
                                       : id;
                if ((function_id & 0xFFFFu) == 0xFFFFu)
                    continue;
                u32 class_code =
                    config_read32(bus, slot, function, 0x08) >> 8;
                add_function(bus, slot, function, function_id, class_code);
            }
        }
    }
}
