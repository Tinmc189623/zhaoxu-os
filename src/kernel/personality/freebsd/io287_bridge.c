/*
 * Zhaoxu OS - FreeBSD personality device bridge over IO/287.
 *
 * Rule 51 keeps hardware ownership in IO/287.  This file is the personality
 * side: it registers two drivers (block and display) with the IO/287 client
 * API, and IO/287 matches them against published PCI nodes and calls back
 * with the node id.  Each callback creates a personality-owned device entry,
 * reads its resources through the node and drives the node's power state.
 *
 * It runs before mi_startup(), so it uses direct COM1 output: the core's log
 * ring is drained by the Ring3 driver service, which starts later.
 *
 * Compiled inside the FreeBSD 15.1 tree with _KERNEL defined.
 */
#include <sys/param.h>
#include <sys/types.h>
#include <sys/systm.h>
#include <machine/cpufunc.h>

#include "core_abi.h"
#include "io287_bridge.h"

#define BRIDGE_MAX_DEVICES 32

/* enum io287_class in the core header; mirrored here because the BSD build
 * does not include the C++ framework's private tree. */
#define ZX_CLASS_BLOCK 2
#define ZX_CLASS_NETWORK 3
#define ZX_CLASS_DISPLAY 4
#define ZX_CLASS_INPUT 5
#define ZX_CLASS_SERIAL 6

struct bridge_device {
    zx_u32 id;
    zx_u32 class_id;
    zx_u32 vendor;
    zx_u32 device;
    zx_u32 bar_count;
    zx_u32 irq_line;
    zx_u32 power;
    zx_u32 opened;
    char name[32];
};

static const struct zx_io287_ops *bridge_ops;
static struct bridge_device bridge_devices[BRIDGE_MAX_DEVICES];
static zx_u32 bridge_count;

static void bridge_putc(char c)
{
	while ((inb(0x3F8 + 5) & 0x20) == 0)
		;
	outb(0x3F8, (uint8_t)c);
}

static void bridge_text(const char *text)
{
	while (*text)
		bridge_putc(*text++);
}

static void bridge_hex32(zx_u32 value)
{
	static const char hex[] = "0123456789abcdef";

	bridge_putc('0');
	bridge_putc('x');
	for (int shift = 28; shift >= 0; shift -= 4)
		bridge_putc(hex[(value >> shift) & 0xF]);
}

static void bridge_dec(zx_u32 value)
{
	char digits[12];
	int count = 0;

	if (value == 0) {
		bridge_putc('0');
		return;
	}
	while (value != 0) {
		digits[count++] = (char)('0' + value % 10);
		value /= 10;
	}
	while (count > 0)
		bridge_putc(digits[--count]);
}

/* Copy the NUL-terminated node name out of the ABI's fixed buffer. */
static void bridge_name(struct zx_io287_info *info, char *out, int capacity)
{
	int i = 0;

	while (i + 1 < capacity && info->name[i] != 0) {
		out[i] = info->name[i];
		i++;
	}
	out[i] = 0;
}

/* IO/287 called back with a matched node: create and drive the device. */
static int bridge_start(zx_u32 id, void *context)
{
	struct zx_io287_info info;
	struct bridge_device *device;

	(void)context;
	if (bridge_ops == NULL || bridge_ops->info == NULL)
		return -1;
	if (bridge_ops->info(id, &info) != 0)
		return -1;
	if (bridge_count >= BRIDGE_MAX_DEVICES)
		return -1;

	device = &bridge_devices[bridge_count];
	device->id = id;
	device->class_id = info.class_id;
	device->vendor = info.vendor;
	device->device = info.device;
	device->bar_count = info.bar_count;
	device->irq_line = info.irq_line;
	device->power = 0;
	device->opened = 0;
	bridge_name(&info, device->name, sizeof(device->name));

	/* Drive the node through the framework: power on and keep the state. */
	if (bridge_ops->set_power_state != NULL &&
	    bridge_ops->set_power_state(id, 0) == 0)
		device->power = 1;
	bridge_count++;

	bridge_text("BSDDEV ");
	bridge_text(device->name);
	bridge_text(" class ");
	bridge_dec(info.class_id);
	bridge_text(" id ");
	bridge_hex32(info.vendor);
	bridge_putc(':');
	bridge_hex32(info.device);
	bridge_text(" bars ");
	bridge_dec(info.bar_count);
	bridge_text(" irq ");
	bridge_dec(info.irq_line);
	bridge_text(" power ");
	bridge_dec(device->power);
	bridge_text("\n");
	return 0;
}

static void bridge_stop(zx_u32 id, void *context)
{
	(void)context;
	for (zx_u32 i = 0; i < bridge_count; i++) {
		if (bridge_devices[i].id != id)
			continue;
		if (bridge_devices[i].opened && bridge_ops->close != NULL)
			bridge_ops->close(id, bridge_devices[i].class_id);
		bridge_devices[i].opened = 0;
		bridge_devices[i].power = 0;
	}
	bridge_text("BSDDEV stop id ");
	bridge_hex32(id);
	bridge_text("\n");
}

int zx_io287_bridge_attach(const struct zx_io287_ops *ops)
{
	int block_slot;
	int display_slot;
	int network_slot;
	int serial_slot;
	int input_slot;
	int started;

	if (ops == NULL || ops->register_client == NULL || ops->probe == NULL)
		return -1;
	bridge_ops = ops;

	bridge_text("BSDBRG register block/display/network/serial/input\n");
	block_slot = ops->register_client("bsd-block", ZX_CLASS_BLOCK,
	    bridge_start, bridge_stop, NULL);
	display_slot = ops->register_client("bsd-display", ZX_CLASS_DISPLAY,
	    bridge_start, bridge_stop, NULL);
	network_slot = ops->register_client("bsd-network", ZX_CLASS_NETWORK,
	    bridge_start, bridge_stop, NULL);
	serial_slot = ops->register_client("bsd-serial", ZX_CLASS_SERIAL,
	    bridge_start, bridge_stop, NULL);
	input_slot = ops->register_client("bsd-input", ZX_CLASS_INPUT,
	    bridge_start, bridge_stop, NULL);
	if (block_slot < 0 && display_slot < 0 && network_slot < 0 &&
	    serial_slot < 0 && input_slot < 0)
		return -1;

	started = ops->probe();
	/* IOService::open runs after matching: a start callback observes the
	 * node as MATCHED, so it cannot open itself. */
	if (ops->open != NULL) {
		for (zx_u32 i = 0; i < bridge_count; i++) {
			if (ops->open(bridge_devices[i].id,
			              bridge_devices[i].class_id) == 0)
				bridge_devices[i].opened = 1;
		}
	}
	bridge_text("BSDBRG attached ");
	bridge_dec((zx_u32)started);
	bridge_text(" node(s), table ");
	bridge_dec(bridge_count);
	bridge_text("\n");
	return started;
}

zx_u32 zx_io287_bridge_count(void)
{
	return bridge_count;
}
