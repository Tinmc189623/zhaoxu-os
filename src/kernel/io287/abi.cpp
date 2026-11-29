/*
 * Zhaoxu OS - IO/287 C ABI for the OS_5P personality and kexts.
 *
 * The FreeBSD personality must not probe PCI or walk IO/287's private
 * registry layout.  This file publishes the versioned zx_io287_ops table in
 * core_abi.h; every entry is a thin, lock-correct wrapper over the public
 * io287_ API.
 */
#include <io287.h>
#include <personality/freebsd/core_abi.h>
#include <types.h>

static void abi_copy(char *dst, u32 capacity, const char *src)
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

static zx_u32 abi_count(void)
{
    return (zx_u32)io287_device_count();
}

static int abi_info(zx_u32 index, struct zx_io287_info *out)
{
    struct io287_device *dev = io287_device_at((u32)index);
    if (!dev || !out)
        return -1;

    u8 *bytes = (u8 *)out;
    for (u32 i = 0; i < sizeof(*out); i++)
        bytes[i] = 0;

    out->id = dev->id;
    out->parent = dev->parent;
    out->bus_kind = dev->bus_kind;
    out->class_id = dev->class_id;
    out->state = dev->state;
    out->vendor = dev->vendor;
    out->device = dev->device;
    out->class_code = dev->class_code;
    out->revision = dev->revision;
    out->prog_if = dev->prog_if;
    out->subsystem_vendor = dev->subsystem_vendor;
    out->subsystem_device = dev->subsystem_device;
    out->bar_count = dev->bar_count;
    out->irq_line = dev->irq.line;
    out->irq_pin = dev->irq.pin;
    out->msi = dev->irq.msi;
    out->msix = dev->irq.msix;
    abi_copy(out->name, sizeof(out->name), dev->name);

    const char *compatible = io287_get_text(dev, "compatible");
    abi_copy(out->compatible, sizeof(out->compatible), compatible);

    for (u32 i = 0; i < ZX_IO287_MAX_BARS; i++) {
        struct io287_resource resource;
        if (io287_bar(dev, i, &resource) != 0)
            break;
        out->bars[i].base = resource.base;
        out->bars[i].size = resource.size;
        out->bars[i].flags = resource.flags;
        out->bars[i].reserved = 0;
    }
    return 0;
}

static int abi_get_u64(zx_u32 index, const char *name, zx_u64 *value)
{
    struct io287_device *dev = io287_device_at((u32)index);
    return io287_get_u64(dev, name, value);
}

static int abi_get_text(zx_u32 index, const char *name, char *out,
                        zx_u32 capacity)
{
    struct io287_device *dev = io287_device_at((u32)index);
    const char *text = io287_get_text(dev, name);
    if (!text || !out || capacity == 0)
        return -1;
    abi_copy(out, capacity, text);
    return 0;
}

