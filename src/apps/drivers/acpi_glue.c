/*
 * Zhaoxu OS - C glue for the SPARK ACPI driver (drivers/acpi.adb).
 *
 * Port I/O and MMIO access already live in the shared driver glue
 * (apps/drivers/glue.c); this file adds only the CPU-control primitives and
 * the logging entry points the Ada package imports.  The ACPI bundle runs in
 * Ring3 with IOPL=3 and the 0..4 GiB identity map.
 */
#include <kprintf.h>
#include <types.h>

/* IOPL=3 lets a Ring3 driver toggle interrupts, matching the kernel helper. */
void acpi_cpu_cli(void)
{
    __asm__ volatile("cli");
}

/* HLT is CPL0-only, so the idle loop spins instead of faulting in Ring3. */
void acpi_cpu_halt(void)
{
    for (;;)
        __asm__ volatile("pause");
}

void acpi_spin(u32 iterations)
{
    volatile u32 counter = iterations;
    while (counter--)
        __asm__ volatile("pause");
}

void acpi_triple_fault(void)
{
    /* A Ring3 process cannot triple-fault the machine; trap instead so the
     * kernel reaps this driver rather than taking a machine reset. */
    __asm__ volatile("int $0x0e");
    for (;;)
        __asm__ volatile("pause");
}

void acpi_log_fail(const char *reason, u64 value)
{
    kprintf("[acpi] %s (0x%llx)\n", reason ? reason : "failure", value);
}

void acpi_log_tables(u32 revision, const char *oem, u32 tables, u32 use_xsdt)
{
    kprintf("[acpi] RSDP r%u, OEM %.6s, %u tables (%s)\n", revision,
            oem ? oem : "??????", tables, use_xsdt ? "XSDT" : "RSDT");
}

void acpi_log_fadt(u32 revision, u32 pm1a, u32 pm1b, u32 smi, u32 slp_valid,
                   u32 slp)
{
    kprintf("[acpi] FADT r%u, PM1a 0x%x, PM1b 0x%x, SMI 0x%x, "
            "S5 %s0x%x\n", revision, pm1a, pm1b, smi,
            slp_valid ? "" : "unavailable ", slp);
}

void acpi_log_no_fadt(void)
{
    kprintf("[acpi] no FADT; power management unavailable\n");
}

void acpi_log_reset(u32 space, u64 address, u32 value)
{
    kprintf("[acpi] reset via space %u at 0x%llx value 0x%x\n", space,
            address, value);
}

void acpi_log_fallback(void)
{
    kprintf("[acpi] falling back to the legacy reset path\n");
}

void acpi_log_halted(void)
{
    kprintf("[acpi] poweroff issued; waiting\n");
}

void acpi_log_ext_checksum(void)
{
    kprintf("[acpi] extended RSDP checksum rejected\n");
}
