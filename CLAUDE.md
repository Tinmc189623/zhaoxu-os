# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Priority when sources conflict: `~/.claude/CLAUDE.md` > this file > `AGENTS.md`.

## What this is

Zhaoxu OS runs **OS_5P**, its x86_64 hybrid kernel. OS_5P is **Yuanshuo** (the microkernel core: CPU, memory, scheduling, IPC), **IO/287** (the in-kernel device framework in the IOKit role) and the **BSD layer** (FreeBSD 15.1: VFS, TCP/IP, cdev, pf, NFS) together; `KERNEL.ELF` is that OS_5P image. The boot manager is **Limine** (UEFI + legacy BIOS), the default shell is **csh**, with **GNU bash 5.3** available, the desktop is **Aqua Desktop Environment**, the compositor is **Desktop Window Compositor**, and the window manager is **Desktop Window Manager**. Applications use **Z64 1.0** and the **ZXE v1** executable format. Hardware drivers run in Ring 3 as udrv services; BSD drivers and subsystems are part of OS_5P in kernel space (rules 50, 51). Rule 9 keeps the Yuanshuo core's own binary free of drivers and applications; it does not exclude IO/287 or the BSD layer from OS_5P.

Names are contractual: never rename or abbreviate Yuanshuo, OS_5P, IO/287, Limine, Aqua Desktop Environment, Desktop Window Compositor, Desktop Window Manager, ZAF, or Z64. `OS_5P` is the hybrid kernel (Yuanshuo core, FreeBSD BSD layer, IO/287 device framework); `IO/287` is the in-kernel device framework in the IOKit role, written exactly that way. Never write "Yuanshuo Shell". `AGENTS.md` is the authoritative, detailed project guide; read it before non-trivial work. Symbol namespaces: `yuanshuo_` for core globals FreeBSD also defines, `io287_` for every symbol IO/287 exports, FreeBSD keeps its own names; `src/tools/freebsd-link.sh` reports any remaining collision instead of letting the linker choose. `docs/superpowers/specs/` and `docs/superpowers/plans/` hold designs, `docs/DRIVER_MODEL.md` holds the udrv/kext/NKE model; `version.cfg` is the only version source.

Branding: the brand is `Nexsteaduser`, always written as one complete word and never shortened or split. Email `admin@nexsteaduser.com`. Copyright notices follow 规则 35.

## Rules

> These are project rules, NOT a project specification document that can be modified. The code must comply with these rules. The rules are absolutely authoritative. Suggestions to modify these rules are strictly prohibited. Failure to comply with the rules or accidentally omitting or altering any text will result in being **beaten to death**. Pretending not to understand the rules is strictly prohibited. The rules explicitly specify which component must use which technology. Illegally interpreting specific requirements as vague general concepts will make implementation impossible. Strictly distinguish between the Yuanshuo kernel and the OS_5P kernel. Confusing the Yuanshuo kernel with the OS_5P kernel is equivalent to confusing Mach with XNU. Rule 9 governs the binary of the Yuanshuo microkernel itself: it must not contain drivers or applications. OS_5P is a hybrid kernel composed of Yuanshuo + IO/287 + BSD. Drivers are a normal part of OS_5P. There is no such thing as "a hybrid kernel cannot contain drivers." Project rules = law. Non-compliance with these rules shall be considered a violation of the law.

### Mandatory Requirements

1. Microkernel name: `Yuanshuo`; operating system name: `Zhaoxu OS`; desktop compositor: `Desktop Window Compositor` (Wayland); Shell: `csh` (default, strictly prohibited from being self-developed) + `bash` (strictly prohibited from being self-developed); desktop: `Aqua Desktop Environment` (style: Aqua) + `Voyage` (a single application that also serves as the file manager and desktop Shell, responsible for drawing desktop icons, displaying right-click context menus, and managing the Trash; self-developed in C++) / `Dock`; window manager: `Desktop Window Manager`. No characters in these names may be changed. The use of `Yuanshuo Shell` is strictly prohibited. **Hybrid kernel name**: `OS_5P`; IO: `IO/287`; `OS_5P` consists of `Yuanshuo`, `IO/287`, and `BSD`.
   - XNU = OS_5P
   - IOKit = IO/287
   - Mach = Yuanshuo
2. GitHub repository: https://github.com/Tinmc189623/zhaoxu-os
3. The boot menu must be deeply customized.
4. Limine must be used as-is, with all of its features fully utilized.
5. Use WSL2. Permitted languages:
   - C (Yuanshuo kernel)
   - C++ (all applications except the kernel, including IO/287)
   - GAS (assembly embedded in C/C++ and standalone assembly files)
   - Ada (drivers)
   **The operating system must be a hybrid kernel.**