static zx_u32 abi_find_service(const char *service)
{
    struct io287_device *dev = io287_service_named(service);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_first_of_class(zx_u32 class_id)
{
    struct io287_device *dev = io287_first_of_class((u32)class_id);
    return dev ? dev->id : ZX_IO287_NONE;
}

static int abi_set_power_state(zx_u32 index, zx_u32 state)
{
    struct io287_device *dev = io287_device_at((u32)index);
    return io287_set_power_state(dev, (u32)state);
}

/* Personality-side driver slots.  Each slot owns a persistent io287_driver
 * whose callbacks forward to the BSD start/stop function. */
#define ABI_CLIENT_SLOTS 8

struct abi_client {
    struct io287_driver driver;
    struct io287_personality personality;
    zx_io287_start_fn start;
    zx_io287_stop_fn stop;
    void *context;
    u32 class_id;
    u8 used;
    char name[IO287_NAME_MAX];
};

static struct abi_client g_clients[ABI_CLIENT_SLOTS];

static int abi_client_start(u32 slot, struct io287_device *dev)
{
    struct abi_client *client = &g_clients[slot];
    if (!client->used || !dev)
        return -1;
    if (client->class_id && dev->class_id != client->class_id)
        return -1;
    if (client->start)
        return client->start(dev->id, client->context);
    return 0;
}

static void abi_client_stop(u32 slot, struct io287_device *dev)
{
    struct abi_client *client = &g_clients[slot];
    if (!client->used || !dev)
        return;
    if (client->stop)
        client->stop(dev->id, client->context);
}

/* One static trampoline per slot: io287_driver has no private context, and
 * the personality must be able to register more than one client. */
#define ABI_TRAMPOLINES(n)                                                    \
    static int abi_start_##n(struct io287_device *dev)                        \
    {                                                                         \
        return abi_client_start(n, dev);                                      \
    }                                                                         \
    static void abi_stop_##n(struct io287_device *dev)                        \
    {                                                                         \
        abi_client_stop(n, dev);                                              \
    }

ABI_TRAMPOLINES(0)
ABI_TRAMPOLINES(1)
ABI_TRAMPOLINES(2)
ABI_TRAMPOLINES(3)
ABI_TRAMPOLINES(4)
ABI_TRAMPOLINES(5)
ABI_TRAMPOLINES(6)
ABI_TRAMPOLINES(7)

static int (*const g_client_start[ABI_CLIENT_SLOTS])(struct io287_device *) = {
    abi_start_0, abi_start_1, abi_start_2, abi_start_3,
    abi_start_4, abi_start_5, abi_start_6, abi_start_7
};

static void (*const g_client_stop[ABI_CLIENT_SLOTS])(struct io287_device *) = {
    abi_stop_0, abi_stop_1, abi_stop_2, abi_stop_3,
    abi_stop_4, abi_stop_5, abi_stop_6, abi_stop_7
};

static int abi_register_client(const char *name, zx_u32 class_id,
                               zx_io287_start_fn start,
                               zx_io287_stop_fn stop, void *context)
{
    for (u32 slot = 0; slot < ABI_CLIENT_SLOTS; slot++) {
        struct abi_client *client = &g_clients[slot];
        if (client->used)
            continue;
        client->personality.class_mask = 0;
        client->personality.class_value = 0;
        client->personality.vendor = IO287_ANY_ID;
        client->personality.device = IO287_ANY_ID;
        client->personality.class_id = class_id;
        client->personality.priority = 0x100;
        client->personality.compatible = 0;
        client->driver.name = client->name;
        client->driver.personalities = &client->personality;
        client->driver.personality_count = 1;
        client->driver.class_id = class_id;
        client->driver.probe = 0;
        client->driver.start = g_client_start[slot];
        client->driver.stop = g_client_stop[slot];
        client->driver.set_power = 0;
        client->driver.open = 0;
        client->driver.close = 0;
        client->start = start;
        client->stop = stop;
        client->context = context;
        client->class_id = class_id;
        abi_copy(client->name, sizeof(client->name), name);
        if (io287_register_driver(&client->driver) < 0)
            return -1;
        client->used = 1;
        return (int)slot;
    }
    return -1;
}

static int abi_probe(void)
{
    return io287_probe_all();
}

static int abi_open(zx_u32 index, zx_u32 type)
{
    return io287_open(io287_device_at((u32)index), (u32)type);
}

static int abi_close(zx_u32 index, zx_u32 type)
{
    return io287_close(io287_device_at((u32)index), (u32)type);
}

static zx_u32 abi_wait_for_service(const char *service, zx_u32 timeout_ms)
{
    struct io287_device *dev =
        io287_wait_for_service(service, (u32)timeout_ms);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_plane_root(zx_u32 plane)
{
    struct io287_device *dev = io287_plane_root((u32)plane);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_first_child(zx_u32 index, zx_u32 plane)
{
    struct io287_device *dev = io287_device_at((u32)index);
    dev = io287_first_child_of(dev, (u32)plane);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_next_sibling(zx_u32 index, zx_u32 plane)
{
    struct io287_device *dev = io287_device_at((u32)index);
    dev = io287_next_sibling_of(dev, (u32)plane);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_parent(zx_u32 index)
{
    struct io287_device *dev = io287_device_at((u32)index);
    dev = io287_parent_of(dev);
    return dev ? dev->id : ZX_IO287_NONE;
}

static zx_u32 abi_open_count(zx_u32 index)
{
    return io287_open_count(io287_device_at((u32)index));
}

/* Kext-side registration: the argument is a const struct io287_driver *
 * defined by io287.h, opaque in the shared ABI header. */
static int abi_register_driver(const void *driver)
{
    return io287_register_driver((const struct io287_driver *)driver);
}

static int abi_unregister_driver(const void *driver, zx_u32 force)
{
    const struct io287_driver *entry = (const struct io287_driver *)driver;
    return force ? io287_unregister_driver_force(entry)
                 : io287_unregister_driver(entry);
}

static const struct zx_io287_ops g_ops = {
    abi_count,
    abi_info,
    abi_get_u64,
    abi_get_text,
    abi_find_service,
    abi_first_of_class,
    abi_set_power_state,
    abi_register_client,
    abi_probe,
    abi_open,
    abi_close,
    abi_wait_for_service,
    abi_plane_root,
    abi_first_child,
    abi_next_sibling,
    abi_parent,
    abi_open_count,
    abi_register_driver,
    abi_unregister_driver
};

extern "C" const struct zx_io287_ops *io287_ops_table(void)
{
    return &g_ops;
}
