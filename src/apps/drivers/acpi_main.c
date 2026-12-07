/*
 * Zhaoxu OS - ACPI driver bundle entry (one driver per .udrv, rule 60).
 *
 * The shared header carries the RSDP physical address from Limine, so this
 * bundle parses the RSDT/XSDT, FADT and DSDT _S5 package once at start-up and
 * then idles.  Poweroff/reset live behind the exported acpi_* entry points;
 * the kernel keeps its own reset fallback for the paths a Ring3 driver cannot
 * reach (HLT is CPL0).
 */
#include <acpi.h>
#include <dev.h>
#include <kprintf.h>
#include <types.h>

#include "common/runtime.h"

static int acpi_start(struct dev_header *header)
{
    if (!header || !header->rsdp) {
        kprintf("[acpi] no RSDP in the boot header\n");
        return 0;
    }
    acpi_init(header->rsdp);
    const struct acpi_info *info = acpi_get_info();
    if (info && info->present) {
        kprintf("[acpi] driver ready: OEM %.6s, %u tables, reset=%s\n",
                info->oem_id, info->table_count,
                info->reset_supported ? "ACPI" : "legacy");
    }
    u64 dmar = acpi_dmar_address();
    if (dmar)
        kprintf("[acpi] DMAR at 0x%llx\n", dmar);
    return 0;
}

int user_main(long *stack)
{
    static const struct driver_ops ops = {
        "acpi", DEV_CAP_LOG, 0, acpi_start, 0, 0, 0, 0, 0
    };
    return driver_runtime_main(stack, &ops);
}
