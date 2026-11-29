/*
 * Zhaoxu OS - OS_5P FreeBSD personality: console port.
 *
 * The core owns COM1.  The personality's cn(4) backend forwards kernel printf
 * output to the core console through the service table, so both kernels share
 * one serial line while the core keeps the UART.
 */
#include <sys/param.h>
#include <sys/types.h>
#include <sys/cons.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <machine/cpufunc.h>
#include <machine/md_var.h>
#include <machine/pcb.h>
#include <machine/pcpu.h>
#include <machine/specialreg.h>

#include "core_abi.h"
#include "io287_bridge.h"
#include "io287_newbus.h"
#include "vfs.h"

static const struct zx_core_services *zx;

/* Applied from the core's limine_boot.c before the first FreeBSD call. */
void yuanshuo_apply_relocations(void);

/* init_main.c: the sysinit table runner, reached only with bsd=full. */
void mi_startup(void);

/* Direct COM1 diagnostics: the core's log ring is drained by the Ring3
 * driver service, which is not running yet when the personality starts.
 * These markers are the only reliable view of how far mi_startup() gets. */
static void zx_uart_putc(char c)
{
	while ((inb(0x3F8 + 5) & 0x20) == 0)
		;
	outb(0x3F8, (uint8_t)c);
}

static void zx_uart_text(const char *text)
{
	while (*text)
		zx_uart_putc(*text++);
}

/* Set by init_main.c's patched mi_startup loop; prints the high byte of each
 * subsystem id on the core console so the boot log shows how far the sysinit
 * table got. */
extern void (*zx_sysinit_hook)(unsigned int);

static void zx_sysinit_trace(unsigned int subsystem)
{
	static const char hex[] = "0123456789abcdef";

	zx_uart_text("BSDSYS ");
	for (int i = 0; i < 8; i++)
		zx_uart_putc(hex[(subsystem >> (28 - i * 4)) & 0xF]);
	zx_uart_putc('\n');
}

/* thread0 needs a kernel stack before mi_startup() runs; the core's heap is
 * not a FreeBSD vm_offset_t allocation yet, so the first slice uses a static
 * aligned region in the personality image. */
static char zx_kstack[64 * 1024] __aligned(16);
static struct pcpu zx_pcpu;

/* The core console always exists, so the backend is always usable. */
static void
zx_cnprobe(struct consdev *cp)
{
	cp->cn_pri = CN_REMOTE;
}

static void
zx_cninit(struct consdev *cp)
{
	(void)cp;
}

static void
zx_cnterm(struct consdev *cp)
{
	(void)cp;
}

static void
zx_cngrab(struct consdev *cp)
{
	(void)cp;
}

static void
zx_cnungrab(struct consdev *cp)
{
	(void)cp;
}

/* Polled input stays unimplemented until traps forward the keys. */
static int
zx_cngetc(struct consdev *cp)
{
	(void)cp;
	return (-1);
}

/* Put one byte on the core console; cnputc expands newlines itself. */
static void
zx_cnputc(struct consdev *cp, int c)
{
	char ch = (char)c;

	(void)cp;
	if (zx != NULL && zx->console_write != NULL)
		zx->console_write(&ch, 1);
}

static const struct consdev_ops zx_cons_ops = {
	.cn_probe = zx_cnprobe,
	.cn_init = zx_cninit,
	.cn_term = zx_cnterm,
	.cn_getc = zx_cngetc,
	.cn_putc = zx_cnputc,
	.cn_grab = zx_cngrab,
	.cn_ungrab = zx_cnungrab,
};

static struct consdev zx_cons = {
	.cn_ops = &zx_cons_ops,
	.cn_pri = CN_REMOTE,
	.cn_name = "zxcore",
};

