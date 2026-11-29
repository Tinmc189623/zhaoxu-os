#ifndef ZHAOXU_IO287_H
#define ZHAOXU_IO287_H

/*
 * IO/287 - the OS_5P in-kernel device framework.
 *
 * IO/287 fills the IOKit role in OS_5P: it owns the device tree, the typed
 * property registry, driver matching and the lifetime of every in-kernel
 * device.  Bus providers (PCI today) publish nodes with resources; driver
 * families claim them through a personality list; the FreeBSD personality and
 * kexts consume the resulting services through io287_ops_table() instead of
 * probing hardware themselves.
 *
 * The ABI is plain C so the C++ core, the C personality glue and the kexts
 * share one header.  No function sleeps while holding the registry lock.
 */

#include <types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IO287_NONE 0xFFFFFFFFu
#define IO287_ANY_ID 0xFFFFFFFFu

#define IO287_MAX_DEVICES 128
#define IO287_MAX_DRIVERS 32
#define IO287_MAX_PERSONALITIES 8
#define IO287_MAX_NOTIFIERS 8
#define IO287_NAME_MAX 32
#define IO287_MAX_PROPS 16
#define IO287_TEXT_MAX 48
#define IO287_MAX_BARS 6

enum io287_bus_kind {
    IO287_BUS_ROOT = 0,
    IO287_BUS_PCI = 1
};

/* Driver families.  A device names the family its hardware belongs to so the
 * personality's block/network/display consumers can look services up by
 * class instead of walking vendor IDs. */
enum io287_class {
    IO287_CLASS_NONE = 0,
    IO287_CLASS_BUS,
    IO287_CLASS_BLOCK,
    IO287_CLASS_NETWORK,
    IO287_CLASS_DISPLAY,
    IO287_CLASS_INPUT,
    IO287_CLASS_SERIAL,
    IO287_CLASS_OTHER
};

/* IOKit-style lifecycle: created -> published -> matched -> started, and
 * terminated when the driver is stopped or removed. */
enum io287_state {
    IO287_STATE_CREATED = 0,
    IO287_STATE_PUBLISHED = 1,
    IO287_STATE_MATCHED = 2,
    IO287_STATE_STARTED = 3,
    IO287_STATE_TERMINATED = 4
};

/* Registry planes.  The device-tree plane is the bus topology; the service
 * plane exposes only started services, mirroring IORegistry's IOService and
 * IODeviceTree planes without duplicating the registry. */
enum io287_plane {
    IO287_PLANE_DEVICE_TREE = 0,
    IO287_PLANE_SERVICE = 1
};

/* IOService::open type is opaque to the framework; it only has to come back
 * unchanged in the driver's close hook. */
#define IO287_OPEN_DEFAULT 0

enum io287_power_state {
    IO287_POWER_ON = 0,
    IO287_POWER_SLEEP = 1,
    IO287_POWER_OFF = 2
};

enum io287_prop_type {
    IO287_PROP_U64 = 1,
    IO287_PROP_TEXT = 2
};

/* BAR flags.  An I/O port BAR has IO set and its base is a port number; a
 * memory BAR is otherwise, with PREFETCH and IS64 carrying the PCI bits. */
#define IO287_RES_IO       0x0001u
#define IO287_RES_PREFETCH 0x0002u
#define IO287_RES_64BIT    0x0004u

struct io287_resource {
    u64 base;
    u64 size;
    u32 flags;
    u32 reserved;
};

struct io287_irq {
    u32 line;     /* PCI Interrupt Line, 0xFF when firmware did not route it */
    u32 pin;      /* INTA..INTD as 1..4, 0 when absent */
    u32 msi;      /* MSI capability present */
    u32 msix;     /* MSI-X capability present */
};

struct io287_prop {
    char name[IO287_NAME_MAX];
    u64 number;
    char text[IO287_TEXT_MAX];
    u8 type;
    u8 used;
};

struct io287_device {
    /* --- immutable identity and tree links ------------------------------ */
    u32 used;
    u32 id;
    u32 parent;
    u32 first_child;
    u32 next_sibling;
    u32 refs;
    u32 bus;
    u32 slot;
    u32 function;
    u32 vendor;
    u32 device;
    u32 class_code;      /* PCI class/subclass/interface, 24 bits */
    u32 class_id;        /* enum io287_class, the driver family */
    u32 revision;
    u32 prog_if;
    u32 subsystem_vendor;
    u32 subsystem_device;
    u8 bus_kind;
    char name[IO287_NAME_MAX];

    /* --- resources published by the bus provider ------------------------ */
    u32 bar_count;
    struct io287_resource bars[IO287_MAX_BARS];
    struct io287_irq irq;

    /* --- mutable driver state, protected by the registry lock ----------- */
    u32 driver;
    u32 matched;
    u32 state;
    u32 power;
    u64 driver_data;
    u32 prop_count;
    u32 open_count;     /* IOService::open clients, protected by g_lock */
    u32 open_type;      /* type of the most recent open */
    struct io287_prop props[IO287_MAX_PROPS];
};

