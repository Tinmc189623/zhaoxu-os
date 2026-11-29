/*
 * Zhaoxu OS - IO/287 registry, device tree, driver matching and lifetime.
 *
 * The registry is a flat array with parent/first-child/next-sibling links so
 * a device tree walk never dereferences an allocation.  Mutations take the
 * registry spinlock with interrupts masked; probe/start/stop callbacks and
 * notifiers run outside the lock, so they may take other locks but must not
 * sleep either.
 */
#include <io287.h>
#include <spinlock.h>
#include <types.h>

#include "internal.h"

/* kprintf/timer_sleep_ms are C; this file is freestanding C++ and must
 * not mangle their names. */
extern "C" int kprintf(const char *format, ...);
extern "C" void timer_sleep_ms(u32 ms);

static struct io287_device g_devices[IO287_MAX_DEVICES];
static const struct io287_driver *g_drivers[IO287_MAX_DRIVERS];
static io287_notify_fn g_notifiers[IO287_MAX_NOTIFIERS];
static void *g_notifier_context[IO287_MAX_NOTIFIERS];
static u32 g_notifier_count;
static u32 g_device_count;
static u32 g_driver_count;
static u32 g_initialized;
static spinlock_t g_lock = SPINLOCK_INIT;

/* Bounded string copy; dst is always NUL terminated. */
static void copy_text(char *dst, usize capacity, const char *src)
{
    usize i = 0;
    if (!capacity)
        return;
    while (src && src[i] && i + 1 < capacity) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = 0;
}

/* Compare two NUL-terminated strings without libc. */
static int text_equal(const char *a, const char *b)
{
    if (!a || !b)
        return a == b;
    while (*a && *b) {
        if (*a != *b)
            return 0;
        a++;
        b++;
    }
    return *a == *b;
}

/* Return the named property, or NULL.  The caller holds g_lock. */
static struct io287_prop *find_prop(struct io287_device *dev,
                                    const char *name)
{
    for (u32 i = 0; i < IO287_MAX_PROPS; i++)
        if (dev->props[i].used && text_equal(dev->props[i].name, name))
            return &dev->props[i];
    return 0;
}

/* Return the named property, creating an empty slot when absent. */
static struct io287_prop *create_prop(struct io287_device *dev,
                                      const char *name)
{
    struct io287_prop *prop = find_prop(dev, name);
    if (prop)
        return prop;
    for (u32 i = 0; i < IO287_MAX_PROPS; i++) {
        if (dev->props[i].used)
            continue;
        dev->props[i].used = 1;
        dev->props[i].type = 0;
        dev->props[i].number = 0;
        dev->props[i].text[0] = 0;
        copy_text(dev->props[i].name, sizeof(dev->props[i].name), name);
        dev->prop_count++;
        return &dev->props[i];
    }
    return 0;
}

/* Deliver one lifecycle event; the lock is never held while calling out. */
static void notify(u32 id, u32 event)
{
    io287_notify_fn fns[IO287_MAX_NOTIFIERS];
    void *contexts[IO287_MAX_NOTIFIERS];
    u32 count = 0;

    u64 flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 0; i < g_notifier_count; i++) {
        fns[count] = g_notifiers[i];
        contexts[count] = g_notifier_context[i];
        count++;
    }
    struct io287_device *dev = id < g_device_count ? &g_devices[id] : 0;
    spin_unlock_irqrestore(&g_lock, flags);

    for (u32 i = 0; i < count; i++)
        if (fns[i])
            fns[i](dev, event, contexts[i]);
}