6. All scripts must be written entirely in Python / sh / ps1. To make script functionality more convenient, use more libraries. All code must be generated entirely by AI. **Human-written code is prohibited.**
7. The bootloader must support both UEFI and Legacy BIOS boot modes.
8. The boot manager must be `Limine`.
9. The **Yuanshuo kernel** must be a **microkernel**. User programs must run in Ring 3. The Yuanshuo microkernel binary must be a clean binary and must not contain any drivers or applications.
10. The operating system must follow Unix philosophy and use Unix conventions.
11. ISO naming example: `zhaoxu-os_x64_{version}_{build}_ld.iso`.
12. Do not cram all functionality into a single file, such as `apps/shell.cpp`.
13. `README.md` may only contain the latest version's update information. All version histories must be placed in `CHANGELOG.md`.
14. Third-party software must be genuinely ported. Self-developed replacements are not permitted.
15. The system must support both MBR and GPT.
16. When writing code, **AI** must prioritize functionality, quality, and stability. Do not implement crude, incomplete code merely to save time, especially when the result provides no visible functionality.
17. Fonts (OpenType format is mandatory): MiSans, MiSans Global, Inter.
18. The font rendering engine must be ported and use FreeType.
19. When writing code, first check whether the required functionality already exists in stb. If it does, reuse it directly instead of developing a replacement.
   - **Terminal**: Responsible for **window rendering, keyboard and mouse input, VT escape sequences, and TTY pipes**. It does not understand scripts or commands such as `ls`.
   - **bash**: The shell, responsible for parsing commands, pipelines, and scripts such as `if` and `for`.
   - **toybox**: A collection of utilities (`ls`, `cp`, etc.) invoked by the shell.
20. The project must follow the KISS principle.
21. The following filesystems must be fully supported: FAT32, ext4, and btrfs.
22. Application icons must use SVG/ICO/PNG formats.
23. Each file may only perform one function. Do not put everything into a single file.
24. Graphics backend API: `Vulkan`.
25. The kernel must not be embedded into `BOOTX64.EFI`.
26. Kernel filename: `KERNEL.ELF`.
27. Users must be able to install the operating system using only one ISO. They must not need to insert additional disks, external floppy disks, or other media.
28. The ESP partition must use FAT32.
29. Each file may only perform one task. A single file must not perform more than one function. Incorrect example: `src/apps/cwsl/shell.cpp`.
30. BusyBox is prohibited. Use toybox instead.
31. Boot sequence:
   `Firmware (UEFI or Legacy BIOS) → Limine Boot Manager → OS_5P + Kext loading + vga10h.kext → Orchestrd (PID 1, = launchd) → Compositor Window Service + Thresh (= loginwindow) → Login → Voyage Desktop → ...`
32. Zhaoxu OS's GUI must adopt the Classic Aqua visual style. The plan is to build an independent Zhaoxu Aqua Framework (ZAF), using Skia as its graphics rendering foundation, with its own window manager, desktop compositor, widget system, animation engine, and theme engine. It must support deep customization, be portable to operating systems, and minimize dependencies on GUI components from other operating systems. Aqua is the default theme, while the underlying framework must support future visual themes.
33. The system's default wallpaper must be `src\apps\ADE\web\wallpaper\3pty\img0.jpg`.
34. Applications generally **do not draw directly onto the screen**. Instead, they allocate a graphics memory buffer (framebuffer / texture buffer) and use a graphics API (Vulkan/Z64) to render graphics into that buffer.
   - The application issues a drawing request: specifying the shape, position, color, and size of the graphic.
   - After rendering is complete, the corresponding pixel data is stored in graphics memory.
   - The application sends a message to the display server: its window's new frame is ready, along with the texture handle / buffer and the window's position and layer information on the desktop.
   - The WM module in the display service examines the window's focus, coordinates, Z-order (layering), and clipping region.
   - The compositor collects the textures of all windows, the desktop background, the cursor, and all other layers. It composites them layer by layer according to Z-order, applying transparency, anti-aliasing, and other effects. All layers are combined into **one final screen image texture**, which is submitted to the GPU for output.
   - The GPU sends the composited frame through the display pipeline and waits for the display's vertical synchronization signal to prevent screen tearing.
   - The display controller reads pixel data line by line from graphics memory and converts it into signals recognized by the display (DP / HDMI / eDP).
   - The display panel receives the pixel data and drives each subpixel, making the rendered graphics visible on the screen.
35. **Copyright Notice:**
   - English: `Copyright (C) <YEAR> Nexsteaduser, Nexlyh, <your-name>. All Rights Reserved.`
   - Chinese: `©<年> Nexsteaduser, Nexlyh, <你的名字> 版权所有`
36. All Unix commands must be supported.
37. Vulkan must be fully ported and used as the default graphics rendering API.
38. OpenGL is only for compatibility purposes, but it must also be fully ported.
39. Third-party software must be provided **as-is**, without self-modification. Trimming is permitted but optional. Modules must not be excessively stripped. The only acceptable reason for trimming is that the functionality is genuinely unnecessary, not because the kernel lacks support for `<sys/xattr.h>`.
   - Exception: FreeBSD 15.1 may be directly modified, but its functionality must not be weakened.
   - Toybox must not be trimmed.
40. **Color Rendering Support Specifications:**
   - **10-bit**: Intended for consumer displays supporting HDR. After entering the Wayland desktop compositor, 10-bit color depth must be enabled if the hardware meets the requirements.
   - **8-bit**: Intended for standard SDR displays. The Limine boot menu and its provided framebuffer use this specification by default. Wayland compositors must also operate normally on 8-bit SDR displays; the compositor simply does not enable 10-bit color depth capabilities.
