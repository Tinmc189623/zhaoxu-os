# Zhaoxu OS Installation Guide

Applies to Zhaoxu OS 0.8.1 "Cedar", OS_5P kernel 0.8.1. The installation medium is one ISO that boots under UEFI and Legacy BIOS. After installation the target disk holds a FAT32 ESP and a btrfs root volume; the GPT layout also carries a BIOS boot partition, and the kernel lives on the ESP.

This document covers three paths: physical hardware, virtual machines, and graphics-free environments. Before you start, read "Check before installing"; its limits decide whether a given machine can install at all.

---

## Check before installing

### Hardware requirements

| Item | Requirement |
| --- | --- |
| CPU | x86_64 with long mode and NX |
| Memory | 512 MiB minimum, 1 GiB or more recommended |
| Target disk | Disk on a SATA / AHCI controller, whole-disk installation |
| Input | PS/2 keyboard and mouse |
| Display | UEFI GOP, or a 32bpp VBE linear framebuffer under Legacy BIOS |
| Firmware | UEFI or Legacy BIOS/CSM, Secure Boot must be off |
| Installation medium | USB drive or DVD, at least 1 GiB |

A few points need stating up front:

- Current storage drivers cover only AHCI/IDE/SATA/SCSI. NVMe drives, USB hard disks, and USB flash drives are all invisible once the system boots. A USB drive can serve as installation media because the firmware reads the ISO, but the target disk must sit on a SATA controller.
- Input supports PS/2 keyboard and mouse only. A machine with only USB input may accept a few keystrokes through firmware legacy emulation, with no guarantee after boot. Confirm the board has PS/2 ports, or that USB legacy support is enabled in the firmware.
- Secure Boot must be off. Limine's `BOOTX64.EFI` is unsigned, so Secure Boot refuses to boot it.
- Set SATA mode to AHCI. Intel RST, RAID, and Optane modes keep the Ring3 AHCI driver from finding disks. Switching the mode can affect an existing Windows installation, so think it through before changing anything.
- The system has no networking, audio, USB HID, multi-user support, or POSIX compatibility layer yet. Installation steps cannot supply them.

### The target disk is overwritten entirely

The installer chooses the whole disk, never a partition. It scans AHCI, IDE, NVMe, SD/MMC, USB mass-storage, virtio-scsi and LSI Fusion-MPT (VMware lsilogic, QEMU mptsas1068) disks and offers every readable disk with room for the layout, except the live installation medium itself and Zhaoxu data volumes. A disk that already carries a partition table or another filesystem is still offered, marked as existing data, and the format warning says it will be erased. It rewrites from LBA 0: MBR/GPT, stage1/stage2, ESP, and btrfs root are all rebuilt. **You must confirm once before anything is written.**

This means:

- Existing Windows, Linux, and data partitions on the target disk disappear with it.
- The window lists up to four targets. It preselects the first one; click another row to switch. If more than four qualify, disconnect the extra disks so the list is unambiguous.
- Target detection reads the first sector and the ISO volume descriptor. Blank disks and disks whose boot sector carries Limine's `EB 3C 90` + `LIMINE` signature become `target` candidates. Any other readable disk with a partition table becomes a `foreign` candidate: it is just as installable, but the list marks it `(existing data)` and the confirmation screen spells out the erasure. A USB stick written with this ISO carries the `ZHAOXU_OS` ISO9660 label and is recognized as `media`, never as a target. Some Linux or Windows disks also carry Limine, so confirm the disk is truly expendable; if unsure, unplug it.
- A disk that already holds Zhaoxu OS is recognized as a reinstall target; reinstalling wipes the old system just the same.

### How large the target disk must be

The recognition threshold is 2048 + 70000 + 262144 512-byte sectors (ESP minimum plus the 128 MiB btrfs seed minimum), about 163 MiB. Smaller disks never appear in the `target` role.

In practice start at 256 MiB, matching `out/target.img` used by QEMU regression. 1 GiB or more gives room to spare. The ESP is at most 64 MiB, everything else goes to the btrfs root, and fonts plus wallpaper take about 11 MiB.

---

## 1. Get the ISO

### Build from source

`version.cfg` at the repository root is the only version source. The build entry point is Ruby; `tools/build.rb --check` prints the tool matrix for the current host and what is missing.