/* Port entry: the core passes the filled service table. */
int
freebsd_personality_port_start(struct zx_core_services *services)
{
	static const char hello[] = "OS_5P: FreeBSD personality executing\n";

	uint64_t saved_gsbase;

	zx = services;
	if (services == NULL || services->version != ZX_CORE_SERVICES_VERSION)
		return (EINVAL);
	saved_gsbase = rdmsr(MSR_GSBASE);
	zx_uart_text("OS5P port enter\n");
	/* Rule 51: the personality's device table comes from IO/287.  Register
	 * the block/display drivers and let the framework match published PCI
	 * nodes before any FreeBSD subsystem starts. */
	if (services->io287 != NULL) {
		zx_io287_bridge_attach(services->io287);
		/* Newbus consumes the same table once SI_SUB_CONFIGURE runs. */
		zx_io287_newbus_bind(services->io287);
	}
	/* Rule 51: devices belong to IO/287, not to newbus.  The personality
	 * keeps the versioned device table and builds newbus children from it;
	 * it never walks PCI configuration space itself.  Say so on the shared
	 * console once the core has handed the table over. */
	if (services->io287 != NULL && services->io287->count != NULL) {
		static const char io287_ready[] =
		    "OS_5P: IO/287 device table bound\n";
		services->console_write(io287_ready,
		    (zx_u32)(sizeof(io287_ready) - 1));
	}
	/* The VFS provider registers itself from SI_SUB_MOUNTROOT, after the
	 * vnode layer and root mount exist; it needs this table to reach
	 * vfs_register. */
	freebsd_vfs_set_services(services);
	/* First prove the personality runs: write straight through the table,
	 * before any FreeBSD console state is touched.  cnadd() is enabled once
	 * this boot is known to reach the core's scheduler. */
	if (services->console_write != NULL) {
		services->console_write(hello, (zx_u32)(sizeof(hello) - 1));
		services->console_write("OS_5P: console table bound\n", 27);
	}
	(void)zx_cons;

	/* FreeBSD's locks and printf dereference curthread, so thread0/proc0,
	 * its stack and the GS-based per-CPU area come before any FreeBSD
	 * output.  proc_linkup0() allocates a ksiginfo from a UMA zone that
	 * mi_startup() has not created yet, so only the linkage fields are
	 * set here; proc0_init() fills the rest from its sysinit. */
	TAILQ_INIT(&proc0.p_threads);
	LIST_INIT(&thread0.td_contested);
	LIST_INIT(&thread0.td_lprof[0]);
	LIST_INIT(&thread0.td_lprof[1]);
	thread0.td_proc = &proc0;
	thread0.td_flags = TDF_INMEM;
	TAILQ_INSERT_TAIL(&proc0.p_threads, &thread0, td_plist);
	proc0.p_numthreads = 1;
	proc0.p_ksi = NULL;
	thread0.td_kstack = (vm_offset_t)zx_kstack;
	thread0.td_kstack_pages = sizeof(zx_kstack) / PAGE_SIZE;
	set_top_of_stack_td(&thread0);
	thread0.td_pcb =
	    (struct pcb *)(thread0.td_md.md_stack_base - sizeof(struct pcb));

	/* Resolve the image's ifunc slots (bzero/memcpy variants) now that the
	 * core's IDT can report a fault and GS points at the per-CPU area. */
	wrmsr(MSR_GSBASE, (uint64_t)&zx_pcpu);
	zx_uart_text("OS5P reloc start\n");
	yuanshuo_apply_relocations();
	zx_uart_text("OS5P reloc done\n");
	pcpu_init(&zx_pcpu, 0, sizeof(struct pcpu));
	PCPU_SET(curthread, &thread0);

	if (services->console_write != NULL) {
		services->console_write("OS_5P: thread0 ready\n", 22);
		services->console_write("OS_5P: entering mi_startup\n", 28);
	}
	zx_sysinit_hook = zx_sysinit_trace;

	/* bsd=full runs the whole FreeBSD init (and stops at the VM machine-port
	 * gate today).  The default parks the personality after the IO/287
	 * device bridge and hands the CPU back to the core, restoring the core's
	 * GS base so its per-CPU data keeps working. */
	if (services->bsd_full == 0) {
		wrmsr(MSR_GSBASE, saved_gsbase);
		zx_uart_text("OS5P bridge parked, core resumes\n");
		return (0);
	}
	zx_uart_text("OS5P mi_startup enter\n");
	mi_startup();
	zx_uart_text("OS5P mi_startup returned\n");
	return (0);
}