41. AI **must not** modify the rules section.
42. It is strictly prohibited to develop a third-party component yourself and then falsely claim that it is third-party software rather than self-developed.
43. **Do not excessively distribute watermarks containing the operating system name, kernel name, internal technology stack, or other information across various parts of the system merely to demonstrate authority or branding.**
44. This operating system has **no Chinese name**. Inventing a Chinese name is prohibited.
45. The operating system's default root filesystem must be `btrfs`.
46. The operating system's kernel must be portable.
47. Kernel updates must only update the kernel version. Operating system updates must only update the operating system version. If an operating system update also changes kernel code, the kernel version must be updated as well.
48. The system must comply with FHS 3.0 or later.
49. Userland drivers: **Userland Driver**, extension: `.udrv`. **UDRV is a package (bundle), and the executable binary inside the package is ZXE.**
50. **kext = Kernel Extension**, a dynamic kernel module of the OS_5P kernel. It is loaded directly into the kernel address space and runs in kernel mode.
   - BSD layer ≈ POSIX/VFS/network subsystems inside the kernel (built in and statically linked into the kernel).
   - IO/287 kext ≈ kernel-mode hardware driver extensions.
   - udrv ≈ user-mode driver extensions.
   - **This system's kext specification is independently designed and is incompatible with the kext format, ABI, and bundle layout of macOS XNU.**
51. **The vast majority of native BSD drivers (VFS, TCP/IP, cdev, pf, NFS):**
   - They are **statically compiled into the main OS_5P kernel ZXE image (kernel)** and packaged as a single unit. They exist in the kernel address space from boot and are not loaded separately. Many are also packaged into the kernelcache.
52. **NKE (Network Kernel Extension, BSD Network Extension):**
   - It belongs to **kext (OS_5P kernel extension)**. It is an independent bundle that can be dynamically loaded and attaches to the BSD network stack. It is not an IO/287 driver.
53. The system architecture references XNU.
54. **Application-layer UI framework**: `Qt 6`.
55. Package manager: **Arbor** (C++). Package extension: `.arb`. Configuration files: `arbor.toml`, `pkg.toml`.
56. The operating system must treat **everything as a file** and use a **Hybrid Kernel**.
57. It is prohibited to deliberately display the kernel, development team, brand author, or operating system name during startup. After entering the desktop, a huge watermark must not appear on the desktop showing who developed the system or what the operating system is called, especially one that cannot be removed and is permanently fixed to the desktop, making the interface ugly. Opening any application must not display brand names either.
58. The build system must use `makefile`.
59. Do not assume that the project is still in the `0.x` stage. **Do not postpone adding new features or implementing a complete system.**
60. Drivers must each be a single standalone file. Each file may only manage one driver. Multiple drivers must not be packaged together as a single driver package representing all drivers in the operating system.
   - **Incorrect example**: During ISO packaging, directly copying `out/drivers.zxe` to `casper/vga10h.kext`. The contents are a Ring3 driver service package (`/bin/drivers.udrv` executable).
61. Do not confuse `udrv` with `kext`.
62. Do not place everything inside the `BOOT` directory.

---

### ISO (This is the directory structure of the **ISO media itself**, not the root filesystem in memory after boot; the live system itself is contained in the compressed archive `casper/filesystem.squashfs`, version: v1.26.11270)

```text
iso-root/
├── boot\
│   └── limine\
│       ├── limine-bios.sys       # Limine BIOS stage 3
│       ├── limine-bios-cd.bin    # BIOS El Torito entry
│       ├── kernel.elf            # OS_5P kernel
│       ├── limine-uefi-cd.bin    # UEFI El Torito entry
│       ├── limine.conf           # Main Limine configuration (BIOS lookup copy)
│       ├── MiSans.ttf            # Passed to the kernel as a Limine module
│       └── WALL.RGB              # Raw default wallpaper frame module
├── EFI\
│   └── BOOT\
│       ├── BOOTX64.EFI           # Limine UEFI boot manager
│       └── limine.conf           # Main Limine configuration
├── casper/                       # Core Live system directory, most important
│   ├── filesystem.squashfs       # Main rootfs compressed image (Live system itself)
│   ├── initrd.img                # Initial RAM disk
│   ├── kernel.elf                # OS_5P kernel
│   ├── manifest
│   ├── vga10h.kext               # Generic kernel-mode graphics driver (= int 10h), not a Ring3 driver service package. It is an OS_5P kext and is only used during the first-stage installation.
│   ├── README.diskdefines
│   └── uuid
├── dists/
│   └── jammy/ (noble/)
│       ├── main/
│       ├── restricted/
│       ├── universe/
│       └── multiverse/
├── pool/
│   ├── main/
│   ├── restricted/
│   ├── universe/
│   └── multiverse/
├── .disk/
│   ├── casper-uuid-generic
│   ├── info
│   └── README
├── preseed/                      # Automated installation preconfiguration scripts
│   └── os.seed
├── amd64/                        # = i386
├── README.html
├── autorun.inf
└── md5sum.txt
```

---

### ESP Example

