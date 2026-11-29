/*
 * Zhaoxu OS - FreeBSD newbus bridge over IO/287.
 *
 * Rule 51 puts device ownership in IO/287.  This is the FreeBSD side of that
 * contract: a nexus-attached bus driver that asks the IO/287 registry for
 * the device tree and materialises every node as a real device_t.  Children
 * receive their BARs and IRQ through bus_set_resource(), plus typed ivars
 * (vendor, device, class, revision, node id) so a personality driver can
 * match without touching PCI configuration space.
 *
 * The bridge runs from SI_SUB_CONFIGURE; the ops table is bound by port.c
 * before mi_startup().  It is compiled inside the FreeBSD 15.1 tree.
 */
#include <sys/param.h>
#include <sys/bus.h>
#include <sys/kernel.h>
#include <sys/libkern.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/rman.h>
#include <sys/systm.h>

#include "core_abi.h"
#include "io287_newbus.h"

#define IO287BUS_NAME "io287bus"
#define IO287PCI_NAME "io287pci"
#define IO287CHILD_NAME "io287dev"

#define ZX_PLANE_DEVICE_TREE 0
#define ZX_CLASS_BUS 1
#define ZX_CLASS_BLOCK 2
#define ZX_CLASS_NETWORK 3
#define ZX_CLASS_DISPLAY 4
#define ZX_CLASS_INPUT 5
#define ZX_CLASS_SERIAL 6
#define ZX_RES_IO 0x0001u
#define ZX_NONE 0xFFFFFFFFu

struct io287bus_softc {
    device_t pci;
    int nodes;
};

struct io287bus_ivar {
    zx_u32 node;
    zx_u32 vendor;
    zx_u32 device;
    zx_u32 class_code;
    zx_u32 revision;
    zx_u32 class_id;
    char name[32];
};

static const struct zx_io287_ops *io287_nb_ops;

/* Nexus identify: create the bus once the framework is available. */
static void io287bus_identify(driver_t *driver, device_t parent)
{
    if (io287_nb_ops == NULL)
        return;
    if (device_find_child(parent, IO287BUS_NAME, -1) == NULL)
        BUS_ADD_CHILD(parent, 0, IO287BUS_NAME, -1);
}

/* Copy one ABI node snapshot into a child's private ivars. */
static struct io287bus_ivar *io287bus_ivar_for(device_t child,
                                               const struct zx_io287_info *info)
{
    struct io287bus_ivar *ivar = device_get_ivars(child);
    if (ivar == NULL)
        return (NULL);
    ivar->node = info->id;
    ivar->vendor = info->vendor;
    ivar->device = info->device;
    ivar->class_code = info->class_code;
    ivar->revision = info->revision;
    ivar->class_id = info->class_id;
    strlcpy(ivar->name, info->name, sizeof(ivar->name));
    return (ivar);
}

/* Publish BARs and the interrupt line as newbus resources. */
static void io287bus_resources(device_t child, const struct zx_io287_info *info)
{
    for (zx_u32 i = 0; i < info->bar_count; i++) {
        const struct zx_io287_resource *bar = &info->bars[i];
        if (bar->size == 0)
            continue;
        int type = (bar->flags & ZX_RES_IO) ? SYS_RES_IOPORT : SYS_RES_MEMORY;
        bus_set_resource(child, type, (int)i, bar->base, bar->size);
    }
    if (info->irq_line != 0xFF)
        bus_set_resource(child, SYS_RES_IRQ, 0, info->irq_line, 1);
}

/* Attach one IO/287 function below the pci child. */
static void io287bus_add_function(device_t bus, const struct zx_io287_info *info)
{
    device_t child = BUS_ADD_CHILD(bus, 0, IO287CHILD_NAME, -1);
    if (child == NULL)
        return;
    struct io287bus_ivar *ivar = malloc(sizeof(*ivar), M_DEVBUF,
                                        M_WAITOK | M_ZERO);
    device_set_ivars(child, ivar);
    if (io287bus_ivar_for(child, info) == NULL) {
        free(ivar, M_DEVBUF);
        device_set_ivars(child, NULL);
        return;
    }
    device_set_desc_copy(child, info->name);
    io287bus_resources(child, info);
}

/* Attach: walk the IO/287 device tree and create newbus children. */
static int io287bus_attach(device_t dev)
{
    struct io287bus_softc *sc = device_get_softc(dev);
    zx_u32 root;
    zx_u32 node;

    sc->pci = dev;
    root = io287_nb_ops->plane_root(ZX_PLANE_DEVICE_TREE);
    if (root == ZX_NONE) {
        bus_attach_children(dev);
        return (0);
    }

    for (node = io287_nb_ops->first_child(root, ZX_PLANE_DEVICE_TREE);
         node != ZX_NONE;
         node = io287_nb_ops->next_sibling(node, ZX_PLANE_DEVICE_TREE)) {
        struct zx_io287_info info;
        if (io287_nb_ops->info(node, &info) != 0)
            continue;
        /* The pci node is the bus itself; its children are the functions
         * newbus should probe. */
        if (info.class_id == ZX_CLASS_BUS && info.bus_kind != 1) {
            zx_u32 function =
                io287_nb_ops->first_child(node, ZX_PLANE_DEVICE_TREE);
            for (; function != ZX_NONE;
                 function = io287_nb_ops->next_sibling(
                     function, ZX_PLANE_DEVICE_TREE)) {
                struct zx_io287_info child_info;
                if (io287_nb_ops->info(function, &child_info) != 0)
                    continue;
                io287bus_add_function(dev, &child_info);
                sc->nodes++;
            }
            continue;
        }
        if (info.bus_kind == 1) {
            io287bus_add_function(dev, &info);
            sc->nodes++;
        }
    }
    device_printf(dev, "IO/287 tree bound: %d function(s)\n", sc->nodes);
    bus_attach_children(dev);
    return (0);
}

/* Expose the typed node properties through bus_read_ivar(). */
static int io287bus_read_ivar(device_t dev, device_t child, int which,
                              uintptr_t *result)
{
    struct io287bus_ivar *ivar = device_get_ivars(child);
    (void)dev;
    if (ivar == NULL)
        return (ENOENT);
    switch (which) {
    case 0:
        *result = ivar->vendor;
        return (0);
    case 1:
        *result = ivar->device;
        return (0);
    case 2:
        *result = ivar->class_code;
        return (0);
    case 3:
        *result = ivar->revision;
        return (0);
    case 4:
        *result = ivar->node;
        return (0);
    default:
        return (ENOENT);
    }
}

static device_method_t io287bus_methods[] = {
    DEVMETHOD(device_identify, io287bus_identify),
    DEVMETHOD(device_attach, io287bus_attach),
    DEVMETHOD(bus_read_ivar, io287bus_read_ivar),
    DEVMETHOD(bus_alloc_resource, bus_generic_alloc_resource),
    DEVMETHOD(bus_release_resource, bus_generic_release_resource),
    DEVMETHOD(bus_activate_resource, bus_generic_activate_resource),
    DEVMETHOD(bus_deactivate_resource, bus_generic_deactivate_resource),
    DEVMETHOD(bus_setup_intr, bus_generic_setup_intr),
    DEVMETHOD(bus_teardown_intr, bus_generic_teardown_intr),
    DEVMETHOD_END
};

static driver_t io287bus_driver = {
    IO287BUS_NAME,
    io287bus_methods,
    sizeof(struct io287bus_softc),
};

DRIVER_MODULE(io287bus, nexus, io287bus_driver, 0, 0);

void zx_io287_newbus_bind(const struct zx_io287_ops *ops)
{
    io287_nb_ops = ops;
}
