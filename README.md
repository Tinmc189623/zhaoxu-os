<div align="center">

# Zhaoxu OS

**A hybrid-kernel operating system for x86_64**

OS_5P · Aqua Desktop Environment · Limine · ZXE v1

<kbd>Hybrid kernel</kbd> <kbd>Ring 3 drivers</kbd> <kbd>UEFI + Legacy BIOS</kbd> <kbd>MBR + GPT</kbd> <kbd>FAT32 + btrfs</kbd>

[OSHub](https://oshub.org/projects/zhaoxu-os) · [GitHub](https://github.com/Tinmc189623/zhaoxu-os) · [GitCode](https://gitcode.com/2503_94276351/zhaoxu-os)

**Current version: 0.8.1 「Cedar」, kernel 0.8.2, build 2026-11-28**. Version history in [CHANGELOG.md](CHANGELOG.md)

</div>

---

Zhaoxu OS boots through **Limine** on UEFI and legacy BIOS from a single hybrid ISO. **OS_5P** is the hybrid kernel: **Yuanshuo** (the C microkernel core), **IO/287** (the in-kernel device framework) and the **FreeBSD BSD layer**. In the installed system, hardware drivers, the **Aqua Desktop Environment**, **Desktop Window Compositor** and **Desktop Window Manager** all run in Ring 3. Applications are **ZXE v1** executables using the **Z64 1.0** system interface. The 0.8.1 ISO is a setup disc and never starts that desktop.

## Release 0.8.1

0.8.1 is a **text-mode setup disc**. It installs a btrfs-rooted system, and that installed system — not the ISO — boots the Aqua Desktop Environment from its ESP. Everything below describes this release as shipped; features that only exist as source in the tree are listed separately.

**What the ISO does**

- The Limine menu has one entry, `Install` (`timeout: 1`, no branding text). The kernel plays the boot animation, then runs the installer on an 80x25 framebuffer text console; the ISO never starts the compositor or the desktop.
- The installer writes MBR or GPT, formats a FAT32 ESP (`ZHAOXUEFI`), an optional FAT32 `ZHAOXUDATA`, and the btrfs `ZHAOXUROOT` from an embedded Fedora 45 `mkfs.btrfs` seed; the ESP carries `/boot/limine/KERNEL.ELF`, `MiSans.ttf` and `WALL.RGB` because Limine 12 has no btrfs driver. Disk scan covers AHCI, IDE, NVMe, SD/MMC, USB mass storage, virtio-scsi and LSI Fusion-MPT (VMware lsilogic, QEMU mptsas1068).
- After installation, the installed ESP menu entry (named `Start`) boots that ESP's kernel and the desktop from the installed initramfs. Aqua ships inside the initramfs; the setup medium itself does not launch it.
- The initramfs carries `/bin/csh` (tcsh 6.24.16, built from the pristine tarball by `tools/csh.py`) as the default shell; bash 5.3 stays at `/bin/bash`. The port builds and is packaged, but there is no boot log for it in the tree yet.
- The installer scans AHCI, IDE, NVMe, SD/MMC, USB mass storage, **virtio-scsi** and **LSI Fusion-MPT** disks. The virtio path is the modern virtio-pci transport with control/event/request queues, INQUIRY, READ CAPACITY(10), READ/WRITE(10) and SYNCHRONIZE CACHE(10); the MPT path covers VMware lsilogic (53C1030) and QEMU mptsas1068 with the same request/reply FIFO. QEMU's `scsi-hd` appears as a normal block disk on either HBA.
- The root volume is **btrfs**, not ext4: `tools/btrfs-root.py` builds a 128 MiB `ZHAOXUROOT` seed with Fedora 45's `mkfs.btrfs`, verifies it with `btrfs check`, and packs the non-zero blocks into `/boot/limine/ROOT.BTRFS`. The installer expands it to the partition and raises the superblock and chunk-tree device sizes to the partition size (4 KiB aligned); a host `btrfs check` on the installed partition reports `no error found`.
- **IO/287** exposes the v8 ABI (open/close, waitForService, registry planes, IOKit properties, kext driver registration) and a nexus-attached newbus bridge, `io287_newbus.c`, which creates `device_t` children with BAR/IRQ resources and typed ivars when FreeBSD newbus runs.
- **OS_5P kexts** are loadable: `kernel/kext/loader.c` maps an ELF64 payload from a `<name>.kext` bundle into one fixed 16 MiB slot, hands it `struct kext_env` and lets it register `io287_driver` families through IO/287. `KEXT_BOOT_TEST=1` proves it at boot with `/lib/kext/selftest.kext` (`[kext] selftest PASS`).
- The **kernel** implements ABI 85–105 and 112: brk, anonymous mmap/munmap/mprotect/madvise, per-thread `arch_prctl` FS base, futex, signals (Linux rt_sigframe layout), gettid/exit_group/set_tid_address, prlimit, getrandom, clock_gettime, uname, access and `last_error`. That is the kernel side only: no glibc ships in the image, and the release build keeps `ABI_BOOT_TEST=0`, so the ISO never runs the regression programs in `user/`.
- The initial user stack carries a default envp and an auxv (ELF loader), and the setup disc shows the same animation before the text console takes over.

**Not part of this release**

These names appear in the tree, the plans or the history, but they are not components of the 0.8.1 image; do not treat the release as providing them:

- **FreeBSD personality / OS_5P runtime.** Only the M2 seams are wired. `FREEBSD_PERSONALITY` is off by default; when enabled, `personality_start()` stores the boot info and returns, the FreeBSD entry is a weak symbol, and `mi_startup` is never reached. VFS, TCP/IP, cdev, pf and NFS are not FreeBSD implementations at runtime.
- **IO/287 runtime.** IO/287 exists (`kernel/io287`, `io287_` symbols) and exposes the IOKit-shaped registry, matching, open/close, power and kext-driver registration APIs over ABI v8; the FreeBSD newbus bridge (`io287_newbus.c`) is linked into the combined OS_5P image. The default image still parks the personality before `mi_startup()`, so FreeBSD does not run the device framework at boot yet.
- **btrfs runtime.** The installer writes a real btrfs root (Fedora 45 `mkfs.btrfs` seed, grown to the partition size, verified with `btrfs check` on the host). The installed system still boots from its initramfs and does not mount that root; the in-kernel btrfs filesystem port (`third_party/fedora/45/kernel/fs/btrfs`) is vendored but not built into the VFS provider yet.
- **glibc 2.44.** The port skeleton (`third_party/glibc-port`, `tools/glibc.py`) and the cross toolchain scripts exist, but glibc's sources are not in the tree, its static build is incomplete, and no glibc is in the image.
- **Cross toolchain in the build.** `tools/binutils.py` and `tools/gcc.py` build `x86_64-zhaoxu` binutils/GCC out of tree; the default `make` does not use them and still links the kernel with the host freestanding clang/`ld.lld`.
- **Networking and audio.** `/bin/drivers/e1000.udrv` and `/bin/drivers/hda.udrv` initialise their hardware, but kernel sockets accept `AF_UNIX` only, no IP stack is connected, `hda_play()` has no caller, and input is PS/2.

## Platform

**Boot.** Limine 12.10.0 is used as shipped. UEFI loads `EFI/BOOT/BOOTX64.EFI`; legacy BIOS loads Limine's boot sector and stage 2, which reads `limine.conf` through its own FAT/ISO9660 driver. Both paths enter the Limine protocol implemented in `kernel/boot/limine_boot.c`, which builds the 64 GiB identity map and hands over `struct boot_info`.

**Installer.** The ISO boots straight into setup: the default Limine entry passes `cmdline: install`, and the kernel starts a text-mode setup program on the console, the way an XP setup disc behaves. It walks through welcome, licence, disk selection, GPT/MBR and data-partition choice, a format warning and a progress screen, then stops on a completion screen where ENTER reboots and ESC stays on the text console. No desktop and no compositor run on the medium. GPT is the default, MBR behind an advanced toggle. Custom layout adjusts the FAT32 ESP and an optional FAT32 `ZHAOXUDATA` partition; the btrfs root takes the rest. Because Limine 12 reads FAT and ISO9660 but not btrfs, the ESP carries `KERNEL.ELF`, `MiSans.ttf` and `WALL.RGB` under
`/boot/limine`.

**Kernel.** In OS_5P, **Yuanshuo** owns CPU, memory, scheduling, IPC and the page tables; VFS belongs to the BSD layer (rule 51). User images load in `[1 TiB, 1 TiB + 1 GiB)` at a random 64 KiB-aligned base with W^X enforced. Z64 1.0 syscalls use `int 0x80` with `rax`, `rdi`, `rsi`, `rdx`, `r10`; numbers 0–84 are the legacy surface (files, processes, IPC, block I/O, install, fork/exec, pipes, `dup2`, `ioctl`, `stat`, directories), and 85–105 plus 112 are the glibc-facing block documented above.

**Storage.** `/` is an initramfs-backed rootfs with copy-up to ramfs; `/mnt` is the FAT32 `ZHAOXUDATA` volume or the embedded data mirror. Each Ring3 driver is its own `.udrv` process under `/bin/drivers` (rule 60); the kernel routes each block disk to the channel of the driver that owns it. The retired ext4 service no longer runs or ships. The installed btrfs `ZHAOXUROOT` partition is written and verified by the installer but is not mounted by the running system yet.

**Desktop.** Clients speak the ADE protocol over a named port. Desktop Window Manager owns z-order, focus, dragging and damage; Desktop Window Compositor keeps the system-RAM back buffer and presents damaged rectangles. All drawing replays through `kernel/gfx/render.c`, shared with Ring 3.

## Build

The build system is the Makefile under `src/`. WSL2 is the preferred host on Windows.

```bash
cd src
make -j4                 # kernel, Ring 3 programs and the initramfs
make iso                 # out/zhaoxu-os_x64_{version}_{build}_ld.iso
make run-iso             # UEFI boot in QEMU
make run-bios            # SeaBIOS boot in QEMU
make host-test           # Python host-detection tests
```

A clean ISO build needs `xorriso`, `mtools`, `dosfstools`, `qemu`, OVMF and SeaBIOS firmware, and `ffmpeg` for the wallpaper conversion. The kernel needs a freestanding x86_64 toolchain, `ld.lld` and `objcopy`; Ring 3 drivers are Ada and need a GNAT with Ada 2022 support.

The newlib/ncurses/nano ports are separate, cached builds:

```bash
python3 tools/newlib.py       # PIC newlib 4.6 under $HOME/newlib
python3 tools/posix-ports.py  # support library, ncurses and nano
```

`tools/build.py` is a convenience wrapper, not the build system.

### Try the installer

```bash
make run-install         # ISO plus a blank 256 MiB target image, GPT by default
make run-install-bios    # same target, MBR path
```

The target disk is erased from LBA 0. Use a disposable image or a disk you do not need.

## Screenshots

<table>
<tr>
<td width="50%" align="center">
<img src="docs/shot-desktop.png" width="100%" alt="Aqua desktop">
<br><b>Aqua Desktop Environment</b><br>
<sub>Menu bar, welcome window, calculator, Dock and the compositor cursor at 1920×1080</sub>
</td>
<td width="50%" align="center">
<img src="docs/shot-desktop-apps.png" width="100%" alt="Installed system">
<br><b>Applications and installer</b><br>
<sub>Welcome and calculator clients running on the Aqua desktop; TrueType Chinese text</sub>
</td>
</tr>
<tr>
<td width="50%" align="center">
<img src="docs/shot-install.png" width="100%" alt="Installer target selection">
<br><b>Installer</b><br>
<sub>Target disk list, automatic or custom layout, one confirmation and real stage progress</sub>
</td>
<td width="50%" align="center">
<img src="docs/shot-desktop-install.png" width="100%" alt="Installer custom partitions">
<br><b>Custom partitions</b><br>
<sub>FAT32 ESP size and the optional ZHAOXUDATA data partition; ext4 takes the rest</sub>
</td>
</tr>
</table>

## Known gaps

These are open items, listed so the release notes are not mistaken for a completion claim.

- **OS_5P** does not boot a personality. M2's machine port is unstarted, so M3–M5 have no evidence yet. Rules r5 and r9 need an owner amendment for in-kernel drivers and in-kernel C++.
- **Shell.** GNU bash 5.3 ships as `/bin/bash`; csh is not ported yet. Job control, asynchronous signals and toybox are pending.
- **File systems.** FAT32 is the live data volume. ext4 remains a driver with host tests but is off the install and boot path; the installer creates a btrfs root, while the in-kernel btrfs mount remains a port. FS+ exists as an on-disk format core and host tests, not as the installed root.
- **Graphics.** Rules 37 and 38 are not met: the desktop renders through the Z64 software path. The Vulkan 1.0 ICD has no WSI, descriptors/UBOs, compute or depth; OpenGL 1.1 is a subset.
- **Boot chain.** The OS_5P kext loader is implemented (fixed-slot ELF64 bundles under `/lib/kext`, IO/287 driver registration); 16 one-driver `.udrv` bundles run from `/bin/drivers/` in the initramfs. `vga10h.kext` is not shipped as a renamed udrv: rules 60/61 require a real single-driver kext, which does not exist yet.
- **Ports.** nano 8.4 compiles against newlib and ncurses but is not yet relinked as a ZXE image or started inside the system.
- **Hardware and security.** No network stack, audio or USB HID. Images are unsigned, so Secure Boot must be off; see [SECURITY.md](SECURITY.md).

## Documentation

| Document | Contents |
| --- | --- |
| [CLAUDE.md](CLAUDE.md) | Repository guide; its 规则 section overrides everything else |
| [AGENTS.md](AGENTS.md) | Invariants and the validation checklist |
| [docs/INSTALL.md](docs/INSTALL.md) | Installation, first boot and troubleshooting |
| [docs/architecture/](docs/architecture/) | A4 architecture document and its generator |
| [ROADMAP.md](ROADMAP.md) | What is being built next |
| [SECURITY.md](SECURITY.md) | Reporting vulnerabilities and the security model |
| [CONTRIBUTING.md](CONTRIBUTING.md) | Build, test and pull-request rules |
| [CHANGELOG.md](CHANGELOG.md) | Full release history |
| [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) | Vendored components and font licenses |

## License

This project is licensed under the [GNU General Public License v2.0](LICENSE) (GPL-2.0-only). The FreeBSD BSD layer is BSD-2-Clause and compatible; CDDL-only subsystems stay unlinked. Third-party notices are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

<div align="center">

**Zhaoxu OS, OS_5P**. Built with C / GAS / Ada / C++ / Python.

Copyright (C) 2026 Nexsteaduser, Nexlyh, Tinmc189623. All Rights Reserved. Email: admin@nexsteaduser.com

</div>