```text
├── boot\
│   └── limine\
│       ├── limine-bios.sys       # Limine BIOS stage 3
│       ├── limine-bios-cd.bin    # BIOS El Torito entry
│       ├── kernel.elf            # OS_5P kernel
│       ├── limine-uefi-cd.bin    # UEFI El Torito entry
│       ├── limine.conf           # Main Limine configuration (BIOS lookup copy)
│       ├── MiSans.ttf            # Passed to the kernel as a Limine module
│       └── WALL.RGB              # Raw default wallpaper frame module
├── EFI\
│   └── BOOT\
│       ├── BOOTX64.EFI           # Limine UEFI boot manager
│       └── limine.conf           # Main Limine configuration
```

---

### Disk Example

```text
/
├── bin                           # Basic user commands (ls, cat, cp, etc.; available in single-user mode)
├── boot                          # Boot files: OS_5P kernel, initramfs, Limine boot files
├── dev                           # Device files: disks, serial ports, TTYs, null, zero
│   ├── sda                       # SATA disk
│   ├── sda1                      # Disk partition
│   ├── tty1                      # Terminal
│   └── null                      # Null device
├── etc                           # Global configuration files
│   ├── passwd                    # User list
│   ├── group                     # User groups
│   ├── fstab                     # Filesystem mount table
│   ├── hosts                     # Hostname resolution
│   └── systemd/                  # systemd service configuration
├── home                          # Regular users' home directories
│   └── user/
├── lib                           # 32-bit shared libraries and kernel module dependency libraries
├── lib64                         # 64-bit shared libraries
├── media                         # Automatically mounted removable media (USB drives, optical discs)
├── mnt                           # Temporary manual mount points
├── opt                           # Optional third-party large software packages
├── proc                          # Virtual filesystem containing kernel runtime information (does not occupy disk space)
│   ├── cpuinfo
│   ├── meminfo
│   └── [pid]/                    # Process directories
├── root                          # Root superuser's home directory
├── run                           # Runtime temporary files and sockets (cleared on reboot)
├── sbin                          # System administration commands (fdisk, mkfs, ifconfig)
├── srv                           # Site service data (FTP, web services, etc.)
├── sys                           # Virtual filesystem containing kernel hardware information (sysfs)
├── tmp                           # Temporary files, periodically cleaned by the system
├── usr                           # User program resources (Unix System Resources)
│   ├── bin
│   ├── sbin
│   ├── lib
│   ├── lib64
│   ├── share                     # Documentation, man pages, icons
│   ├── include                   # C header files
│   └── local                     # Software independently compiled and installed by administrators
└── var                           # Variable data
    ├── log                       # System logs
    ├── cache                     # Software caches
    ├── spool                     # Print and mail queues
    └── tmp                       # Relatively persistent temporary files
```

---

## Build, run, test

All build commands run from `src/`.

```bash
# The Makefile is the build system. Windows builds through WSL2:
wsl -d Ubuntu-26.04 -- bash -lc 'cd "/mnt/g/Apps/OS/x86/AMD64/Zhaoxu OS/src" && make -j4'
make -j4                            # Linux/macOS/WSL with the toolchain
make iso                            # out/zhaoxu-os_x64_{os_version}_{build}_ld.iso
make run-iso                        # UEFI QEMU boot from the ISO
make host-test                      # pure-Python host-detection test
make TOYBOX=1 iso                   # add /bin/toybox (WSL clang+lld, ~/toybox)
make TOYBOX=1 TOYBOX_BOOT_TEST=1 ISO_CMDLINE= iso   # toybox boot test

python3 tools/build.py --check         # auxiliary host tool matrix
python3 tools/zxe-pack.py in.elf out.zxe
```

Python is auxiliary only: `tools/*.py` handles ELF→ZXE packing, version syncing, ISO metadata, smoke/screenshot, and optional host probing. `tools/build.py` is a convenience wrapper around make, not the build system.

A clean ISO build also needs `ffmpeg` for `tools/wallpaper-raw.py`; the Makefile reuses `build/ade/wallpaper.rgb` whenever it is newer than the JPG. toybox 0.8.12 is built untrimmed (rule 39) by `tools/toybox-build.sh`; it needs clang/lld, the newlib install from `tools/newlib.py`, and the sources at `$HOME/toybox` — see `docs/TOYBOX.md`. WSL2 is the preferred Windows host. Ada auto-detects `gcc-16`/`gcc-15`/`gcc-14` (Ubuntu 26.04 ships `gcc-16` + `gnat-16`). Native and WSL builds share `build/`; a `make clean` is the safe reset when switching compilers.

Single user program: `make out/hello.zxe` or `make out/net_test.zxe`. The pattern rule compiles `user/<name>.c` with `user/userlib.c`; the entry point is `int user_main(long *stack)`, not `main`. Validate images with `python3 tools/zxe-check.py out/*.zxe`. Convert with `python3 tools/zxe-pack.py in.elf out.zxe`.

Tests:

```bash
make host-test                      # or: python3 tests/tools/host_test.py
python3 tools/ext4-test.py             # ext4 host tests
python3 tools/smoke.py <marker>        # headless serial marker smoke
python3 tools/screenshot.py 3.0 out/shot.png
```

