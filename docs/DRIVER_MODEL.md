# Driver model

This is the driver and extension model the 规则 section of `CLAUDE.md` (rules 48–53) sets
for Zhaoxu OS, written against what the tree implements today. Status is
stated per item; nothing unbuilt is described as working.

## FHS 3.0+ root (rule 48)

The live root is the initramfs lower plus a ramfs copy-up. The Makefile
creates the FHS top-level directories in the staged root even when nothing
populates them yet:

```text
/            root
/bin         essential commands and the Ring3 programs
/boot        boot assets mirrored from the ESP
/dev         device nodes (the devfs view is served from /proc and /sys today)
/etc         configuration
/home        user home directories
/lib         dependencies loaded by plain filename
/lib64       reserved for 64-bit-only libraries
/media       removable media mount points
/mnt         data volume mount point (ZHAOXUDATA)
/opt         optional packages
/proc        kernel process information
/root        root home directory
/run         runtime state (/run/os-release is published at boot)
/sbin        system binaries
/srv         service data
/sys         kernel and device information
/tmp         temporary files
/usr         user hierarchy (bin, lib, share)
/var         variable data
```

`/bin`, `/boot`, `/etc`, `/proc`, `/run`, `/sys`, `/tmp`, `/usr` and `/mnt`
are populated already; the rest exist as empty directories until a service
uses them.

## Userland Driver: `.udrv` (rule 49, one per driver per rule 60)

A userland driver is a bundle, not a bare executable, and there is one bundle
per driver:

```text
/bin/drivers/ahci.udrv/
├── manifest        # key=value: name, version, abi=ZXE-1, executable
└── executable      # ZXE v1 image built from ahci_main.c + ahci.adb
```

- `tools/udrv-pack.py --name ahci --version 1 out/ahci.zxe out/ahci.udrv`
  builds the bundle; `tools/udrv-check.py out/ahci.udrv` validates it.
- The shipped set is `serial`, `ps2`, `rtc`, `ahci`, `ide`, `nvme`, `sdhci`,
  `usb_msc`, `virtio_scsi`, `mpt_scsi`, `e1000`, `hda`, `ehci`, `ohci`,
  `i2c` and `spi`.  Each bundle links exactly one driver source
  plus `apps/drivers/common/runtime.c`; the old multi-driver
  `/bin/drivers.udrv` service no longer exists.
- `process_spawn(path)` resolves a bundle by reading `path/executable`.  A
  kernel boot spawn of `/bin/drivers/<name>.udrv` gets the identity map and
  the MMIO capability; a Ring3 process cannot grant itself either.
