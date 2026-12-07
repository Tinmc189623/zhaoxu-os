<div align="center">

# Zhaoxu OS

**A hybrid-kernel operating system for x86_64**

OS_5P · Aqua Desktop Environment · Limine · ZXE v1

<kbd>Hybrid kernel</kbd> <kbd>Ring 3 drivers</kbd> <kbd>UEFI + Legacy BIOS</kbd> <kbd>MBR + GPT</kbd> <kbd>FAT32 + btrfs</kbd>

[OSHub](https://oshub.org/projects/zhaoxu-os) · [GitHub](https://github.com/Tinmc189623/zhaoxu-os) · [GitCode](https://gitcode.com/2503_94276351/zhaoxu-os)

**Current version: 0.8.2 「Cedar」, kernel 0.8.3, build 2026-12-03**. Version history in [CHANGELOG.md](CHANGELOG.md)

</div>

---

Zhaoxu OS boots through **Limine** on UEFI and legacy BIOS from a single hybrid ISO. **OS_5P** is the hybrid kernel: **Yuanshuo** (the C microkernel core), **IO/287** (the in-kernel device framework) and the **FreeBSD BSD layer**. In the installed system, hardware drivers, the **Aqua Desktop Environment**, **Desktop Window Compositor** and **Desktop Window Manager** all run in Ring 3. Applications are **ZXE v1.1** executables using the **Z64 1.0** system interface. The ISO is a setup disc and never starts that desktop.

## Release 0.8.2

0.8.2 extends the program interface: ZXE v1.1 dynamic loading, the full Linux-style syscall surface through `int 0x80`, a working software OpenGL 1.1 fixed-function pipeline, GBM buffer management, a fuller Wayland core server, and an ACPI Ring3 driver. The setup disc, btrfs install path, Aqua desktop and Ring3 driver model from 0.8.1 are unchanged.

**Program interface**

- **ZXE v1.1** adds soname, rpath, interpreter and per-symbol minor-version tables. `tools/zxe-pack.py` writes them, `tools/zxe-check.py` validates them, `kernel/proc/zxe_loader.c` enforces them, and `user/ld-zxe/` is the Ring3 dynamic linker; `dlopen`/`dlsym`/`dlclose` are exercised by `/data/ZTESTDL.ZXE`.
- **`int 0x80` surface 0-187** in `kernel/proc/syscall.c`; calls 0-85 keep the legacy `-1`/`last_error` convention, 86 and up return `-errno`. The Linux ABI batches (118-146 and 148-187) add `openat`/`statx`, directory and vector I/O, `ppoll`/`epoll_pwait`, `clone` threads, positional I/O, `sendfile`, affinity, signal waits, `sysinfo`, `umask`, `fchdir`, `clock_nanosleep` and the scheduler/nice queries. `ABI_BOOT_TEST=1` runs `LINUX_ABI_TEST`, `LINUX_ABI2_TEST` and `CLONE_TEST` at boot.
- **Descriptors** are per process (VFS 3-34, zfd objects from 64), `fork` copies the table, `pipe` is a 64 KiB ring, and `memfd` grows on a positional write past EOF.

**Graphics**

- **OpenGL 1.1** (`user/lib/opengl`) now covers display lists, client vertex arrays, `glDrawArrays`/`glDrawElements`, linear/exp/exp2 fog, polygon fill/line/point modes, polygon offset, point/line sizes, depth/colour masks, depth range, `glTexSubImage2D`, the `glGet*`/`glIs*` queries and the vector/byte entry points, besides the existing matrices, lighting, textures, blending and scissor. `GL_BOOT_TEST=1` renders and reads back each feature.
- **GBM** (`user/lib/gbm`) allocates memfd-backed buffers with map/unmap, descriptor export and a three-buffer surface swap chain; `GBM_BOOT_TEST=1` covers create, map, write, read-back and front-buffer locking.
- **Wayland** (`apps/wayland`) speaks the core protocol, xdg-shell and `wl_shm` over AF_UNIX/SCM_RIGHTS: pool mapping with `resize`/`destroy`, buffer release, frame callbacks, `xdg_wm_base.pong`, `ack_configure`, regions and title/app-id, with the client window composited into the double-buffered KMS scanout.
- **Vulkan 1.0** remains the software ICD with a SPIR-V interpreter and CPU rasterizer (`VK_BOOT_TEST=1`); WSI/swapchain is still absent.

**Drivers and OS_5P**

- **ACPI** is now a real Ring3 bundle (`drivers/acpi.adb` + `apps/drivers/acpi_main.c`): it parses RSDP/RSDT/XSDT/FADT and the DSDT `_S5`, logs the DMAR address, and exposes FADT-based poweroff/reset entry points (`acpi_poweroff`/`acpi_reboot`). The installer's restart still uses the keyboard-controller reset path.
- **AHCI** stays a single bundle with per-port DMA, IDENTIFY, READ/WRITE (DMA and FIS) and FLUSH; the installer and `/media` use it like the other block drivers.
- The **OS_5P image** (`make os5p-iso`, `out/os5p.elf`) links Yuanshuo, IO/287 and the FreeBSD 15.1 VFS/TCP/cdev/pf/NFS object set; the default `KERNEL.ELF` still boots the self-contained core.

**Not part of this release**

- **Mesa.** Mesa 25.3.6 is the intended OpenGL implementation for stock GL applications, but the glibc 2.44 port (`third_party/glibc-port`, `tools/glibc.py`) does not build to `libc.a` yet (NPTL and the netdeps are incomplete), so no Mesa or glibc binary is in the image. The software OpenGL in `user/lib/opengl` is what ships.
- **FreeBSD personality at boot.** `os5p.elf` links the BSD object set, but the default image parks the personality before `mi_startup`; the plain kernel does not yet run FreeBSD's VFS/TCP as its provider.
- **btrfs runtime.** The installer writes a real btrfs root and the host `btrfs check` passes, but the installed system still boots from its initramfs.
- **Networking and audio.** `e1000.udrv` and `hda.udrv` initialise hardware; kernel sockets are `AF_UNIX` only and `hda_play()` has no caller.
- **Symlinks and interval timers.** The transitional VFS has no symlink nodes (`symlinkat` ENOSYS) and there is no `setitimer`.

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