Linux, macOS, WSL2:

```bash
cd src
ruby tools/build.rb --check
ruby tools/build.rb iso
```

Windows PowerShell 7:

```powershell
cd src
.\build.ps1 -Check
.\build.ps1 iso
```

The product is `src/out/zhaoxu-os_x64_0.7.20_2026-11-16_ld.iso`. The version in the filename comes from `version.cfg`; do not edit it by hand.

Build dependencies vary by host:

- Linux/WSL: `gcc`, `g++`, `gcc-14`/`gnat-14`, `ld.lld`, `objcopy`, `clang`, `lld-link`, `qemu-system-x86_64`, OVMF, `mkfs.vfat`, `mtools`, `tar`, `xorriso`, `squashfs-tools`.
- macOS: Homebrew `llvm`, `lld`, `qemu`, `xorriso`, `mtools`, `dosfstools`, `squashfs`; the Ada driver needs x86_64-elf GNAT, selected with `ADA=`.
- Native Windows: Ruby, MSYS2 `make`, `mingw-w64-x86_64-clang`, `lld`, `llvm`, `dosfstools`, `mtools`, `xorriso`, `squashfs-tools`, `qemu`; use a host build of FASM and point to it with `FASM=`, or put `fasm.exe` in `src/tools/`.

The output of `ruby tools/build.rb --check` is more accurate than this list; when a tool is missing, prefer the install hints it prints.

### Download from the release page

If you use a published ISO, its filename should also be `zhaoxu-os_x64_0.7.20_2026-11-16_ld.iso`. Verify the size and checksum after downloading, then write it to the medium.

---

## 2. Write the ISO to a USB drive or disc

### USB drive

The ISO is a hybrid image with dual El Torito entries plus a GPT hybrid layout; both the UEFI and Legacy BIOS boot records are inside. The writing tool must write it raw and must not rebuild the filesystem.

Rufus is recommended on Windows:

1. Select `zhaoxu-os_x64_0.7.20_2026-11-16_ld.iso`.
2. Set partition type to GPT and target system to UEFI; machines that only use Legacy BIOS select MBR.
3. Click "Start". When Rufus asks "ISO Image mode / DD Image mode", choose DD.
4. Existing data on the USB drive will be erased.

On Linux/macOS use `dd` directly:

```bash
sudo dd if=zhaoxu-os_x64_0.7.20_2026-11-16_ld.iso of=/dev/sdX bs=4M status=progress oflag=sync
```

`of=/dev/sdX` is the whole USB drive, not `/dev/sdX1`. Writing the wrong device destroys another disk; check twice with `lsblk` before running.

Do not copy the ISO file onto a FAT32 USB drive. That leaves an 80-odd MB file that the firmware will not treat as a boot disk.

### Disc

In the burning tool choose "Burn image", not "Create data disc". A DVD has enough capacity, and the El Torito dual entries let both UEFI and Legacy BIOS recognize the disc.

---

## 3. Firmware settings

Enter BIOS/UEFI setup at boot and check each item:

- **Secure Boot**: off. Names vary by board; it may sit under Security, Boot, or Authentication.
- **SATA mode**: AHCI. Do not use RAID, RST, or Optane.
- **Boot mode**: keep UEFI for UEFI; enable CSM/Legacy Boot for Legacy BIOS. Both work, but pair UEFI with GPT and Legacy BIOS with MBR to avoid firmware compatibility trouble.
- **Boot order**: USB drive or optical drive first.
- **USB legacy support**: on. PS/2 input can skip this; machines with only USB input need it until the system starts.
- **Fast Boot**: turn it off for now, so boot devices and error messages stay visible.

In a virtual machine the matching options are "Enable EFI", "Secure Boot", and "SATA/AHCI controller"; the next section covers them separately.

---

## 4. Boot from the ISO

The serial log for the UEFI path looks roughly like this:

```text
limine: Loading executable `boot():/casper/kernel.elf`...
limine: Loading module `boot():/boot/limine/MiSans.ttf`...
limine: Loading module `boot():/boot/limine/WALL.RGB`...
[boot] higher-half kernel at 0xffffffff80000000 ...
```

Legacy BIOS path:

```text
SeaBIOS loads Limine's stage 1 from the El Torito image.
Stage 1 loads stage 2 from the post-MBR gap.
Stage 2 reads limine-bios.sys and the config from the ISO and follows
the same kernel path as UEFI.
```

The only Limine entry, `Install`, passes `cmdline: install`. The kernel shows
the boot animation, then starts the per-driver Ring3 bundles for keyboard input
and the text installer on a framebuffer console (80x25, VGA blue): the medium
behaves like a setup disc, not a live desktop you have to explore for an
installer. No compositor or desktop service runs, and kernel diagnostics do
not overwrite the setup screen (they still go to the log ring and serial).

The installer scans disks, offers every readable disk with room for the layout
(a foreign disk is marked as existing data), confirms once, writes the MBR or
GPT layout, formats the ESP and expands the embedded Fedora 45 btrfs
seed onto the root partition, and
reboots from the done screen through `SYS_REBOOT`.

When booting from the ISO with a blank target disk, the window appears automatically. With a `ZHAOXUDATA` data disk already mounted it does not; click "File" in the menu bar to force the installer open. If the window does not appear, don't blame the installer yet; check target disk detection in section 9.

---

## 5. Run the installation

### Check the target disk

The window header reads "安装 Zhaoxu OS" ("Install Zhaoxu OS") and the subtitle "单 ISO 安装，无需额外介质" ("single ISO installation, no extra media"). The target list shows one row per eligible disk:

```text
磁盘 1  256 MB  QEMU HARDDISK
```

`磁盘 N` is the zero-based disk index plus one, followed by capacity and model. The first row is selected automatically. Click another row to change the destination; with more than four eligible disks the window asks you to disconnect the extras.

The installer uses the same role rules internally and lists only eligible target disks.

Role meanings:

- `target`: a blank disk or a previous Zhaoxu layout (Limine's `EB 3C 90` + `LIMINE` boot sector, or a first partition at LBA 2048 with type 0xEF/0x0C/0x0E). Eligible for installation.
- `foreign`: a readable disk that carries another partition table or filesystem. Eligible, listed with `(existing data)`, and the confirmation screen warns that everything on it is erased.
- `media`: the installation medium itself — an ESP labeled `ZHAOXUEFI`, or a USB stick whose ISO9660 volume label is `ZHAOXU_OS`. The installer never selects it.
- `data`: a data disk labeled `ZHAOXUDATA` or `ZHAOXUROOT`. The installer never selects it.
- `other`: a disk that is unreadable or too small for the layout. Setup does not list it.

### Choose MBR or GPT

GPT is the default and the row reads "自动 GPT（推荐）". Click "高级选项" ("Advanced") to reveal the layout toggle, then click "切换为 MBR" ("Switch to MBR") if the machine only boots Legacy BIOS. The row then reads "自动 MBR（兼容）".

| Layout | Use case | What is written |
| --- | --- | --- |
| MBR | Legacy BIOS boot | stage1 at LBA0, stage2 at LBA1, FAT32 ESP from LBA2048 (64 MiB default, up to 256 MiB custom), btrfs root, optional FAT32 data partition |
| GPT | UEFI boot (also boots under Legacy BIOS) | protective MBR, GPT header and partition table at LBA1/2, stage2 from LBA34 (occupying the GPT BIOS boot area), FAT32 ESP from LBA2048 (64 MiB default, up to 256 MiB custom), btrfs root, optional FAT32 data partition, backup GPT at the end of the disk |

### Custom partitions and formatting

Click "自定义分区" on the select screen. The layout editor shows three rows:

- **EFI 系统分区**: FAT32, 64/128/256 MiB. Click the row to cycle; the disk must have room for the system partition.
- **系统分区**: btrfs (Fedora 45 `mkfs.btrfs` seed expanded to the partition), fills the remaining space after the ESP and the optional data partition (at least 128 MiB).
- **数据分区**: none, or FAT32 `ZHAOXUDATA` at 64/128/256 MiB. Click the row to cycle; this is the partition that becomes `/media/<n>` after installation.

"应用布局" returns to the select screen with the chosen sizes. The confirmation screen repeats the exact ESP/root/data sizes before anything is written. During installation the kernel formats every partition it creates: FAT32 for the ESP, btrfs for the root, and FAT32 labeled `ZHAOXUDATA` for the data partition. Custom sizes travel through `SYS_INSTALL_CONFIG` (71); the automatic 64 MiB ESP layout is still the default.

### Confirm, then install

Clicking "安装 Zhaoxu OS" does not write anything yet. It opens a confirmation screen showing the selected disk, the layout and a red warning that the disk will be erased. Click "开始安装" ("Start installation") to begin, or "返回" ("Back") to change the selection. This second click is the point of no return.

During the write the window shows "正在安装 Zhaoxu OS", a progress bar and a line such as "写入阶段 2 / 7". The UI process spawns a worker that performs the blocking `SYS_INSTALL_PROGRESS` call; the kernel publishes seven or eight coarse stages (btrfs root, MBR/GPT, Limine BIOS, gap, ESP, optional data partition, verify, flush) into a shared page, and the parent repaints. It is stage progress, not a per-sector percentage. Actual time depends on disk speed: a SATA SSD takes seconds, while virtual and spinning disks take tens of seconds. Do not power off or remove the ISO.

On success the window turns green and reads:

```text
Zhaoxu OS 已安装到目标磁盘。
请取出 ISO，然后从目标磁盘启动。
```

Click "立即重启" ("Reboot now") to reset the machine, or "关闭安装程序" to close the installer and reboot yourself. On failure the window turns red, says "系统没有写入目标磁盘。" ("the system did not write the target disk") and prints the kernel's actual reason, for example a missing target disk or a failed FAT32 verify. Click "返回" to rescan the disks and try again; the select screen also has a "刷新磁盘" button.

Limine 12 reads FAT and ISO9660 only, so every file the boot manager loads lives on the ESP:

- `/boot/limine/KERNEL.ELF`: the kernel executable Limine loads.
- `/MiSans.ttf`: OpenType Chinese/Latin font (MiSans, with MiSans Global and Inter as the other supported faces).
- `/WALL.RGB`: raw 1920x1080 frame of the default wallpaper.

The ESP label is `ZHAOXUEFI`, its type is FAT32, and it holds `EFI/BOOT/BOOTX64.EFI`, `EFI/BOOT/limine.conf`, `boot/limine/limine-bios.sys`, `boot/limine/limine.conf` and those four payloads at its root. The btrfs root label is `ZHAOXUROOT` and carries the installed filesystem without boot files.

The matching success log on serial is:

```text
[install] esp 131072 sectors, btrfs root ... @ 133120 (target ..., GPT)
[install] start t=..., kernel 968704 bytes, loader 405504, ...
[install] stage 1/7 root formatted ...
[install] stage 5/7 ESP built ...
[install] stage 7/7 flushed ...
```

The user client also prints `[install] complete` on the serial console. Wait for it before cutting power. If it does not appear, troubleshoot per section 9 instead of clicking the button repeatedly.

### Before rebooting

1. Shut down.
2. Remove the installation USB drive, or eject the disc.
3. Enter firmware setup and put the target disk first in the boot order.
4. Keep UEFI mode on UEFI machines; keep Legacy/CSM on Legacy BIOS machines.

---

## 6. First boot after installation

After a successful UEFI boot, serial should show:

```text
limine: Loading executable `boot(2):/boot/limine/KERNEL.ELF`...
[boot] higher-half kernel at 0xffffffff80000000 ...
[ade ] font boot volume: 7924400 bytes
[ade ] wallpaper boot volume: 6220800 bytes
[dwc] Desktop Window Compositor back buffer 1920x1080
Boot complete. Starting Aqua Desktop Environment.
```

After a successful Legacy BIOS boot the log is the same from the kernel banner onwards; Limine stage 1/2 read the ESP through its FAT32 driver.

`/` is still initramfs; the installer writes and verifies the btrfs root, but the running system does not mount it yet. System programs start from initramfs, while the font and wallpaper Limine passes as modules come from the ESP. The installed desktop shows the wallpaper and Chinese automatically, with no further dependency on the ISO.

---

## 7. Install in a virtual machine

### QEMU

The repository ships install regression targets. They automatically attach a 256 MiB blank `out/target.img` as the `ide.1` disk:

```bash
cd src
ruby tools/build.rb iso
ruby tools/run.rb --display gtk run-install
```

Legacy BIOS variant:

```bash
ruby tools/run.rb --display gtk run-install-bios
```

`--display gtk` is required; the default `-display none` shows no window, and the install button cannot be clicked.

In Aqua Desktop Environment keep the default GPT row (or use 高级选项 to switch to MBR), click "安装 Zhaoxu OS", then "开始安装" on the confirmation screen. Wait for the green "安装完成" screen, close QEMU, and boot with only the target disk attached.

UEFI:

```bash
qemu-system-x86_64 -M q35 -m 512 -smp 4 \
  -drive if=pflash,format=raw,unit=0,readonly=on,file="$OVMF_CODE" \
  -drive if=pflash,format=raw,unit=1,file=out/OVMF_VARS.fd \
  -drive if=none,id=zdst,format=raw,file=out/target.img \
  -device ide-hd,drive=zdst,bus=ide.0 \
  -boot order=c -serial stdio -display gtk
```

`OVMF_CODE` points to the OVMF code file on the host; in PowerShell write `$env:OVMF_CODE`, or replace it with the actual path. `out/OVMF_VARS.fd` has already been generated when `run-install` runs.

Legacy BIOS:

```bash
qemu-system-x86_64 -M q35 -m 512 -smp 4 \
  -drive if=none,id=zdst,format=raw,file=out/target.img \
  -device ide-hd,drive=zdst,bus=ide.0 \
  -boot order=c -serial stdio -display gtk
```

### VirtualBox

1. Create an x86_64 virtual machine with at least 512 MiB of memory and 2 to 4 CPUs.
2. Set the storage controller to SATA with type AHCI. Do not use an NVMe controller.
3. Attach the ISO to the optical drive, and create a blank virtual hard disk attached to SATA.
4. Enabling EFI in system settings means a UEFI install; leaving it off means a Legacy BIOS install. Disable Secure Boot under EFI mode.
5. Start the virtual machine, install, power it off, remove the ISO from the optical drive, then start it again.

VirtualBox emulates a PS/2 keyboard, so the setup screens accept keys. Build 7 writes both UEFI stages into the ESP, so no manual copy is needed.

### VMware Workstation

1. Create a custom virtual machine; choose "Other Linux 6.x 64-bit" or "Other 64-bit" as the guest system.
2. Choose UEFI or BIOS firmware matching the layout selected during installation. Disable Secure Boot under UEFI.
3. Use a SATA disk; do not add an NVMe controller.
4. Attach the ISO to the optical drive and boot the installer.
5. Disconnect the ISO after installation and boot from the virtual hard disk.

VMware's PS/2 keyboard emulation is sufficient; if setup does not react to keys, check whether the virtual machine captured input.

---

## 8. Graphics-free installation

Setup needs the framebuffer console. A build without a framebuffer starts GNU bash 5.3 on the tty and is not an installation path.

---

## 9. Common issues

### Setup lists no disk after booting the ISO

Setup asks the kernel for the block devices and only lists disks in the `target` role. If it is absent, common causes are:

- The target disk is behind a controller with no bundle in `/bin/drivers` (AHCI, IDE, NVMe, SD/MMC, USB mass storage, virtio-scsi and Fusion-MPT are covered).
- The disk is the installation medium itself: a `ZHAOXUEFI` volume or a USB stick carrying the `ZHAOXU_OS` ISO label, which the installer deliberately excludes so it cannot erase the disc it booted from.
- The target disk is smaller than about 163 MiB.
- The target disk is a `ZHAOXUDATA`/`ZHAOXUROOT` volume, which the installer deliberately excludes.
- The motherboard SATA mode is not AHCI.

If the disk exists but setup does not list it, press R to rescan; the kernel re-reads the block devices.

### Setup stops with "Setup could not finish"

The text shows the kernel's reason (for example a missing target or a failed FAT32 verify), the same text `SYS_INSTALL_ERROR` returns. Press ENTER to go back to the layout screens and retry after fixing the disk.

### Limine reports `Failed to open executable with path`

Limine can only read FAT and ISO9660, so the kernel and its modules must be on the ESP. Fresh installs put `KERNEL.ELF`, `MiSans.ttf` and `WALL.RGB` under `/boot/limine`. If this panic appears, the ESP is missing one of those files or `limine.conf` points at the wrong partition; reinstall, or mount the ESP on another system and check its contents.

### Limine reports `Failed to open config file`

`BOOTX64.EFI` found no `limine.conf` in its own directory and none under `/boot/limine/`. The installer writes both copies; a damaged ESP needs a reinstall.

### UEFI boot goes straight to firmware setup or a black screen

- With Secure Boot enabled, the firmware rejects the unsigned `BOOTX64.EFI`. Turn Secure Boot off.
- The target disk was installed for Legacy boot but started in UEFI mode, or the reverse. Make sure the layout chosen at install time matches the firmware mode.
- A pure NVMe machine has no usable SATA target disk, so the system cannot install or boot.

### Legacy BIOS stops before the kernel banner

Limine stage 2 could not read the ESP. Common causes are an incomplete install, power loss on the target disk, or booting from a different disk. Reinstall once and confirm the done screen and `[install] complete` appear on serial.

### Keyboard and mouse dead after boot

The system drives PS/2 only. USB keyboard and mouse may work during the firmware stage, but there is no USB HID driver after boot. Switch to PS/2 input, or try enabling USB legacy support in the BIOS. Virtual machines emulate PS/2 by default, so this rarely comes up.

### The desktop starts but the resolution or image is wrong

UEFI uses GOP, Legacy BIOS uses 32bpp VBE. Some discrete GPUs provide no usable VBE linear framebuffer in Legacy mode; switch to integrated graphics, enable CSM, or boot in UEFI mode instead. In a virtual machine set the display adapter to standard VGA/VMware SVGA, leave 3D acceleration off, and do not use a PCI passthrough GPU.

### Installation stuck on the ESP stage

The ESP build writes the kernel, font and wallpaper through the block driver bundle that owns the target disk. A disk that reports I/O errors makes this stage repeat block requests; check the serial log for `[dev ] rpc timeout`, and reinstall once. A root partition smaller than the 128 MiB btrfs seed is rejected before any write.

### The target disk has an old system on it

A disk with an existing Windows/Linux partition table is listed normally and marked `(existing data)`. Selecting it and pressing F in the format warning erases the whole disk and installs the new layout; there is no need to clear the partition table first. Confirm the disk number more than once before running it. A disk whose ESP is the first partition starting at LBA 2048 also looks like a Zhaoxu layout, so confirm the disk is truly expendable first.

Windows:

```text
diskpart
list disk
select disk N
clean
exit
```

Linux:

```bash
lsblk
sudo wipefs -a /dev/sdX
```

After clearing, boot the ISO again; `disks` should list `target`.

---

## 10. Uninstall and reclaim the disk

The system has no uninstaller. To return to Windows or Linux, overwrite the target disk with installation media, or clear the partition table and repartition in a PE/Linux environment. The installer only modifies the disk and does not write UEFI NVRAM on its own; if the firmware remembers a Zhaoxu boot entry, delete it in firmware setup.

---

## 11. Verify the installation

After installation the target disk should have two visible partitions. The GPT layout also has a BIOS boot area holding stage2, with no filesystem:

| Partition | Filesystem | Label | Contents |
| --- | --- | --- | --- |
| BIOS boot (GPT only), from LBA34 | none | none | Limine stage 2 |
| ESP, from LBA 2048, 64 MiB max | FAT32 | `ZHAOXUEFI` | Limine files plus `KERNEL.ELF`, `MiSans.ttf`, `WALL.RGB` |
| btrfs root, after the ESP up to the backup GPT | btrfs | `ZHAOXUROOT` | installed filesystem, no boot files |

On a Linux host you can inspect it like this:

```bash
lsblk -f
sudo blkid
```

The first sector of an installed disk is Limine's boot sector, so disk-role detection marks the whole disk as `target`; that is expected. To judge whether installation succeeded, boot the disk and check serial for `limine: Loading executable`, `[ade ] font boot volume` and `[ade ] wallpaper boot volume`, then `Boot complete. Starting Aqua Desktop Environment.`

---

Zhaoxu OS / Nexsteaduser

Copyright (C) 2026 Nexsteaduser, Nexlyh, Tinmc189623. All Rights Reserved.