- The kernel gives each bundle its own channel through
  `kernel/include/dev.h`: a header page (requests + that driver's disk table),
  a DMA page, an input page, and one shared log page drained only by
  `serial.udrv`.  `kernel/proc/dev.c` builds the global disk table from the
  ready block drivers and routes each READ/WRITE/FLUSH to the owning channel;
  input rings and the RTC are found by capability bits (`DEV_CAP_*`).
- A `.udrv` is never renamed to `.kext` (rules 60/61).  `casper/vga10h.kext`
  stays absent until a real single-driver OS_5P kext exists.
- `/bin/display.udrv` (KMS service) is a separate bundle; the kernel grants
  the trusted display capability by matching the bundle path or its
  `executable`.  The retired ext4 service no longer ships (rule 45).

## Kernel Extension: kext (rule 50)

A kext is an OS_5P kernel extension: a dynamic module that is loaded into the
kernel address space and runs in ring 0.

- The format, ABI and bundle layout are **OS_5P's own design**. They are not
  compatible with the macOS XNU kext format, ABI or bundle layout.
- Implemented in `kernel/kext/loader.c` and `kernel/include/kext.h`:
  - A bundle is `<name>.kext/` with `manifest` (`name`, `version`,
    `abi=OS5P-KEXT-1`, `slot`, `entry`) and `payload`.
  - The payload is an ELF64 executable linked at one fixed 16 MiB slot in
    the window `0xffffffff88000000..0xffffffff90000000` (eight slots between
    the kernel stack window and the kernel heap). Loading maps each PT_LOAD
    segment at its link address, so there is no runtime relocation.
  - Payload code reaches the core only through `struct kext_env`: the ABI
    version, the console logger, the versioned `struct zx_core_services`
    table, the IO/287 ops table, and `register_driver()`.
  - `kext_unload()` calls the kext's shutdown hook, force-unregisters every
    driver the kext registered (stopping its devices first), and unmaps the
    image pages.
  - Service table ABI v8 adds `register_driver`/`unregister_driver` to
    `struct zx_io287_ops`; a kext driver is a normal `struct io287_driver`
    with personalities, so IOKit-style matching and start apply unchanged.
- Bundles live under `/lib/kext` (rule 62: `/boot` carries boot assets only).
  `KEXT_BOOT_TEST=1` loads `/lib/kext/selftest.kext`, whose driver claims the
  PCI host bridge; the serial log ends with `[kext] selftest PASS`.

## NKE: Network Kernel Extension (rule 52)

An NKE is a kext subtype that attaches to the BSD network stack inside the
personality — packet filters, socket filters and protocol extensions. It is
loaded into the kernel like any kext and is not an IO/287 driver.

- Status: not implemented; it depends on the kext loader and on the network
  stack being brought up (M4).

## Statically linked BSD drivers (rule 51)

The BSD-native subsystems — VFS, TCP/IP, cdev, pf, NFS — are compiled into the
single OS_5P kernel image. They are not separate kexts, are not loaded later,
and exist in the kernel address space from boot.

- Current state: the FreeBSD 15.1 object set is linked into the same image as
  the Yuanshuo core (`tools/freebsd-link.sh`, `LINK=0`, zero undefined
  symbols), which is exactly this rule's shape. Nothing is loaded on demand.
- The machine port (pmap ownership, interrupts, timer, `cn(4)` backend) is
  still what keeps that image from running the BSD subsystems; the linker
  side is done.

## IO/287 status (the IOKit role)

IO/287 owns the in-kernel device tree. Implemented and exercised at every boot:

- **PCI provider** (`kernel/io287/pci.cpp`): root → `pci` → function nodes; vendor,
  device, class/revision/interface, subsystem IDs, decoded BARs with base and
  size (I/O, 32-bit, 64-bit, prefetch), interrupt line/pin and MSI/MSI-X
  capability bits. Config space comes from the ACPI MCFG ECAM window when the
  RSDP provides one (all buses behind PCIe bridges become visible) and falls
  back to mechanism #1 otherwise. No consumer has to re-read configuration
  space.
- **Registry** (`kernel/io287/core.cpp`): typed properties, parent/child links,
  refcounts, and a published/started/terminated state per node.
- **Matching**: a driver publishes a personality list (class mask/value,
  vendor, device, compatible text, priority); the highest-priority personality
  claims the node. `probe` and `start` run outside the registry lock.
- **Lifetime**: `io287_terminate()` runs the driver's `stop`, releases the
  node and lets a later probe attach it again; drivers cannot be unregistered
  while a device is started. Lifecycle notifiers observe published/started/
  terminated events.
- **Service lookup**: `io287_service_named()` and `io287_first_of_class()` give
  the block/network/display families a way to find a started service without
  knowing vendor IDs.
- **Power**: `io287_set_power_state()` calls the driver hook and records the
  state.
- **Client lifetime**: `io287_open()`/`io287_close()` are the IOService
  open/close pair.  Each node tracks its client count and the driver may veto
  an open from its `open` hook; the close hook receives the same open type.
  The framework refuses to open a node that is not started.
- **waitForService**: `io287_wait_for_service()` polls the started-service
  index with a millisecond timeout, so a personality or kext can wait for a
  block or display service without knowing its vendor ID.
- **Registry planes**: `io287_plane_root()` plus `first_child_of()` /
  `next_sibling_of()` expose the device-tree plane (every published node) and
  the service plane (started nodes only), mirroring IORegistry planes.
- **IORegistry properties**: every published node gets `IOName`,
  `IOProviderClass`, `IOClass` and `IOUnit` automatically, next to the bus
  provider's `vendor`/`device`/`class`/`compatible` entries.
- **Client family**: the C ABI registers a personality driver per class
  family; the FreeBSD bridge now registers block, display, network, serial and
  input clients and opens each matched service after the probe.
- **Self-test**: `io287_selftest()` walks the tree, matches and starts a node,
  checks service lookup and power bookkeeping, terminates and reattaches it.

**FreeBSD bind**: the core service table is version 7 and carries
`const struct zx_io287_ops *io287` (`kernel/personality/freebsd/core_abi.h`),
including `register_client()`/`probe()` plus open/close, waitForService and
registry traversal.  `io287_newbus.c` is a nexus-attached newbus bus driver:
identify creates `io287bus0`, attach walks the IO/287 tree with the plane
iterators and creates `device_t` children, publishes BARs/IRQ through
`bus_set_resource()`, stores vendor/device/class/revision/node ivars, and
hands the children to newbus with `bus_attach_children()`. The combined OS_5P image links the
real personality entry (`port.c`, `io287_bridge.c`) and, at boot, the BSD side
registers block and display drivers with IO/287; IO/287 matches the published
PCI nodes and calls back:

```text
OS5P port enter
BSDBRG register block+display drivers
BSDDEV pci0:1.0 class 4 id 0x1234:0x1111 bars 3 irq 255 power 1
BSDDEV pci0:31.2 class 2 id 0x8086:0x2922 bars 6 irq 10 power 1
BSDBRG attached 2 node(s), table 2
OS5P bridge parked, core resumes
```

So the personality creates and drives its device entries from IO/287 nodes
without probing PCI itself. The default image then hands the CPU back to the
core (restoring the core GS base) and Aqua starts; `bsd=full` continues into
`mi_startup()`, which today runs the sysinit table through the tunables and
copyright entries and stops at `SI_SUB_VM` — the FreeBSD VM/pmap machine-port
slice is still the gate before newbus/CAM/ifnet. Those subsystems are **not**
claimed as working yet. Build the combined image with `make os5p-iso` (or
`make os5p-full-iso`) after producing `out/os5p.elf` in the FreeBSD VM
(`tools/freebsd-vm.py --link`, then `tools/freebsd-recv.py`).
`out/os5p.elf` is a boot image for development, not an install medium: the
combined ELF is ~74 MB and the installer's default 64 MiB ESP plus its
`KERNEL_MAX_BYTES` cap cannot hold it, so the shipped setup ISO stays
core-only.

## Ownership summary

| Component | Runs in | Loaded | Namespace |
| --- | --- | --- | --- |
| Yuanshuo core | ring 0 | built into the image | `yuanshuo_` |
| IO/287 framework | ring 0 | built into the image | `io287_` |
| BSD subsystems (VFS, TCP/IP, cdev, pf, NFS) | ring 0 | built into the image | FreeBSD's own names |
| kext / NKE | ring 0 | dynamic, later | `yuanshuo_`/`io287_` + manifest |
| Userland driver (`.udrv`) | ring 3 | started by the core | ZXE image inside the bundle |

The architecture follows XNU (rule 53): a Mach-role core (Yuanshuo), a BSD
role (FreeBSD 15.1 personality) and an IOKit-role framework (IO/287), in one
kernel image.