There is no general test suite. After kernel/boot changes do a QEMU smoke: `python3 tools/build.py --check`, a clean rebuild, then check `nm -u out/kernel.elf` is empty. The default image is OS_5P and contains `io287_*` and the BSD objects by design; to check the rule-9 clean core, build `make IO287=0` and confirm that artifact has no driver symbols (`ahci_*`, `acpi_init`, `serial_init`, `keyboard_*`, `mouse_*`, `pit_init`, `pci_*`). Full validation steps are in `AGENTS.md` under “验证”.

### Kernel-only builds and the M0 boot test

A normal `make out/kernel.elf` also builds the initramfs, which pulls in `/bin/drivers.udrv` and its Ada sources. On hosts without `x86_64-elf-gcc`, link the kernel while treating the existing initramfs as up to date:

```bash
make -o out/initramfs.tar out/kernel.elf
```

`M0_BOOT_TEST=1` builds a kernel that spawns `/data/NET_TEST.ZXE` at boot and halts: it covers `socketpair`, `poll`, `memfd`, `mmap`, `SCM_RIGHTS`, and `O_NONBLOCK`. `M5_BOOT_TEST=1` does the same for `/data/M5_TEST.ZXE`, covering `eventfd`, `timerfd`, and `epoll`. The Makefile stamps keyed by both flags rebuild `kernel/main.o` when they toggle.

```bash
make -o out/initramfs.tar M0_BOOT_TEST=1 out/kernel.elf
make -o out/initramfs.tar M5_BOOT_TEST=1 out/kernel.elf
make out/wlstock.zxe
make WLSTOCK_BOOT_TEST=1 iso
```

The ISO is built with Limine's hybrid BIOS/UEFI El Torito images (`third_party/limine/bin`), `build/limine-host bios-install`, and `boot/limine.conf`; the kernel implements the Limine boot protocol. If `xorriso` is unavailable, stage Limine's `BOOTX64.EFI`, `limine.conf`, `kernel.elf`, and the font/wallpaper modules on a FAT image and boot it over OVMF or SeaBIOS. Success is `[m0] socket, poll, memfd, mmap, SCM_RIGHTS PASS` and `NET_TEST exit 0`.

## Architecture

**Boot chain.** Rule 31 target: `firmware → Limine → OS_5P + kext loading + vga10h.kext → Orchestrd (PID1, launchd role) → compositor window service + Thresh (loginwindow role) → login → Voyage desktop`. Implemented today: `Limine → kernel.elf`, then the kernel starts `/bin/display.udrv` (KMS) and `/bin/orchestrd`, which owns the desktop service: it starts `/bin/aqua`, waits, and restarts it. The kext loader, Thresh (loginwindow) and Voyage (desktop shell) do not exist yet, and Aqua still spawns its clients; a direct aqua spawn remains as the fallback when orchestrd is absent. The ISO install entry bypasses the desktop entirely; the ISO's default Limine entry passes `cmdline: install`, and the kernel then starts `/bin/apps/install.zxe` instead of the live desktop (a setup disc, not a live ISO with a hidden installer); setup runs on an 80x25 framebuffer text console (`kernel/lib/fbcon.c`, VGA colours, scrolling) so the text UI is visible with no display service, the boot animation plays on setup media too, and kernel diagnostics are kept off that screen while the installer owns it; `kernel/boot/limine_boot.c` implements the Limine protocol, installs a 64 GiB identity map over Limine's HHDM page tables, maps the reserved kernel stack window, and translates Limine's memory map, framebuffer, RSDP, executable address and modules into `struct boot_info` (magic `0x5A4F5331`). Limine loads `casper/vga10h.kext`, `MiSans.ttf` and `WALL.RGB` as modules; the installed ESP carries `KERNEL.ELF`, `MiSans.ttf` and `WALL.RGB` next to `limine.conf` because Limine 12 has no ext4 driver. The old in-tree boot manager sources live in `archive/boot-legacy/` and are not part of the build chain. A boot animation paints the Limine framebuffer from early boot: `kernel/lib/fbdraw.c` provides the primitives and `kernel/lib/splash.c` draws the gradient, the rotating twelve-dot emblem, the stage label and the progress bar, advancing on the timer interrupt and stopping before Aqua's first present (`SPLASH_BOOT_TEST=1` animates a full bar, freezes the frame and halts for screenshots); setup discs show it too, then hand the screen to the framebuffer text console.

**OS_5P composition.** OS_5P is the hybrid kernel and `KERNEL.ELF` is its image. Yuanshuo owns CPU, memory, scheduling and IPC; IO/287 (C++, in-kernel, IOKit role) owns the device tree, properties and driver matching, with a PCI backend today; the BSD layer is the FreeBSD 15.1 implementation of **VFS, TCP/IP, cdev, pf and NFS**, statically linked into the same image (rule 51), in-kernel for cdev/pf/NFS/TCP and through the vnode layer for VFS. Until the personality's vnode layer runs, the core keeps a transitional provider behind `vfs_set_provider()` — the personality registers its own `struct zx_vfs_provider` through the service table (`core_abi.h` v4) and every path operation then routes to it. Self-written code in the BSD areas is limited to the transitional boot path and the IPC/descriptor plumbing that already exists (AF_UNIX sockets, zfd). Hardware drivers live in Ring3 `/bin/drivers.udrv` (Ada + C), sharing four physical pages (`kernel/include/dev.h`) for block I/O, RTC, input rings and kernel logs; `/bin/ext4fs` holds the trusted block capability. Rule 9 requires the Yuanshuo core's own binary to be driver-free and application-free; it does not forbid IO/287 or BSD drivers in OS_5P. Desktop and application code never go into `KERNEL.ELF`.