u32 io287_add_device(const char *name, u32 parent, u8 bus_kind,
                     u32 bus, u32 slot, u32 function,
                     u32 vendor, u32 device, u32 class_code)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (g_device_count >= IO287_MAX_DEVICES || parent >= g_device_count ||
        !g_devices[parent].used) {
        spin_unlock_irqrestore(&g_lock, flags);
        return IO287_NONE;
    }

    u32 id = g_device_count;
    struct io287_device *dev = &g_devices[id];
    dev->used = 1;
    dev->id = id;
    dev->parent = parent;
    dev->first_child = IO287_NONE;
    dev->next_sibling = IO287_NONE;
    dev->refs = 1;
    dev->driver = IO287_NONE;
    dev->bus = bus;
    dev->slot = slot;
    dev->function = function;
    dev->vendor = vendor;
    dev->device = device;
    dev->class_code = class_code;
    dev->class_id = IO287_CLASS_NONE;
    dev->revision = 0;
    dev->prog_if = 0;
    dev->subsystem_vendor = 0;
    dev->subsystem_device = 0;
    dev->bar_count = 0;
    dev->irq.line = 0xFFu;
    dev->irq.pin = 0;
    dev->irq.msi = 0;
    dev->irq.msix = 0;
    dev->driver_data = 0;
    dev->power = IO287_POWER_ON;
    dev->prop_count = 0;
    dev->open_count = 0;
    dev->open_type = 0;
    dev->bus_kind = bus_kind;
    dev->matched = 0;
    /* Bus providers fill resources and then call io287_device_publish();
     * a driver must never match a half-built node. */
    dev->state = IO287_STATE_CREATED;
    for (u32 p = 0; p < IO287_MAX_PROPS; p++)
        dev->props[p].used = 0;
    for (u32 b = 0; b < IO287_MAX_BARS; b++) {
        dev->bars[b].base = 0;
        dev->bars[b].size = 0;
        dev->bars[b].flags = 0;
        dev->bars[b].reserved = 0;
    }
    copy_text(dev->name, sizeof(dev->name), name);

    struct io287_device *owner = &g_devices[parent];
    if (owner->first_child == IO287_NONE) {
        owner->first_child = id;
    } else {
        u32 last = owner->first_child;
        while (g_devices[last].next_sibling != IO287_NONE)
            last = g_devices[last].next_sibling;
        g_devices[last].next_sibling = id;
    }

    g_device_count = id + 1;
    spin_unlock_irqrestore(&g_lock, flags);
    return id;
}

/* Bus providers finish a node's identity before publishing it. */
void io287_device_identity(u32 id, u32 revision, u32 prog_if,
                           u32 subsystem_vendor, u32 subsystem_device)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count) {
        struct io287_device *dev = &g_devices[id];
        dev->revision = revision;
        dev->prog_if = prog_if;
        dev->subsystem_vendor = subsystem_vendor;
        dev->subsystem_device = subsystem_device;
    }
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_device_class(u32 id, u32 class_id)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count)
        g_devices[id].class_id = class_id;
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_device_bar(u32 id, u32 index, const struct io287_resource *res)
{
    if (!res || index >= IO287_MAX_BARS)
        return;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count) {
        g_devices[id].bars[index] = *res;
        if (g_devices[id].bar_count < index + 1)
            g_devices[id].bar_count = index + 1;
    }
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_device_irq(u32 id, const struct io287_irq *irq)
{
    if (!irq)
        return;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count)
        g_devices[id].irq = *irq;
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_device_publish(u32 id)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id >= g_device_count || g_devices[id].state != IO287_STATE_CREATED) {
        spin_unlock_irqrestore(&g_lock, flags);
        return;
    }
    g_devices[id].state = IO287_STATE_PUBLISHED;
    spin_unlock_irqrestore(&g_lock, flags);

    /* IORegistry-shaped defaults, set once the node is complete. */
    struct io287_device *dev = &g_devices[id];
    io287_device_prop_text(id, "IOName", dev->name);
    io287_device_prop_text(id, "IOProviderClass",
                           dev->bus_kind == IO287_BUS_PCI
                               ? "IO287PCIDevice"
                               : "IO287Service");
    io287_device_prop_text(id, "IOClass", io287_service_class(dev));
    io287_device_prop_u64(id, "IOUnit", id);
    notify(id, IO287_EVENT_PUBLISHED);
}

void io287_device_start_service(u32 id)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id >= g_device_count ||
        (g_devices[id].state != IO287_STATE_CREATED &&
         g_devices[id].state != IO287_STATE_PUBLISHED)) {
        spin_unlock_irqrestore(&g_lock, flags);
        return;
    }
    g_devices[id].state = IO287_STATE_STARTED;
    spin_unlock_irqrestore(&g_lock, flags);
    notify(id, IO287_EVENT_STARTED);
}

