#ifndef ZHAOXU_IO287_INTERNAL_H
#define ZHAOXU_IO287_INTERNAL_H

#include <io287.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bus backends register their devices through these; callers do not hold
 * the registry lock.  A provider fills identity, resources and properties,
 * then calls io287_device_publish() so drivers only ever see complete nodes. */
u32 io287_add_device(const char *name, u32 parent, u8 bus_kind,
                     u32 bus, u32 slot, u32 function,
                     u32 vendor, u32 device, u32 class_code);
void io287_device_identity(u32 id, u32 revision, u32 prog_if,
                           u32 subsystem_vendor, u32 subsystem_device);
void io287_device_class(u32 id, u32 class_id);
void io287_device_bar(u32 id, u32 index, const struct io287_resource *res);
void io287_device_irq(u32 id, const struct io287_irq *irq);
void io287_device_publish(u32 id);
/* Bus/provider nodes have no driver but are services: mark them started so
 * io287_service_named() and the personality bridge can find them. */
void io287_device_start_service(u32 id);
void io287_device_prop_u64(u32 id, const char *name, u64 value);
void io287_device_prop_text(u32 id, const char *name, const char *text);

void io287_pci_enumerate(void);
/* Parse RSDP -> XSDT/RSDT -> MCFG and switch config space to ECAM.  Called
 * before enumeration; a zero or unparsable RSDP keeps legacy CF8. */
void io287_pci_configure(u64 rsdp);
/* Clear the provider's cached bus-node id so a re-initialised registry
 * enumerates from scratch instead of pointing at a stale slot. */
void io287_pci_reset(void);

#ifdef __cplusplus
}
#endif

#endif