**Addressing and ABI.** Kernel VMA `0xffffffff80000000`, kernel stack top `0xffffffff87f00000` (a 128 MiB window: the FreeBSD personality's bss needs ~88 MiB), kernel heap `0xffffffff90000000`; physical memory is identity-mapped up to 64 GiB. User images load in `[1 TiB, 1 TiB + 1 GiB)`; user stack top is `0x10100000000` (32 pages). The initial stack is `argc`, `argv`, a default `envp` (`PATH=/bin:/usr/bin`, `HOME=/root`, `USER=root`, `SHELL=/bin/csh`, `TERM=zhaoxu`) and an auxv carrying `AT_PHDR/PHENT/PHNUM/PAGESZ/BASE/ENTRY/UID/EUID/GID/EGID/RANDOM/EXECFN`, so a C library can start without help; `kernel/proc/elf_loader.c` maps ET_EXEC segments, sets `brk` after the highest segment, and ZXE images ignore everything past `argv`. Syscalls are `int 0x80`, `rax` = number, `rdi/rsi/rdx/r10` = args; numbers live in `kernel/proc/syscall.c` and `user/userlib.h` and must stay identical (currently 0–147; `SYS_INSTALL_ERROR` is 68, `SYS_REBOOT` 69, `SYS_INSTALL_PROGRESS` 70, `SYS_INSTALL_CONFIG` 71, `SYS_FORK` 72, `SYS_EXEC` 73, `SYS_PIPE` 74, `SYS_DUP2` 75, `SYS_IOCTL` 76, `SYS_STAT` 77, `SYS_GETPPID` 78, `SYS_CONSOLE_COLOR` 79, `SYS_PTY` 80, `SYS_KLOG` 81, `SYS_MKDIR` 82, `SYS_RMDIR` 83, `SYS_RENAME` 84, then the glibc-facing block: `SYS_BRK` 85, `SYS_MPROTECT` 86, `SYS_MADVISE` 87, `SYS_ARCH_PRCTL` 88, `SYS_SET_TID_ADDRESS` 89, `SYS_GETTID` 90, `SYS_EXIT_GROUP` 91, `SYS_FUTEX` 92, `SYS_RT_SIGACTION` 93, `SYS_RT_SIGPROCMASK` 94, `SYS_RT_SIGRETURN` 95, `SYS_TGKILL` 96, `SYS_KILL` 97, `SYS_GETRANDOM` 98, `SYS_CLOCK_GETTIME` 99, `SYS_SET_ROBUST_LIST` 100, `SYS_PRLIMIT64` 101, `SYS_GETRLIMIT` 102, `SYS_UNAME` 103, `SYS_ACCESS` 104, `SYS_READLINK` 105, `SYS_LAST_ERROR` 112, then the Linux ABI batch in `kernel/proc/linux_abi.c`: `SYS_OPENAT` 118, `SYS_NEWFSTATAT` 119, `SYS_FSTAT` 120, `SYS_GETDENTS64` 121, `SYS_READV`/`SYS_WRITEV` 122/123, `SYS_PPOLL` 124, `SYS_SCHED_YIELD` 125, `SYS_GETCWD`/`SYS_CHDIR` 126/127, `SYS_GETUID`–`SYS_GETEGID` 128–131, `SYS_NANOSLEEP`/`SYS_CLOCK_GETRES` 132/133, `SYS_MREMAP` 134, `SYS_PRCTL` 135, `SYS_SIGALTSTACK` 136, `SYS_UNLINKAT`–`SYS_FACCESSAT` 137–140, `SYS_DUP3`/`SYS_PIPE2` 141/142, `SYS_WAIT4` 143, `SYS_GETPGID`–`SYS_SETSID` 144–146, and `SYS_CLONE` 147 in `kernel/proc/clone.c`, which accepts the glibc `CLONE_THREAD|CLONE_VM` combination and leaves `SYS_FORK` for fork-style children). Calls 0–85 keep the legacy `-1` failure convention with `SYS_LAST_ERROR` returning the recorded errno; 86 and up return `-errno` directly. `mmap` 54 serves memfd mappings unless `fd == -1` with `MAP_ANONYMOUS` (0x20), which selects the per-process anonymous allocator in `kernel/proc/anon.c` (48 GiB window at `1 TiB + 16 GiB`, 128 regions, 512 MiB per mapping). `SYS_KLOG` reads the 64 KiB kernel log ring (`kernel/lib/klog.c`) with the Linux klogctl types; `dmesg` uses it. `SYS_MKDIR`/`SYS_RMDIR`/`SYS_RENAME` route through `vfs_mkdir`/`vfs_rmdir`/`vfs_rename` to the rootfs copy-up layer (ramfs `wramfs_*`; a lower-only file is copied into the upper layer before a rename) or the registered BSD provider. The VFS open-file table is per process (`struct process::vfs_files`, descriptors 3–34, 32 entries in `kernel/include/vfs.h`); `fork()` copies the caller's pages and descriptor table and resumes the child after the syscall with `rax=0`; `exec()` loads a new image into a fresh address space and rewrites the interrupt frame. `pipe()` is a 64 KiB ring object in `kernel/ipc/pipe.c` shared by two zfd descriptors; `dup2()` installs a descriptor at an exact zfd number or redirects fd 0/1/2. `kernel/proc/tty.c` gives fd 0/1/2 canonical/raw termios, echo, window size 80x25 and FIONREAD; `ioctl(TCGETS/TCSETS/TIOCGWINSZ)` mirrors `kernel/include/tty.h` in `user/userlib.h`. newlib 4.6 is the C library: `tools/newlib.py` builds a PIC x86_64-elf libc with clang, and `user/lib/posix/libgloss.c` plus `crt0.S` implement the syscall stubs and `main(argc, argv, envp)` startup. `NLIBC_BOOT_TEST=1` runs a printf/malloc program and an ncurses screen test. ncurses 6.5 is built out of tree against newlib with `user/lib/posix/include` supplying dirent/glob/termios/ioctl/resource headers; the tty terminfo entry is `initramfs/usr/share/terminfo/z/zhaoxu`. nano is not compiled yet: gnulib's portability headers still conflict with newlib's signal surface.

**New IPC layer (M0).** `kernel/ipc/zfd.c` is a per-process descriptor table starting at 64 (`ZFD_BASE`), separate from legacy VFS descriptors 3–18. `unix_socket.c` implements AF_UNIX stream endpoints (`socket/bind/listen/connect/accept/socketpair`, 64 KiB receive rings, blocking via 1 ms scheduler sleeps). `memfd.c` provides shared-memory files with `mmap/munmap` at `1 TiB + 2 GiB`. `proc/io_syscall.c` carries Linux-compatible `sockaddr_un`/`iovec`/`msghdr`/`cmsghdr` layouts, `SCM_RIGHTS` (memfd only), `poll`, and `fcntl(O_NONBLOCK)`. `SCM_RIGHTS`-transferred descriptors are refcounted, not copied. `eventfd.c`, `timerfd.c`, and `epoll.c` add the event-loop objects behind syscalls 61–67; epoll registrations are level-triggered and capped at 32 per object. Named-port control messages are capped at `IPC_MSG_MAX` (256 bytes) and the ADE desktop protocol carries up to `ADE_TEXT_MAX` (160 bytes, including the terminator) per text command; `ade_text` truncates on a UTF-8 boundary.

**Wayland/GBM/KMS direction.** The mandatory target architecture is documented in `docs/superpowers/specs/2026-11-14-wayland-gbm-kms-design.md`: Wayland 1.x core + xdg-shell + wl_shm/dmabuf, buffers allocated through GBM, GPU render/compose, then KMS atomic commit and page flip. M0 (transport) is implemented and verified; M1 is the Ring3 `/bin/display` KMS service (virtio-gpu 2D resource/backing/set_scanout/flush, double-buffered flip) plus GBM. The kernel now provides epoll, eventfd, and timerfd. `src/third_party/wayland` vendors libwayland 1.23.1's client core plus generated core/xdg-shell bindings; `src/third_party/libffi` carries the x86_64 SysV `ffi_call` subset; `src/user/lib/wayland/compat.c` supplies libc, errno, pthread and socket entry points, and `wayland-os-zos.c` replaces the Linux descriptor-flag helpers. `make out/wlstock.zxe` builds `/data/WLSTOCK.ZXE`; `WLSTOCK_BOOT_TEST=1` starts `/bin/wayland` before it and the serial log must end with `[wlstock] WLSTOCK exit 0` and a server-side `commit 320x240` line. Unmodified stock applications (`weston-terminal`) still need the remaining libc/`shm_open` surface and application migration; dma-buf remains open with M4.

**Desktop stack.** `/bin/aqua` is the Ring3 display server. `src/apps/ADE/main.cpp` is entry/registration; `wallpaper.cpp`, `menubar.cpp`, `dock.cpp` own chrome; `winmgr/dwm.cpp` owns z-order, focus, dragging, close, input, damage; `compositor/` owns the system-RAM back buffer, damage-only present, and cursor. Clients use `user/lib/include/ade_protocol.h` + `ade_client.h`; commands are replayed through `kernel/gfx/render.c` (Z64 1.0), which is shared with the kernel. Cursor themes are PNG frames plus a text `cursor.theme` descriptor under `/usr/share/cursors/Aqua`; `compositor/cursor.c` parses it and `cursor_stb.c` decodes with the vendored `stb_image.h`.

**Installer and graphics APIs.** `/bin/apps/install.zxe` is a text-mode setup program in the Windows XP i386 tradition: it reads keys from the tty in raw mode and walks welcome, licence, disk selection, GPT/MBR and data-partition choice, format warning, progress and restart. It runs on the kernel console without the compositor. It spawns a `worker` copy of itself; the worker blocks in `SYS_INSTALL_PROGRESS` while the parent reads `done/total` from a shared-memory page and prints progress. The custom-partition screen sends ESP/data sizes through `SYS_INSTALL_CONFIG`; the kernel writes the optional third FAT32 `ZHAOXUDATA` partition and formats it. `SYS_INSTALL` writes the MBR/GPT, Limine's BIOS boot sector/stage 2, the ESP files (`EFI/BOOT/BOOTX64.EFI`, `EFI/BOOT/limine.conf`, `boot/limine/limine-bios.sys`, plus `KERNEL.ELF`, `MiSans.ttf` and `WALL.RGB` under `/boot/limine` on the ESP) and formats the ext4 `ZHAOXUROOT` volume; the ext4 root holds no boot files because Limine 12 reads FAT and ISO9660 only. Failures arrive through `SYS_INSTALL_ERROR`, and `SYS_REBOOT` resets the machine from the done screen. `src/user/lib/opengl` is a software OpenGL 1.1 immediate-mode implementation (matrix stacks, ortho/frustum, primitives, depth, culling, RGBA textures, `GL_LIGHT0..7` lighting/materials, blending, alpha test, scissor, `glReadPixels`), built with XMM and covered by `GL_BOOT_TEST=1`. `src/user/lib/vulkan` is a software Vulkan 1.0 ICD with a SPIR-V interpreter and CPU rasterizer, covered by `VK_BOOT_TEST=1`; it has no WSI, descriptors/UBOs, compute or depth, and the desktop still uses the ZOS raster renderer, so rules 37/38 are not met.

**Storage and install.** `/` is the initramfs-backed rootfs (initramfs lower + ramfs copy-up); `/mnt` is the FAT32 `ZHAOXUDATA` volume or, without a data disk, the embedded `/data` mirror. The initramfs embedded in `kernel.elf` is a ZIR1-wrapped zlib stream (`tools/initramfs-compress.py`); `kernel/fs/initramfs.c` inflates it before mounting rootfs, which keeps the image small enough for the legacy-BIOS stage 2 buffer. Installation is self-contained in `kernel/fs/install.c` (single ISO, no extra media): it writes MBR or GPT, formats a FAT32 ESP (`ZHAOXUEFI`) and `ZHAOXUDATA`, and copies the UEFI loader plus a synthesized single-segment kernel ELF.

**User executables.** ZXE v1 is a PIE linked at RVA 0 (`-fpie`/`-fPIC`, `user/user.ld`), packed by `tools/zxe-pack.py`, loaded at a random 64 KiB-aligned base inside `[1 TiB, +1 GiB)` with W^X enforced (CODE=RX, RODATA=R, DATA/ZERO=RW). Dependencies load from `/lib` by plain filename. Kernel and user code are freestanding: no SSE/red zone except the Ring3 font sources; the Yuanshuo core is C and IO/287 is freestanding C++ without exceptions, RTTI, STL, static guards or a C++ runtime.

**Fatal screen.** A kernel exception paints the Limine framebuffer red and renders the `KERNEL PANIC` banner from `ascii.md` with the public-domain 8x8 font (`kernel/lib/panic.c`), then halts; the kernel console has no framebuffer sink before the Ring3 display service runs, so the panic path draws directly and also writes one report line to COM1. `PANIC_BOOT_TEST=1` boots into that screen; `tools/screenshot.py` captures it (the red screen is verified).

**Fedora 45 ports.** Owner directive 2026-11-26: btrfs comes from Fedora 45 and glibc, gcc, gdb, binutils, llvm, lua and python are ported from the same tree. `tools/fedora-fetch.py` reads the release's real `repodata`, downloads each source RPM and verifies its published SHA-256 before use; the provenance ledger is `third_party/fedora/45/SOURCES.md`, the plan is `docs/superpowers/plans/2026-11-26-fedora45-toolchain.md`. btrfs-progs provides `mkfs.btrfs`/`btrfs`/`fsck.btrfs`; the kernel filesystem is ported from Fedora's `fs/btrfs` behind the rule-51 VFS provider so the on-disk format matches Fedora's tools. Porting order: the glibc-facing kernel syscall surface, binutils, glibc (`sysdeps/x86_64/zhaoxu`), gcc, gdb, llvm, lua, python.

## Repository rules that change how you work

- All repository scripts must be Python, sh or ps1 (rule 6); code must be generated by AI, never hand-written.
- One file does one job. Do not create catch-all files such as a single `shell.cpp`.
- The Yuanshuo core binary stays driver-free and app-free; OS_5P's IO/287 and BSD layer are part of `KERNEL.ELF`. Desktop/application code never goes into the kernel.
- `version.cfg` is the only place to edit versions (`os_version`, `kernel_version`, and the `YYYY-MM-DD` `build_date`); run `make version` in `src/` afterward. Update `build_date` for every routine build/revision; major = epic change, minor = 10+ features, patch = routine.
- `README.md` holds only the latest release; all history goes in `CHANGELOG.md`. README must keep Emoji/HTML.
- Sources of truth: `AGENTS.md` for rules and invariants, `docs/superpowers/` for designs, `version.cfg` for versions.
- Push priority: GitHub is the primary remote; GitCode is synced only for releases; Gitee is ignored (do not commit or push). Branches: GitHub `main`, GitCode `main`, Gitee `master`. Pushing from WSL fails without credentials; use Windows Git for `git push github main` and only `git push gitcode main` on release.