void io287_device_prop_u64(u32 id, const char *name, u64 value)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count) {
        struct io287_prop *prop = create_prop(&g_devices[id], name);
        if (prop) {
            prop->type = IO287_PROP_U64;
            prop->number = value;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_device_prop_text(u32 id, const char *name, const char *text)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    if (id < g_device_count) {
        struct io287_prop *prop = create_prop(&g_devices[id], name);
        if (prop) {
            prop->type = IO287_PROP_TEXT;
            copy_text(prop->text, sizeof(prop->text), text);
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
}

int io287_init(u64 rsdp_phys)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 0; i < IO287_MAX_DEVICES; i++) {
        struct io287_device *dev = &g_devices[i];
        dev->used = 0;
        dev->first_child = IO287_NONE;
        dev->next_sibling = IO287_NONE;
        dev->driver = IO287_NONE;
        dev->prop_count = 0;
        dev->bar_count = 0;
        dev->state = IO287_STATE_CREATED;
        dev->open_count = 0;
        dev->open_type = 0;
        for (u32 p = 0; p < IO287_MAX_PROPS; p++)
            dev->props[p].used = 0;
        for (u32 b = 0; b < IO287_MAX_BARS; b++)
            dev->bars[b].flags = 0;
    }
    for (u32 i = 0; i < IO287_MAX_NOTIFIERS; i++) {
        g_notifiers[i] = 0;
        g_notifier_context[i] = 0;
    }
    g_notifier_count = 0;
    g_device_count = 1;
    g_driver_count = 0;
    g_initialized = 1;

    struct io287_device *root = &g_devices[0];
    root->used = 1;
    root->id = 0;
    root->parent = IO287_NONE;
    root->first_child = IO287_NONE;
    root->next_sibling = IO287_NONE;
    root->refs = 1;
    root->driver = IO287_NONE;
    root->bus = 0;
    root->slot = 0;
    root->function = 0;
    root->vendor = 0;
    root->device = 0;
    root->class_code = 0;
    root->class_id = IO287_CLASS_BUS;
    root->prop_count = 0;
    root->bar_count = 0;
    root->bus_kind = IO287_BUS_ROOT;
    root->matched = 0;
    root->state = IO287_STATE_STARTED;
    root->power = IO287_POWER_ON;
    root->open_count = 0;
    root->open_type = 0;
    copy_text(root->name, sizeof(root->name), "io287");
    spin_unlock_irqrestore(&g_lock, flags);

    io287_pci_reset();
    io287_pci_configure(rsdp_phys);
    io287_pci_enumerate();
    return 0;
}

u32 io287_device_count(void)
{
    return g_device_count;
}

struct io287_device *io287_device_at(u32 index)
{
    if (index >= g_device_count || !g_devices[index].used)
        return 0;
    return &g_devices[index];
}

struct io287_device *io287_root(void)
{
    if (!g_initialized)
        return 0;
    return &g_devices[0];
}

int io287_get_u64(const struct io287_device *dev, const char *name,
                  u64 *value)
{
    int found = -1;
    if (!dev || !value)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_prop *prop = find_prop((struct io287_device *)dev, name);
    if (prop && prop->type == IO287_PROP_U64) {
        *value = prop->number;
        found = 0;
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return found;
}

const char *io287_get_text(const struct io287_device *dev, const char *name)
{
    const char *text = 0;
    if (!dev || dev->id >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_prop *prop = find_prop((struct io287_device *)dev, name);
    if (prop && prop->type == IO287_PROP_TEXT)
        text = prop->text;
    spin_unlock_irqrestore(&g_lock, flags);
    return text;
}

int io287_set_u64(struct io287_device *dev, const char *name, u64 value)
{
    if (!dev || !name || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_prop *prop = create_prop(dev, name);
    if (prop) {
        prop->type = IO287_PROP_U64;
        prop->number = value;
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return prop ? 0 : -1;
}

int io287_set_text(struct io287_device *dev, const char *name,
                   const char *text)
{
    if (!dev || !name || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_prop *prop = create_prop(dev, name);
    if (prop) {
        prop->type = IO287_PROP_TEXT;
        copy_text(prop->text, sizeof(prop->text), text);
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return prop ? 0 : -1;
}

int io287_register_driver(const struct io287_driver *driver)
{
    if (!driver || !driver->name)
        return -1;
    if (driver->personality_count && !driver->personalities)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (g_driver_count >= IO287_MAX_DRIVERS) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    u32 index = g_driver_count++;
    g_drivers[index] = driver;
    spin_unlock_irqrestore(&g_lock, flags);
    return (int)index;
}

u32 io287_driver_count(void)
{
    return g_driver_count;
}

void io287_retain(struct io287_device *dev)
{
    if (!dev)
        return;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (dev->used)
        dev->refs++;
    spin_unlock_irqrestore(&g_lock, flags);
}

void io287_release(struct io287_device *dev)
{
    if (!dev)
        return;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (dev->used && dev->refs)
        dev->refs--;
    spin_unlock_irqrestore(&g_lock, flags);
}

/* Retire driver slot `found` with indices kept stable for every other
 * driver: the last driver moves into the hole and the devices that pointed
 * at it follow.  The caller holds g_lock and has verified that no live
 * device still references `found`. */
static void remove_driver_locked(u32 found)
{
    u32 last = g_driver_count - 1;
    if (found != last) {
        g_drivers[found] = g_drivers[last];
        for (u32 i = 1; i < g_device_count; i++)
            if (g_devices[i].used && g_devices[i].driver == last)
                g_devices[i].driver = found;
    }
    g_drivers[last] = 0;
    g_driver_count--;
}

int io287_unregister_driver(const struct io287_driver *driver)
{
    if (!driver)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    u32 found = IO287_NONE;
    for (u32 i = 0; i < g_driver_count; i++) {
        if (g_drivers[i] == driver) {
            found = i;
            break;
        }
    }
    if (found == IO287_NONE) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    for (u32 i = 1; i < g_device_count; i++) {
        if (g_devices[i].used && g_devices[i].driver == found) {
            spin_unlock_irqrestore(&g_lock, flags);
            return -1;
        }
    }
    remove_driver_locked(found);
    spin_unlock_irqrestore(&g_lock, flags);
    return 0;
}

int io287_unregister_driver_force(const struct io287_driver *driver)
{
    if (!driver)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    u32 found = IO287_NONE;
    for (u32 i = 0; i < g_driver_count; i++) {
        if (g_drivers[i] == driver) {
            found = i;
            break;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    if (found == IO287_NONE)
        return -1;

    /* Stop every device before retiring the driver; io287_terminate() takes
     * the lock itself, so this loop runs unlocked. */
    for (u32 i = 1; i < g_device_count; i++) {
        struct io287_device *dev = &g_devices[i];
        if (dev->used && dev->driver == found)
            io287_terminate(dev);
    }

    flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 1; i < g_device_count; i++) {
        if (g_devices[i].used && g_devices[i].driver == found) {
            spin_unlock_irqrestore(&g_lock, flags);
            return -1;
        }
    }
    remove_driver_locked(found);
    spin_unlock_irqrestore(&g_lock, flags);
    return 0;
}

int io287_add_notifier(io287_notify_fn fn, void *context)
{
    if (!fn)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (g_notifier_count >= IO287_MAX_NOTIFIERS) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    g_notifiers[g_notifier_count] = fn;
    g_notifier_context[g_notifier_count] = context;
    g_notifier_count++;
    spin_unlock_irqrestore(&g_lock, flags);
    return 0;
}

int io287_remove_notifier(io287_notify_fn fn)
{
    u64 flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 0; i < g_notifier_count; i++) {
        if (g_notifiers[i] == fn) {
            for (u32 j = i; j + 1 < g_notifier_count; j++) {
                g_notifiers[j] = g_notifiers[j + 1];
                g_notifier_context[j] = g_notifier_context[j + 1];
            }
            g_notifier_count--;
            spin_unlock_irqrestore(&g_lock, flags);
            return 0;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return -1;
}

/* One personality against one node.  The caller holds g_lock. */
static int personality_matches(struct io287_device *dev,
                               const struct io287_personality *personality)
{
    if (personality->class_mask) {
        if ((dev->class_code & personality->class_mask) !=
            personality->class_value)
            return 0;
    } else if (personality->class_value &&
               dev->class_code != personality->class_value) {
        return 0;
    }
    if (personality->vendor != IO287_ANY_ID &&
        dev->vendor != personality->vendor)
        return 0;
    if (personality->device != IO287_ANY_ID &&
        dev->device != personality->device)
        return 0;
    if (personality->class_id && dev->class_id != personality->class_id)
        return 0;
    if (personality->compatible) {
        struct io287_prop *prop = find_prop(dev, "compatible");
        if (!prop || prop->type != IO287_PROP_TEXT ||
            !text_equal(prop->text, personality->compatible))
            return 0;
    }
    return 1;
}

/* Pick the highest-priority personality that claims the node.  The caller
 * holds g_lock. */
static u32 select_driver(struct io287_device *dev)
{
    u32 chosen = IO287_NONE;
    u32 best_priority = 0;
    for (u32 d = 0; d < g_driver_count; d++) {
        const struct io287_driver *driver = g_drivers[d];
        for (u32 p = 0; p < driver->personality_count; p++) {
            const struct io287_personality *personality =
                &driver->personalities[p];
            if (!personality_matches(dev, personality))
                continue;
            if (chosen == IO287_NONE || personality->priority > best_priority) {
                chosen = d;
                best_priority = personality->priority;
            }
        }
    }
    return chosen;
}

int io287_probe_all(void)
{
    int started = 0;
    for (u32 i = 1; i < g_device_count; i++) {
        u64 flags = spin_lock_irqsave(&g_lock);
        struct io287_device *dev = &g_devices[i];
        if (!dev->used || dev->driver != IO287_NONE ||
            (dev->state != IO287_STATE_PUBLISHED &&
             dev->state != IO287_STATE_TERMINATED)) {
            spin_unlock_irqrestore(&g_lock, flags);
            continue;
        }
        u32 chosen = select_driver(dev);
        u32 previous = dev->state;
        if (chosen != IO287_NONE)
            dev->state = IO287_STATE_MATCHED;
        spin_unlock_irqrestore(&g_lock, flags);
        if (chosen == IO287_NONE)
            continue;

        const struct io287_driver *driver = g_drivers[chosen];
        if ((driver->probe && driver->probe(dev) != 0) ||
            (driver->start && driver->start(dev) != 0)) {
            flags = spin_lock_irqsave(&g_lock);
            dev->state = previous;
            spin_unlock_irqrestore(&g_lock, flags);
            continue;
        }

        flags = spin_lock_irqsave(&g_lock);
        dev->driver = chosen;
        dev->matched = 1;
        dev->state = IO287_STATE_STARTED;
        dev->refs++;
        spin_unlock_irqrestore(&g_lock, flags);
        notify(i, IO287_EVENT_STARTED);
        started++;
    }
    return started;
}

int io287_terminate(struct io287_device *dev)
{
    if (!dev || dev->id >= g_device_count)
        return -1;

    u64 flags = spin_lock_irqsave(&g_lock);
    if (!dev->used || dev->state != IO287_STATE_STARTED ||
        dev->driver == IO287_NONE) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    const struct io287_driver *driver = g_drivers[dev->driver];
    u32 id = dev->id;
    spin_unlock_irqrestore(&g_lock, flags);

    if (driver && driver->stop)
        driver->stop(dev);

    flags = spin_lock_irqsave(&g_lock);
    dev->driver = IO287_NONE;
    dev->matched = 0;
    dev->state = IO287_STATE_TERMINATED;
    if (dev->refs)
        dev->refs--;
    spin_unlock_irqrestore(&g_lock, flags);
    notify(id, IO287_EVENT_TERMINATED);
    return 0;
}

struct io287_device *io287_service_named(const char *service)
{
    struct io287_device *found = 0;
    if (!service)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 1; i < g_device_count; i++) {
        if (!g_devices[i].used || g_devices[i].state != IO287_STATE_STARTED)
            continue;
        struct io287_prop *prop = find_prop(&g_devices[i], "service");
        if (prop && prop->type == IO287_PROP_TEXT &&
            text_equal(prop->text, service)) {
            found = &g_devices[i];
            break;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return found;
}

struct io287_device *io287_first_of_class(u32 class_id)
{
    struct io287_device *found = 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    for (u32 i = 1; i < g_device_count; i++) {
        if (g_devices[i].used &&
            g_devices[i].state == IO287_STATE_STARTED &&
            g_devices[i].class_id == class_id) {
            found = &g_devices[i];
            break;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return found;
}

int io287_bar(const struct io287_device *dev, u32 index,
              struct io287_resource *out)
{
    if (!dev || !out || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    int result = -1;
    if (index < dev->bar_count) {
        *out = dev->bars[index];
        result = 0;
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return result;
}

int io287_irq_info(const struct io287_device *dev, struct io287_irq *out)
{
    if (!dev || !out || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    *out = dev->irq;
    spin_unlock_irqrestore(&g_lock, flags);
    return 0;
}

int io287_set_power_state(struct io287_device *dev, u32 state)
{
    if (!dev || state > IO287_POWER_OFF || dev->id >= g_device_count)
        return -1;

    u64 flags = spin_lock_irqsave(&g_lock);
    u32 driver_index = dev->driver;
    const struct io287_driver *driver =
        driver_index != IO287_NONE && driver_index < g_driver_count
            ? g_drivers[driver_index]
            : 0;
    spin_unlock_irqrestore(&g_lock, flags);

    if (driver && driver->set_power && driver->set_power(dev, state) != 0)
        return -1;

    flags = spin_lock_irqsave(&g_lock);
    dev->power = state;
    spin_unlock_irqrestore(&g_lock, flags);
    return 0;
}

const char *io287_class_name(u32 class_id)
{
    switch (class_id) {
    case IO287_CLASS_BUS:
        return "bus";
    case IO287_CLASS_BLOCK:
        return "block";
    case IO287_CLASS_NETWORK:
        return "network";
    case IO287_CLASS_DISPLAY:
        return "display";
    case IO287_CLASS_INPUT:
        return "input";
    case IO287_CLASS_SERIAL:
        return "serial";
    case IO287_CLASS_OTHER:
        return "other";
    default:
        return "none";
    }
}

const char *io287_state_name(u32 state)
{
    switch (state) {
    case IO287_STATE_CREATED:
        return "created";
    case IO287_STATE_PUBLISHED:
        return "published";
    case IO287_STATE_MATCHED:
        return "matched";
    case IO287_STATE_STARTED:
        return "started";
    case IO287_STATE_TERMINATED:
        return "terminated";
    default:
        return "?";
    }
}

/* IOKit-style class name for the node's driver family. */
const char *io287_service_class(const struct io287_device *dev)
{
    if (!dev)
        return "IO287Service";
    switch (dev->class_id) {
    case IO287_CLASS_BLOCK:
        return "IO287BlockService";
    case IO287_CLASS_NETWORK:
        return "IO287NetworkService";
    case IO287_CLASS_DISPLAY:
        return "IO287DisplayService";
    case IO287_CLASS_INPUT:
        return "IO287InputService";
    case IO287_CLASS_SERIAL:
        return "IO287SerialService";
    case IO287_CLASS_BUS:
        return "IO287BusService";
    default:
        return "IO287Service";
    }
}

const char *io287_name_of(const struct io287_device *dev)
{
    return dev ? dev->name : 0;
}

const char *io287_driver_name_of(const struct io287_device *dev)
{
    const char *name = 0;
    if (!dev || dev->id >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (dev->driver != IO287_NONE && dev->driver < g_driver_count &&
        g_drivers[dev->driver])
        name = g_drivers[dev->driver]->name;
    spin_unlock_irqrestore(&g_lock, flags);
    return name;
}

/* Service plane hides nodes that have not started; the device-tree plane
 * shows every node exactly as the bus provider published it. */
static int plane_visible(const struct io287_device *dev, u32 plane)
{
    if (!dev || !dev->used || dev->id >= g_device_count)
        return 0;
    if (plane == IO287_PLANE_SERVICE)
        return dev->state == IO287_STATE_STARTED;
    return plane == IO287_PLANE_DEVICE_TREE;
}

struct io287_device *io287_plane_root(u32 plane)
{
    if (plane != IO287_PLANE_DEVICE_TREE && plane != IO287_PLANE_SERVICE)
        return 0;
    return io287_root();
}

struct io287_device *io287_parent_of(const struct io287_device *dev)
{
    if (!dev || dev->id >= g_device_count || dev->parent == IO287_NONE ||
        dev->parent >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_device *parent =
        g_devices[dev->parent].used ? &g_devices[dev->parent] : 0;
    spin_unlock_irqrestore(&g_lock, flags);
    return parent;
}

struct io287_device *io287_first_child_of(const struct io287_device *dev,
                                          u32 plane)
{
    if (!dev || dev->id >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_device *found = 0;
    for (u32 child = dev->first_child; child != IO287_NONE &&
                                       child < g_device_count;
         child = g_devices[child].next_sibling) {
        if (plane_visible(&g_devices[child], plane)) {
            found = &g_devices[child];
            break;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return found;
}

struct io287_device *io287_next_sibling_of(const struct io287_device *dev,
                                           u32 plane)
{
    if (!dev || dev->id >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    struct io287_device *found = 0;
    for (u32 sibling = dev->next_sibling; sibling != IO287_NONE &&
                                          sibling < g_device_count;
         sibling = g_devices[sibling].next_sibling) {
        if (plane_visible(&g_devices[sibling], plane)) {
            found = &g_devices[sibling];
            break;
        }
    }
    spin_unlock_irqrestore(&g_lock, flags);
    return found;
}

struct io287_device *io287_wait_for_service(const char *service,
                                            u32 timeout_ms)
{
    struct io287_device *dev = io287_service_named(service);
    for (u32 waited = 0; !dev && waited < timeout_ms; waited++) {
        timer_sleep_ms(1);
        dev = io287_service_named(service);
    }
    return dev;
}

/* IOService::open: the driver's hook runs outside the registry lock and a
 * failed open leaves the client count untouched. */
int io287_open(struct io287_device *dev, u32 type)
{
    if (!dev || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (!dev->used || dev->state != IO287_STATE_STARTED ||
        dev->driver == IO287_NONE || dev->driver >= g_driver_count) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    const struct io287_driver *driver = g_drivers[dev->driver];
    dev->open_count++;
    dev->open_type = type;
    spin_unlock_irqrestore(&g_lock, flags);

    if (driver && driver->open && driver->open(dev, type) != 0) {
        flags = spin_lock_irqsave(&g_lock);
        if (dev->open_count)
            dev->open_count--;
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    return 0;
}

int io287_close(struct io287_device *dev, u32 type)
{
    if (!dev || dev->id >= g_device_count)
        return -1;
    u64 flags = spin_lock_irqsave(&g_lock);
    if (!dev->used || dev->open_count == 0) {
        spin_unlock_irqrestore(&g_lock, flags);
        return -1;
    }
    const struct io287_driver *driver =
        dev->driver != IO287_NONE && dev->driver < g_driver_count
            ? g_drivers[dev->driver]
            : 0;
    dev->open_count--;
    spin_unlock_irqrestore(&g_lock, flags);

    if (driver && driver->close)
        driver->close(dev, type);
    return 0;
}

u32 io287_open_count(const struct io287_device *dev)
{
    if (!dev || dev->id >= g_device_count)
        return 0;
    u64 flags = spin_lock_irqsave(&g_lock);
    u32 count = dev->open_count;
    spin_unlock_irqrestore(&g_lock, flags);
    return count;
}

/* Snapshot one node under the lock, print outside it: kprintf reaches the
 * log ring, which has its own lock. */
void io287_dump(void)
{
    for (u32 i = 0; i < g_device_count; i++) {
        char name[IO287_NAME_MAX];
        const char *driver_name = "-";
        u32 vendor, device, class_code, class_id, state, bar_count, irq_line;
        u64 flags = spin_lock_irqsave(&g_lock);
        struct io287_device *dev = &g_devices[i];
        if (!dev->used) {
            spin_unlock_irqrestore(&g_lock, flags);
            continue;
        }
        copy_text(name, sizeof(name), dev->name);
        vendor = dev->vendor;
        device = dev->device;
        class_code = dev->class_code;
        class_id = dev->class_id;
        state = dev->state;
        bar_count = dev->bar_count;
        irq_line = dev->irq.line;
        if (dev->driver != IO287_NONE && dev->driver < g_driver_count &&
            g_drivers[dev->driver])
            driver_name = g_drivers[dev->driver]->name;
        spin_unlock_irqrestore(&g_lock, flags);

        kprintf("[io287] %s%s %04x:%04x class %06x [%s] %s driver %s "
                "bars %u irq %u\n",
                i == 0 ? "" : "  ", name, vendor, device, class_code,
                io287_class_name(class_id), io287_state_name(state),
                driver_name, bar_count, irq_line);
    }
}

/* ---- self test -------------------------------------------------------- */

static struct io287_personality g_selftest_personality;
static struct io287_driver g_selftest_driver;
/* [0] every lifecycle event, [1] terminated events. */
static u32 g_selftest_events[2];

static int selftest_probe(struct io287_device *dev)
{
    return dev && dev->bus_kind == IO287_BUS_PCI ? 0 : -1;
}

static int selftest_start(struct io287_device *dev)
{
    if (!dev)
        return -1;
    dev->driver_data = 0x5E1F5E1FULL;
    if (io287_set_text(dev, "service", "io287-selftest") != 0)
        return -1;
    return 0;
}

static void selftest_stop(struct io287_device *dev)
{
    (void)dev;
}

static void selftest_notify(struct io287_device *dev, u32 event, void *context)
{
    u32 *counters = (u32 *)context;
    (void)dev;
    counters[0]++;
    if (event == IO287_EVENT_TERMINATED)
        counters[1]++;
}

int io287_selftest(void)
{
    static u32 registered;

    if (!g_initialized)
        return -1;
    if (g_device_count < 2)
        return -2;
    if (g_devices[0].parent != IO287_NONE)
        return -3;

    /* Tree integrity: every link points at a live node and terminates. */
    for (u32 i = 1; i < g_device_count; i++) {
        if (!g_devices[i].used)
            return -4;
        if (g_devices[i].parent >= g_device_count ||
            g_devices[i].parent == i)
            return -5;
        u32 child = g_devices[i].first_child;
        u32 guard = 0;
        while (child != IO287_NONE) {
            if (child >= g_device_count || ++guard > IO287_MAX_DEVICES)
                return -6;
            if (g_devices[child].parent != i)
                return -7;
            child = g_devices[child].next_sibling;
        }
    }

    /* Find a published PCI node the synthetic family can claim. */
    struct io287_device *subject = 0;
    for (u32 i = 1; i < g_device_count; i++) {
        if (g_devices[i].used && g_devices[i].bus_kind == IO287_BUS_PCI &&
            g_devices[i].state == IO287_STATE_PUBLISHED) {
            subject = &g_devices[i];
            break;
        }
    }
    if (!subject)
        return -8;

    if (!registered) {
        g_selftest_personality.class_mask = 0;
        g_selftest_personality.class_value = 0;
        g_selftest_personality.vendor = subject->vendor;
        g_selftest_personality.device = subject->device;
        g_selftest_personality.class_id = 0;
        g_selftest_personality.priority = 0xFFFFu;
        g_selftest_personality.compatible = 0;
        g_selftest_driver.name = "io287-selftest";
        g_selftest_driver.personalities = &g_selftest_personality;
        g_selftest_driver.personality_count = 1;
        g_selftest_driver.class_id = IO287_CLASS_BUS;
        g_selftest_driver.probe = selftest_probe;
        g_selftest_driver.start = selftest_start;
        g_selftest_driver.stop = selftest_stop;
        g_selftest_driver.set_power = 0;
        g_selftest_driver.open = 0;
        g_selftest_driver.close = 0;
        if (io287_register_driver(&g_selftest_driver) < 0)
            return -9;
        if (io287_add_notifier(selftest_notify, g_selftest_events) != 0)
            return -10;
        registered = 1;
    }

    u32 subject_id = subject->id;
    if (io287_probe_all() <= 0)
        return -11;
    if (g_devices[subject_id].state != IO287_STATE_STARTED)
        return -12;
    if (!io287_service_named("io287-selftest"))
        return -13;
    if (!io287_first_of_class(g_devices[subject_id].class_id))
        return -14;
    if (io287_set_power_state(&g_devices[subject_id],
                              IO287_POWER_SLEEP) != 0)
        return -15;
    if (g_devices[subject_id].power != IO287_POWER_SLEEP)
        return -16;
    if (io287_set_power_state(&g_devices[subject_id], IO287_POWER_ON) != 0)
        return -17;

    struct io287_resource resource;
    if (io287_bar(&g_devices[subject_id], IO287_MAX_BARS, &resource) == 0)
        return -18;

    /* Lifecycle: stop, observe the event, then let probe attach it again. */
    if (io287_terminate(&g_devices[subject_id]) != 0)
        return -19;
    if (g_devices[subject_id].state != IO287_STATE_TERMINATED)
        return -20;
    if (g_selftest_events[1] == 0)
        return -21;
    if (io287_probe_all() <= 0)
        return -22;
    if (g_devices[subject_id].state != IO287_STATE_STARTED)
        return -23;
    if (g_devices[subject_id].driver_data != 0x5E1F5E1FULL)
        return -24;

    /* IOService::open/close and the waitForService lookup. */
    if (io287_open(&g_devices[subject_id], IO287_OPEN_DEFAULT) != 0)
        return -26;
    if (io287_open_count(&g_devices[subject_id]) != 1)
        return -27;
    if (io287_close(&g_devices[subject_id], IO287_OPEN_DEFAULT) != 0)
        return -28;
    if (io287_wait_for_service("io287-selftest", 0) == 0)
        return -29;
    struct io287_device *tree = io287_plane_root(IO287_PLANE_DEVICE_TREE);
    if (!tree || !io287_first_child_of(tree, IO287_PLANE_DEVICE_TREE))
        return -30;
    if (!io287_service_class(&g_devices[subject_id]))
        return -31;

    /* Leave the registry as found: stop every node this test attached, then
     * retire the synthetic driver and its notifier so a real driver can
     * claim the host bridge later. */
    for (u32 i = 1; i < g_device_count; i++) {
        if (g_devices[i].used && g_devices[i].driver != IO287_NONE &&
            g_drivers[g_devices[i].driver] == &g_selftest_driver) {
            io287_terminate(&g_devices[i]);
            /* Leave the node as the bus provider published it: a real driver
             * (a kext or the BSD personality) must still be able to claim
             * it, and the boot log must not show a terminated host bridge. */
            g_devices[i].state = IO287_STATE_PUBLISHED;
            g_devices[i].matched = 0;
            g_devices[i].driver_data = 0;
        }
    }
    io287_remove_notifier(selftest_notify);
    if (io287_unregister_driver(&g_selftest_driver) != 0)
        return -25;
    registered = 0;
    return 0;
}