/* One match personality.  A zero mask/value pair matches any class; ANY_ID
 * matches any vendor or device; a non-NULL `compatible` must equal the
 * device's compatible text.  Higher priority wins. */
struct io287_personality {
    u32 class_mask;
    u32 class_value;
    u32 vendor;
    u32 device;
    u32 class_id;   /* driver family filter, 0 = any */
    u32 priority;
    const char *compatible;
};

struct io287_driver {
    const char *name;
    const struct io287_personality *personalities;
    u32 personality_count;
    u32 class_id;
    int (*probe)(struct io287_device *dev);
    int (*start)(struct io287_device *dev);
    void (*stop)(struct io287_device *dev);
    int (*set_power)(struct io287_device *dev, u32 state);
    /* IOService open/close.  `type` is the caller's open type, passed back
     * unchanged on close.  A driver that has no state may leave both NULL. */
    int (*open)(struct io287_device *dev, u32 type);
    void (*close)(struct io287_device *dev, u32 type);
};

/* Lifecycle event delivered to notifiers: published, started, terminated. */
#define IO287_EVENT_PUBLISHED  1
#define IO287_EVENT_STARTED    2
#define IO287_EVENT_TERMINATED 3
typedef void (*io287_notify_fn)(struct io287_device *dev, u32 event,
                                void *context);

/* `rsdp_phys` is the ACPI RSDP the boot protocol supplied; the PCI provider
 * uses it to switch config space to ECAM, and falls back to CF8 when it is
 * zero or unparsable. */
int io287_init(u64 rsdp_phys);

/* --- registry --------------------------------------------------------- */
u32 io287_device_count(void);
struct io287_device *io287_device_at(u32 index);
struct io287_device *io287_root(void);

/* --- typed properties ------------------------------------------------- */
int io287_get_u64(const struct io287_device *dev, const char *name,
                  u64 *value);
const char *io287_get_text(const struct io287_device *dev, const char *name);
int io287_set_u64(struct io287_device *dev, const char *name, u64 value);
int io287_set_text(struct io287_device *dev, const char *name,
                   const char *text);

/* --- drivers ---------------------------------------------------------- */
int io287_register_driver(const struct io287_driver *driver);
int io287_unregister_driver(const struct io287_driver *driver);
/* Kext unload: stop and detach every device the driver owns, then retire the
 * driver.  The strict unregister refuses while a device is attached. */
int io287_unregister_driver_force(const struct io287_driver *driver);
u32 io287_driver_count(void);
int io287_probe_all(void);
int io287_terminate(struct io287_device *dev);

/* --- service lookup, the IOKit IOService::waitForService role ---------- */
struct io287_device *io287_service_named(const char *service);
struct io287_device *io287_first_of_class(u32 class_id);
/* Poll until the named service starts; timeout_ms 0 means "already there".
 * Requires the timer subsystem (call it after timer_init). */
struct io287_device *io287_wait_for_service(const char *service,
                                            u32 timeout_ms);

/* --- registry planes and traversal (IORegistry role) ------------------- */
struct io287_device *io287_plane_root(u32 plane);
struct io287_device *io287_parent_of(const struct io287_device *dev);
struct io287_device *io287_first_child_of(const struct io287_device *dev,
                                          u32 plane);
struct io287_device *io287_next_sibling_of(const struct io287_device *dev,
                                           u32 plane);
const char *io287_name_of(const struct io287_device *dev);
const char *io287_service_class(const struct io287_device *dev);
/* Name of the driver currently owning the node, or NULL. */
const char *io287_driver_name_of(const struct io287_device *dev);

/* --- client lifetime (IOService::open/close) --------------------------- */
int io287_open(struct io287_device *dev, u32 type);
int io287_close(struct io287_device *dev, u32 type);
u32 io287_open_count(const struct io287_device *dev);

/* --- notifications ---------------------------------------------------- */
int io287_add_notifier(io287_notify_fn fn, void *context);
int io287_remove_notifier(io287_notify_fn fn);

/* --- resources -------------------------------------------------------- */
int io287_bar(const struct io287_device *dev, u32 index,
              struct io287_resource *out);
int io287_irq_info(const struct io287_device *dev, struct io287_irq *out);
int io287_set_power_state(struct io287_device *dev, u32 state);

/* --- introspection ---------------------------------------------------- */
const char *io287_class_name(u32 class_id);
const char *io287_state_name(u32 state);
void io287_dump(void);

/* IOKit-style object lifetime: every started device carries a reference;
 * a driver cannot be unregistered while a device is attached to it. */
void io287_retain(struct io287_device *dev);
void io287_release(struct io287_device *dev);

int io287_selftest(void);

/* The C ABI the FreeBSD personality and kexts bind through (core_abi.h). */
struct zx_io287_ops;
const struct zx_io287_ops *io287_ops_table(void);

#ifdef __cplusplus
}
#endif

#endif
