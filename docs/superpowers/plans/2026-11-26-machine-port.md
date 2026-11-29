# M2 machine port: from handshake to mountroot

Status 2026-11-28 (0.8.1, IO/287 0.8.2): the personality port entry is linked
into the combined OS_5P image and runs.  The service table is ABI v8, so the
BSD side sees open/close, waitForService, the registry planes and kext driver
registration.  At the hand-off it registers block/display/network/serial/input
clients with IO/287, matches the PCI nodes, opens every matched service, and
`io287_newbus.c` (compiled and linked from the FreeBSD VM) materialises the
tree as `device_t` children under `io287bus0` when newbus reaches
`SI_SUB_CONFIGURE`.  Serial proof: `BSDBRG register
block/display/network/serial/input`, `BSDDEV pci0:1.0 ...`,
`BSDDEV pci0:31.2 ...`, `BSDBRG attached N node(s)`, `OS5P bridge parked,
core resumes`.  The default image parks the personality and Aqua starts;
`bsd=full` continues into `mi_startup()`.

The combined image is relinked with 100 renamed core objects (`LINK=0`); the
core half now includes the OS_5P kext loader (`kernel/kext/loader.c`) so a
kext can register its driver families with IO/287 through ABI v8.

`mi_startup()` now runs the sysinit table through `SI_SUB_TUNABLES` and
`SI_SUB_COPYRIGHT`; the trace hook prints `BSDSYS <id>` per entry.  The next
gate is `SI_SUB_VM`: the port still lacks FreeBSD's pmap bootstrap and VM
page arrays, so `vm_mem_init()`/`vm_page_startup()` fault.  After that gate:
`SI_SUB_KMEM`, `SI_SUB_DEVICES`/`SI_SUB_CONFIGURE` (newbus), then the root
mount and the `vfs_mounted` hand-off to the vnode layer.

## What the port owns today

- `kernel/personality/freebsd/boot.c` fills the v6 service table, proves the
  pmap window and calls the port entry.
- `port.c` validates the table, registers the IO/287 device bridge, fabricates
  thread0/proc0 and (with `bsd=full`) calls `mi_startup()`.
- `io287_bridge.c` registers the personality's block/display drivers with
  IO/287 and creates/drives the matched device entries before any FreeBSD
  subsystem starts.
- `vfs.c` implements `zx_vfs_provider` with `kern_*` helpers and compiles in
  the guest (`tools/freebsd-vfs-check.sh`, `VFS_CC=0`).
- `tools/freebsd-link.sh` links the FreeBSD object set with the core objects;
  `tools/freebsd-core-sync.sh` uploads the current core objects and compiles
  `port.c`/`vfs.c`/`io287_bridge.c`; `make os5p-iso` packages the result.

## Why mi_startup stops at SI_SUB_VM

FreeBSD's `mi_startup()` runs the sysinit table and later the init kthread
calls `vfs_mountroot()`.  The early table now executes through
`SI_SUB_TUNABLES` and `SI_SUB_COPYRIGHT`.  The next cluster needs machine
state that the native amd64 boot establishes in `hammer_time()`:

1. FreeBSD's pmap is bootstrapped; our `pmap_glue.c` only records the service
   table, it does not provide `pmap_bootstrap`.  `vm_mem_init()` enters
   `vm_page_startup()` with no `virtual_avail`/`phys_avail`/page arrays.
2. `SI_SUB_KMEM`/`SI_SUB_DEVICES` then need a working `kmem`/`malloc` for
   newbus, cdev and devfs.
3. Mutexes, the message buffer and the console list are initialised; `printf`
   and `cnadd` are used by early sysinits (the direct-COM1 `OS5P`/`BSDSYS`
   markers exist because the core log ring is not drained yet).

Calling the full `mi_startup()` before these exist faults at `SI_SUB_VM`; the
default image therefore parks after the IO/287 bridge and returns to the core.

## Slices

0. **FreeBSD runtime probe.**  `port.c` calls FreeBSD's `printf` after the
   console-table handshake.  If the line appears, libkern and the printf path
   execute before any sysinit; if the image stops at `console table bound`,
   the console mutex/msgbuf and thread0 are prerequisites for even the first
   FreeBSD log line.
1. **thread0/proc0 fabrication.**  Allocate FreeBSD `struct thread`/`struct
   proc` from the core heap in the granted window, initialise the fields the
   early sysinits touch (`td_proc`, `td_ucred`, `td_critnest`, `td_intr_nesting_level`,
   `td_pcb`), set `curthread` for the boot CPU, and run `mi_startup()` on a
   core personality task rather than on the core's boot thread.  Verify: the
   sysinit trace reaches `SI_SUB_VFS` without a fault.
2. **pmap bootstrap agreement.**  `pmap_glue.c` must supply the page-table
   primitives `pmap_bootstrap`/`pmap_growkernel` expect, or the port must adopt
   FreeBSD's pmap for the personality window while the core keeps its own for
   kernel memory.  Verify: `pmap_bootstrap` returns and `vm_page` arrays exist.
3. **console and message buffer.**  `cnadd(&zx_cons)` after the console mutex
   exists; `printf` output then lands on the core console.  Verify: a
   `printf("OS_5P: mi_startup reached\n")` line on the serial log.
4. **mountroot.**  Provide a root device or memory root the vnode layer can
   mount (the initramfs can be exported as a memory disk), let
   `vfs_mountroot()` run, and confirm `vfs_mounted` fires with `MNT_ROOTFS`;
   `vfs_set_provider()` then switches the core's path operations to FreeBSD.
5. **Ring3 exposure.**  After the machine port, route the socket syscalls to
   `sys/netinet`, configure pf and NFS through FreeBSD's own mount/ioctl paths,
   and expose cdev nodes through devfs.

## Verification loop

```sh
make -j4 FREEBSD_PERSONALITY=1 out/kernel.elf
tar -cf build/core-obj.tar -C build kernel initramfs.o
# serve src/ on 8004, then in the VM:
sh tools/freebsd-core-sync.sh
python3 tools/freebsd-vm.py --link
# host: nc -l 8010 > build/os5p.elf ; guest: nc 10.0.2.2 8010 < /tmp/os5p.elf
sh tools/os5p-boot-test.sh
```

Each slice is done only when `OS5P_BOOT=PASS` plus its own new marker appears
in `build/os5p-serial.log`.

Copyright © 2026 Nexsteaduser. All Rights Reserved.
