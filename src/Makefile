# Zhaoxu OS build system.
#
# Four host environments are supported: native Linux, macOS, Windows
# (MSYS2/MinGW) and WSL2.  `python3 tools/build.py` detects the host and passes
# the right tool paths; `make` can also be run directly from a POSIX shell
# with the toolchain on PATH.

ifeq ($(OS),Windows_NT)
  ZOS_HOST ?= windows
else
  UNAME_S := $(shell uname -s 2>/dev/null)
  ifeq ($(UNAME_S),Darwin)
    ZOS_HOST ?= macos
  else
    ZOS_HOST ?= linux
  endif
endif

# Some MSYS make environments do not export OS=Windows_NT.  Detect the
# Windows host from the native process environment as a second signal so we
# never select the Linux `cc`/no-cross-target branch on Windows.
ifeq ($(ZOS_HOST),linux)
  ifneq ($(findstring Windows,$(ComSpec)$(COMSPEC)),)
    ZOS_HOST := windows
  endif
endif

# Bare-metal ELF objects on macOS/Windows need clang's cross target; Linux
# and WSL use their native ELF toolchain.  Ada is the one host-specific
# compiler (drivers are Ada): install a x86_64-elf GNAT on macOS/Windows and
# point ADA= at it, or override ADA=... for another cross compiler.
ifeq ($(ZOS_HOST),linux)
  CC      ?= gcc
  CXX     ?= g++
  # Pick the first installed gcc whose gnat1 frontend actually exists.  A
  # gcc binary without the matching gnat package reports
  # "-print-prog-name=gnat1" as bare "gnat1" and cannot compile Ada.
  ADA     ?= $(shell for cc in gcc-14 gcc-15 gcc-16 gnatgcc x86_64-elf-gcc; do \
               p=$$($$cc -print-prog-name=gnat1 2>/dev/null); \
               if [ -f "$$p" ]; then echo $$cc; break; fi; \
             done)
  LD      ?= ld.lld
  OBJCOPY ?= objcopy
  CROSS   ?=
else
  CC      ?= clang
  CXX     ?= clang++
  ADA     ?= x86_64-elf-gcc
  LD      ?= ld.lld
  OBJCOPY ?= llvm-objcopy
  CROSS   ?= --target=x86_64-elf
endif
# GNU make ships a built-in LD=ld, so "?=" above leaves the built-in in
# place and Linux links with GNU ld instead of ld.lld.  Replace only the
# built-in default; command-line and environment overrides still win.
ifeq ($(origin LD),default)
  LD := ld.lld
endif
# Image/packaging tools: overridable so build.py can point at the host copy
# (MSYS2 prefixes, Homebrew, or a custom PATH).
MKFS_VFAT  ?= mkfs.vfat
MMD        ?= mmd
MCOPY      ?= mcopy
MKSQUASHFS ?= mksquashfs
XORRISO    ?= xorriso
QEMU       ?= qemu-system-x86_64
TAR        ?= tar
ifeq ($(ZOS_HOST),linux)
  TAR_OWNER := --owner=0 --group=0 --numeric-owner
else
  TAR_OWNER :=
endif
ifeq ($(ZOS_HOST),windows)
  TAR_FORMAT :=
else
  TAR_FORMAT := --format=ustar
endif

BUILD   := build
OUT     := out
ESP     := esp/EFI/BOOT

CFLAGS  := $(CROSS) -m64 -std=gnu11 -O2 -g -ffreestanding -fno-pie -fno-pic \
           -fno-stack-protector -fno-asynchronous-unwind-tables \
           -mno-red-zone -mcmodel=kernel -mgeneral-regs-only \
           -mno-sse -mno-sse2 -mno-mmx -mno-avx \
           -Wall -Wextra -Wno-unused-parameter \
           -Ikernel/include -Ikernel -Ikernel/font \
           -Ithird_party/limine/include
CFLAGS += -MMD -MP
# Marks kernel translation units: string.h renames the C library family to the
# yuanshuo_ names the OS_5P link needs, and user programs keep the plain ones.
CFLAGS += -DZHAOXU_KERNEL_BUILD=1
# The kernel is C plus GAS only (rule 5); C++ is an application language.
PROC_SELFTEST ?= 0
DEBUG_SERIAL ?= 0
SCHED_STATS ?= 0
CFLAGS += -DPROC_SELFTEST=$(PROC_SELFTEST) -DDEBUG_SERIAL=$(DEBUG_SERIAL) -DSCHED_STATS=$(SCHED_STATS)
M0_BOOT_TEST ?= 0
CFLAGS += -DM0_BOOT_TEST=$(M0_BOOT_TEST)
M5_BOOT_TEST ?= 0
CFLAGS += -DM5_BOOT_TEST=$(M5_BOOT_TEST)
WLSTOCK_BOOT_TEST ?= 0
CFLAGS += -DWLSTOCK_BOOT_TEST=$(WLSTOCK_BOOT_TEST)
FT_BOOT_TEST ?= 0
CFLAGS += -DFT_BOOT_TEST=$(FT_BOOT_TEST)
GL_BOOT_TEST ?= 0
CFLAGS += -DGL_BOOT_TEST=$(GL_BOOT_TEST)
GLC_BOOT_TEST ?= 0
CFLAGS += -DGLC_BOOT_TEST=$(GLC_BOOT_TEST)
GBM_BOOT_TEST ?= 0
CFLAGS += -DGBM_BOOT_TEST=$(GBM_BOOT_TEST)
VK_BOOT_TEST ?= 0
CFLAGS += -DVK_BOOT_TEST=$(VK_BOOT_TEST)
FE_BOOT_TEST ?= 0
CFLAGS += -DFE_BOOT_TEST=$(FE_BOOT_TEST)
POSIX_BOOT_TEST ?= 0
CFLAGS += -DPOSIX_BOOT_TEST=$(POSIX_BOOT_TEST)
NLIBC_BOOT_TEST ?= 0
CFLAGS += -DNLIBC_BOOT_TEST=$(NLIBC_BOOT_TEST)
TOYBOX_BOOT_TEST ?= 0
CFLAGS += -DTOYBOX_BOOT_TEST=$(TOYBOX_BOOT_TEST)
PANIC_BOOT_TEST ?= 0
CFLAGS += -DPANIC_BOOT_TEST=$(PANIC_BOOT_TEST)
SPLASH_BOOT_TEST ?= 0
CFLAGS += -DSPLASH_BOOT_TEST=$(SPLASH_BOOT_TEST)
BRK_BOOT_TEST ?= 0
CFLAGS += -DBRK_BOOT_TEST=$(BRK_BOOT_TEST)
ABI_BOOT_TEST ?= 0
CFLAGS += -DABI_BOOT_TEST=$(ABI_BOOT_TEST)
KEXT_BOOT_TEST ?= 0
CFLAGS += -DKEXT_BOOT_TEST=$(KEXT_BOOT_TEST)
ZXE11_BOOT_TEST ?= 0
CFLAGS += -DZXE11_BOOT_TEST=$(ZXE11_BOOT_TEST)
CSH_BOOT_TEST ?= 0
CFLAGS += -DCSH_BOOT_TEST=$(CSH_BOOT_TEST)
PERSONALITY_SELFTEST ?= 0
CFLAGS += -DPERSONALITY_SELFTEST=$(PERSONALITY_SELFTEST)
FREEBSD_PERSONALITY ?= 0
CFLAGS += -DFREEBSD_PERSONALITY=$(FREEBSD_PERSONALITY)
# Zhaoxu OS runs OS_5P (rules 1, 5, 56): Yuanshuo, IO/287 and the BSD
# personality together are the kernel.  IO/287 is part of KERNEL.ELF, not an
# add-on; IO287=0 exists only to build the bare Yuanshuo core for diagnosis.
IO287 ?= 1
CFLAGS += -DIO287=$(IO287)
# make does not track CFLAGS changes; stamps keyed by the test mode force
# kernel/main.o to rebuild when a boot-time test toggles, so an ISO cannot
# silently ship a self-test kernel.
M0_STAMP := $(BUILD)/m0-$(M0_BOOT_TEST).stamp
$(BUILD)/m0-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/m0-*.stamp
	@touch $@
M5_STAMP := $(BUILD)/m5-$(M5_BOOT_TEST).stamp
$(BUILD)/m5-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/m5-*.stamp
	@touch $@
WLSTOCK_STAMP := $(BUILD)/wlstock-$(WLSTOCK_BOOT_TEST).stamp
$(BUILD)/wlstock-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/wlstock-*.stamp
	@touch $@
FT_STAMP := $(BUILD)/ft-$(FT_BOOT_TEST).stamp
$(BUILD)/ft-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/ft-*.stamp
	@touch $@
GL_STAMP := $(BUILD)/gl-$(GL_BOOT_TEST).stamp
$(BUILD)/gl-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/gl-*.stamp
	@touch $@
GBM_STAMP := $(BUILD)/gbm-$(GBM_BOOT_TEST).stamp
$(BUILD)/gbm-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/gbm-*.stamp
	@touch $@
GLC_STAMP := $(BUILD)/glc-$(GLC_BOOT_TEST).stamp
$(BUILD)/glc-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/glc-*.stamp
	@touch $@
VK_STAMP := $(BUILD)/vk-$(VK_BOOT_TEST).stamp
$(BUILD)/vk-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/vk-*.stamp
	@touch $@
FE_STAMP := $(BUILD)/fe-$(FE_BOOT_TEST).stamp
$(BUILD)/fe-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/fe-*.stamp
	@touch $@
POSIX_STAMP := $(BUILD)/posix-$(POSIX_BOOT_TEST).stamp
$(BUILD)/posix-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/posix-*.stamp
	@touch $@
PANIC_STAMP := $(BUILD)/panic-$(PANIC_BOOT_TEST).stamp
$(BUILD)/panic-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/panic-*.stamp
	@touch $@
SPLASH_STAMP := $(BUILD)/splash-$(SPLASH_BOOT_TEST).stamp
$(BUILD)/splash-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/splash-*.stamp
	@touch $@
BRK_STAMP := $(BUILD)/brk-$(BRK_BOOT_TEST).stamp
$(BUILD)/brk-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/brk-*.stamp
	@touch $@
ABI_STAMP := $(BUILD)/abi-$(ABI_BOOT_TEST).stamp
$(BUILD)/abi-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/abi-*.stamp
	@touch $@
KEXT_STAMP := $(BUILD)/kext-$(KEXT_BOOT_TEST).stamp
$(BUILD)/kext-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/kext-*.stamp
	@touch $@
ZXE11_STAMP := $(BUILD)/zxe11-$(ZXE11_BOOT_TEST).stamp
$(BUILD)/zxe11-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/zxe11-*.stamp
	@touch $@
CSH_STAMP := $(BUILD)/csh-$(CSH_BOOT_TEST).stamp
$(BUILD)/csh-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/csh-*.stamp
	@touch $@
TOYBOX_STAMP := $(BUILD)/toybox-$(TOYBOX_BOOT_TEST).stamp
$(BUILD)/toybox-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/toybox-*.stamp
	@touch $@
NLIBC_STAMP := $(BUILD)/nlibc-$(NLIBC_BOOT_TEST).stamp
$(BUILD)/nlibc-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/nlibc-*.stamp
	@touch $@
PERSONALITY_STAMP := $(BUILD)/personality-$(PERSONALITY_SELFTEST).stamp
$(BUILD)/personality-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/personality-*.stamp
	@touch $@
FREEBSD_STAMP := $(BUILD)/freebsd-personality-$(FREEBSD_PERSONALITY).stamp
$(BUILD)/freebsd-personality-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/freebsd-personality-*.stamp
	@touch $@
IO287_STAMP := $(BUILD)/io287-$(IO287).stamp
$(BUILD)/io287-%.stamp:
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/io287-*.stamp
	@touch $@
$(BUILD)/kernel/main.o: $(M0_STAMP) $(M5_STAMP) $(WLSTOCK_STAMP) $(FT_STAMP) $(GL_STAMP) $(GBM_STAMP) $(GLC_STAMP) $(VK_STAMP) $(FE_STAMP) $(POSIX_STAMP) $(NLIBC_STAMP) $(TOYBOX_STAMP) $(PANIC_STAMP) $(SPLASH_STAMP) $(BRK_STAMP) $(ABI_STAMP) $(KEXT_STAMP) $(ZXE11_STAMP) $(CSH_STAMP) $(PERSONALITY_STAMP) $(FREEBSD_STAMP) $(IO287_STAMP)
# The self-test body is compiled out unless the flag is on, so the object
# must follow the flag as well.
$(BUILD)/kernel/personality/selftest.o: $(PERSONALITY_STAMP)
ADAFLAGS := -c -gnatp -gnat2022 -O2 -g -fno-pie \
            -fno-stack-protector -mno-red-zone -mcmodel=kernel \
            -mgeneral-regs-only -mno-sse -mno-sse2 -mno-mmx -mno-avx \
            -Idrivers
LDFLAGS := -m elf_x86_64 -T kernel/linker.ld -nostdlib -static \
           --build-id=none -z max-page-size=0x1000
# Freestanding kernel C++ for IO/287: the kernel has no libstdc++, exceptions,
# RTTI or static construction machinery.
KERNEL_CXXFLAGS := $(filter-out -std=gnu11,$(CFLAGS)) -std=gnu++20 \
                   -fno-exceptions -fno-rtti -fno-threadsafe-statics \
                   -fno-use-cxa-atexit -nostdinc++
$(BUILD)/kernel/io287/%.o: kernel/io287/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(KERNEL_CXXFLAGS) -c $< -o $@
# ZhaoxuBootloader UEFI: C loader built as a PE32+ EFI application.
BOOT_CFLAGS = -target x86_64-pc-win32 -m64 -O2 -ffreestanding -fno-builtin \
              -fno-stack-protector -mno-stack-arg-probe -mno-red-zone \
              -fno-asynchronous-unwind-tables -Wall -Wextra \
              -Wno-unused-parameter -DHEADLESS=$(HEADLESS)
BOOT_LDFLAGS := /subsystem:efi_application /entry:efi_start /nodefaultlib \
                /debug:none

C_SRCS := kernel/main.c \
          kernel/boot/limine_boot.c \
          kernel/arch/x86_64/io.c \
          kernel/arch/x86_64/gdt.c \
          kernel/arch/x86_64/pic.c \
          kernel/arch/x86_64/cpu.c \
          kernel/arch/x86_64/percpu.c \
          kernel/arch/x86_64/apic.c \
          kernel/arch/x86_64/smp.c \
          kernel/int/idt.c \
          kernel/int/intc_x86.c \
          kernel/drivers/timer.c \
          kernel/mem/mmu.c \
          kernel/fs/initramfs.c \
          kernel/fs/fat32.c \
          kernel/fs/fat32_write.c \
          kernel/fs/fat32_format.c \
          kernel/fs/vfs.c \
          kernel/fs/mntfs.c \
          kernel/fs/tmpfs.c \
          kernel/fs/ramfs.c \
          kernel/fs/rootfs.c \
          kernel/fs/synfs.c \
          kernel/fs/procfs.c \
          kernel/fs/sysfs.c \
          kernel/fs/debugfs.c \
          kernel/fs/overlayfs.c \
          kernel/fs/efivarfs.c \
          kernel/fs/ecryptfs.c \
          kernel/fs/blockfs.c \
          kernel/fs/vfat.c \
          kernel/fs/exfat.c \
          kernel/fs/ntfs.c \
          kernel/fs/iso9660.c \
          kernel/fs/cdfs.c \
          kernel/fs/udf.c \
          kernel/fs/ubifs.c \
          kernel/fs/media.c \
          kernel/fs/block.c \
          kernel/fs/install.c \
          kernel/fs/btrfs_install.c \
          kernel/lib/crc32.c \
          kernel/lib/fbcon.c \
          kernel/lib/fbdraw.c \
          kernel/lib/splash.c \
          kernel/lib/random.c \
          kernel/lib/time.c \
          kernel/lib/inflate.c \
          kernel/crypto/sha256.c \
          kernel/crypto/aes.c \
          kernel/proc/process.c \
          kernel/proc/process_fork.c \
          kernel/proc/elf_loader.c \
          kernel/proc/anon.c \
          kernel/proc/futex.c \
          kernel/proc/signal.c \
          kernel/proc/task_syscall.c \
          kernel/proc/time_syscall.c \
          kernel/proc/info_syscall.c \
          kernel/proc/zxe_loader.c \
          kernel/proc/syscall.c \
          kernel/proc/linux_abi.c \
          kernel/proc/linux_abi2.c \
          kernel/proc/clone.c \
          kernel/proc/tty.c \
          kernel/proc/pty.c \
          kernel/proc/io_syscall.c \
          kernel/proc/dev.c \
          kernel/proc/fsrpc.c \
          kernel/proc/thread.c \
          kernel/personality/personality.c \
          kernel/personality/selftest.c \
          kernel/ipc/port.c \
          kernel/ipc/kport.c \
          kernel/ipc/shm.c \
          kernel/ipc/zfd.c \
          kernel/ipc/unix_socket.c \
          kernel/ipc/memfd.c \
          kernel/ipc/pipe.c \
          kernel/ipc/eventfd.c \
          kernel/ipc/timerfd.c \
          kernel/ipc/epoll.c \
          kernel/lib/string.c \
          kernel/lib/panic.c \
          kernel/lib/klog.c \
          kernel/lib/printf.c \
          kernel/lib/console.c \
          kernel/mem/pmm.c \
          kernel/mem/vmm.c \
          kernel/mem/heap.c
# The FreeBSD personality glue only exists when the port is linked.
ifeq ($(FREEBSD_PERSONALITY),1)
C_SRCS += kernel/personality/freebsd/boot.c
endif
# IO/287: the OS_5P device registry and PCI bus backend.  Rule 5 assigns
# IO/287 to C++; the kernel-side build keeps it freestanding (no exceptions,
# RTTI, static guards or C++ runtime).
ifeq ($(IO287),1)
CXX_SRCS += kernel/io287/core.cpp kernel/io287/pci.cpp kernel/io287/abi.cpp
# The kext loader registers drivers through IO/287, so it belongs to the same
# build unit; the rule-9 clean core (IO287=0) has neither.
C_SRCS += kernel/kext/loader.c
endif
ASM_SRCS := kernel/arch/x86_64/entry.S \
            kernel/arch/x86_64/gdt_flush.S \
            kernel/arch/x86_64/isr.S \
            kernel/arch/x86_64/user.S \
            kernel/arch/x86_64/switch.S \
            kernel/arch/x86_64/ap_trampoline.S

OBJS := $(patsubst %.c,$(BUILD)/%.o,$(C_SRCS)) \
        $(patsubst %.cpp,$(BUILD)/%.o,$(CXX_SRCS)) \
        $(patsubst %.S,$(BUILD)/%.o,$(ASM_SRCS)) \
        $(BUILD)/initramfs.o
DEPS := $(OBJS:.o=.d)

HEADLESS ?= 0
.DEFAULT_GOAL := all
HEADLESS_HEADER := $(BUILD)/headless.h

$(HEADLESS_HEADER): FORCE
	@mkdir -p $(BUILD)
	@printf '#define BUILD_HEADLESS %s\n' '$(HEADLESS)' > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

FORCE:

.PHONY: all clean run iso run-iso run-install run-bios run-install-bios run-disk tree-doc disk-doc version fonts host-test fsplus-test bash csh os5p-iso os5p-full-iso FORCE

# The kernel is built for the ISO and the installer; Limine stays the only
# boot manager (rules 8/31), and the installed ESP carries the kernel and
# modules as plain files.
all: $(OUT)/kernel.elf $(BUILD)/limine-host

# MiSans/MiSans Global are not redistributable, so they are fetched here.
FONT_FILES := initramfs/data/MiSans-Regular.ttf \
              initramfs/data/MiSansLatinVF.ttf \
              initramfs/data/Inter-Regular.otf

fonts:
	$(PYTHON) tools/fetch-fonts.py

$(FONT_FILES):
	$(PYTHON) tools/fetch-fonts.py

# Sync the version from version.cfg (repo root) into all surfaces.
version:
	$(PYTHON) tools/version.py

# Host-detection unit tests (pure Python, runs on every supported host).
host-test:
	$(PYTHON) tests/tools/host_test.py

# FS+ on-disk format tests (host compiler; not linked into the kernel).
fsplus-test:
	$(PYTHON) tools/fsplus-test.py

# ---- Ring 3 programs -------------------------------------------------
USER_CFLAGS := $(CROSS) -m64 -std=gnu11 -O2 -ffreestanding -fpie \
               -fno-stack-protector -fno-asynchronous-unwind-tables \
               -mno-red-zone -mno-sse -mno-sse2 \
               -mno-mmx -mno-avx -Wall -Wextra -Wno-unused-parameter
# clang is only the compile driver on macOS/Windows; steer its links to lld
# so user programs/ADE are linked for the x86_64-elf target, not the host.
ifeq ($(ZOS_HOST),linux)
  USER_LINK_TARGET :=
else
  USER_LINK_TARGET := $(CROSS) -fuse-ld=lld
endif
# Some clang builds drop the driver-level -shared for the bare x86_64-elf
# target, which makes ld.lld emit ET_EXEC and breaks zxe-pack.  Hand the
# flag straight to the linker; it is idempotent where the driver also
# forwards it.
USER_LDFLAGS := $(USER_LINK_TARGET) -nostdlib -Wl,-shared -Wl,-Bsymbolic,--build-id=none \
                -Wl,-T,user/user.ld -Wl,-z,max-page-size=0x1000
# Python drives the ELF->.zxe and ISO tooling (rule 6).  Linux, macOS and WSL
# provide python3 on PATH; native Windows builds normally have python.exe.
ifeq ($(ZOS_HOST),windows)
  PYTHON ?= python.exe
else
  PYTHON ?= $(shell command -v python3 2>/dev/null || command -v python 2>/dev/null)
  ifeq ($(strip $(PYTHON)),)
    PYTHON := python3
  endif
endif

# A recipe that dies half way must not leave its target behind: some WSL
# interop builds report exit 0 for a Windows binary that aborted, so the ISO
# rule detects failure through $@.patched instead, and a failed patch has to
# invalidate the half-written ISO rather than look up to date next time.
.DELETE_ON_ERROR:

$(BUILD)/%.uelf: user/%.c user/userlib.c user/userlib.h user/user.ld
	@mkdir -p $(BUILD)
	$(CC) $(USER_CFLAGS) $(USER_LDFLAGS) -o $@ user/$*.c user/userlib.c

$(OUT)/%.zxe: $(BUILD)/%.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py $< $@

# Static ET_EXEC at 1 TiB: exercises the kernel ELF path (auxv, envp, brk).
$(OUT)/elf_test.elf: user/elf_test.c user/userlib.c user/userlib.h user/user-exec.ld
	@mkdir -p $(OUT)
	$(CC) $(USER_CFLAGS) -fno-pie -mcmodel=large -nostdlib -no-pie \
	  -Wl,--build-id=none -Wl,-T,user/user-exec.ld \
	  -Wl,-z,max-page-size=0x1000 -o $@ user/elf_test.c user/userlib.c

# ---- newlib smoke program -------------------------------------------
# newlib 4.6 must be built PIC; tools/newlib.py prepares it in the WSL home
# directory because autoconf rejects the repository path's spaces.
NEWLIB_ROOT ?= $(HOME)/newlib/install/x86_64-elf
NEWLIB_CC ?= clang
NEWLIB_CFLAGS := --target=x86_64-unknown-elf -m64 -O2 -fPIE -ffreestanding \
                 -fno-stack-protector -fno-asynchronous-unwind-tables \
                 -mno-red-zone -Wall -Wextra -Iuser/lib/posix/include \
                 -I$(NEWLIB_ROOT)/include
NL_BUILD := $(BUILD)/newlib

# POSIX glue is split by responsibility (rules 23/29): file/process syscalls,
# termios, signals, accounts, paths, directory streams, limits and time.
POSIX_NAMES := $(notdir $(basename $(wildcard user/lib/posix/*.c)))
POSIX_OBJS := $(addprefix $(NL_BUILD)/,$(addsuffix .o,$(POSIX_NAMES)))

$(NL_BUILD)/%.o: user/lib/posix/%.c
	@mkdir -p $(dir $@)
	$(NEWLIB_CC) $(NEWLIB_CFLAGS) -c $< -o $@

$(NL_BUILD)/newlib_hello.o: user/newlib_hello.c
	@mkdir -p $(dir $@)
	$(NEWLIB_CC) $(NEWLIB_CFLAGS) -c $< -o $@

$(NL_BUILD)/crt0.o: user/lib/posix/crt0.S
	@mkdir -p $(dir $@)
	$(NEWLIB_CC) $(NEWLIB_CFLAGS) -c $< -o $@

$(BUILD)/nlib_hello.uelf: $(NL_BUILD)/crt0.o $(NL_BUILD)/newlib_hello.o \
                          $(POSIX_OBJS) user/user.ld
	@test -f $(NEWLIB_ROOT)/lib/libc.a || { \
	  echo "newlib is missing; run: python3 tools/newlib.py"; exit 1; }
	$(LD) -m elf_x86_64 -shared -Bsymbolic --build-id=none \
	  -z max-page-size=0x1000 -T user/user.ld -o $@ \
	  $(NL_BUILD)/crt0.o $(NL_BUILD)/newlib_hello.o $(POSIX_OBJS) \
	  $(NEWLIB_ROOT)/lib/libc.a $(NEWLIB_ROOT)/lib/libm.a

# ncurses 6.5 built from source against newlib; the terminfo entry lives in
# initramfs/usr/share/terminfo/z/zhaoxu.
NCURSES_ROOT ?= /home/tindo/ncurses-build
NCURSES_CFLAGS := -I$(NCURSES_ROOT)/include

$(NL_BUILD)/ncurses_hello.o: user/ncurses_hello.c
	@mkdir -p $(dir $@)
	$(NEWLIB_CC) $(NEWLIB_CFLAGS) $(NCURSES_CFLAGS) -c $< -o $@

$(BUILD)/ncurses_hello.uelf: $(NL_BUILD)/crt0.o $(NL_BUILD)/ncurses_hello.o \
                             $(POSIX_OBJS) user/user.ld
	@test -f $(NCURSES_ROOT)/lib/libncurses.a || { \
	  echo "ncurses is missing; build it against newlib first"; exit 1; }
	$(LD) -m elf_x86_64 -shared -Bsymbolic --build-id=none \
	  -z max-page-size=0x1000 -T user/user.ld -o $@ --start-group \
	  $(NL_BUILD)/crt0.o $(NL_BUILD)/ncurses_hello.o $(POSIX_OBJS) \
	  $(NCURSES_ROOT)/lib/libncurses.a $(NCURSES_ROOT)/lib/libtinfo.a \
	  $(NEWLIB_ROOT)/lib/libc.a $(NEWLIB_ROOT)/lib/libm.a --end-group

# ---- ADE ring 3 display server --------------------------------------
ADE_BUILD := $(BUILD)/ade
ADE_INCLUDES := -Iuser -Iuser/lib/include -Ikernel/include -Ikernel \
                -Ikernel/font
ADE_CFLAGS := $(USER_CFLAGS) $(ADE_INCLUDES) \
              -DZOS_USER -MMD -MP
ADE_CXXFLAGS := $(filter-out -std=gnu11,$(ADE_CFLAGS)) -std=gnu++20 \
                -fno-exceptions -fno-rtti -fno-threadsafe-statics \
                -fno-use-cxa-atexit
ADE_FONT_CFLAGS := $(filter-out -mno-sse -mno-sse2 -mno-mmx -mno-avx,\
                  $(ADE_CFLAGS)) -msse2 -mno-avx -fno-math-errno
ADE_C_SRCS := user/lib/shim.c user/lib/string_extra.c user/lib/heap.c user/userlib.c \
              kernel/gfx/render.c kernel/gfx/svg.c kernel/font/font.c \
              apps/ADE/compositor/cursor.c \
              apps/ADE/compositor/cursor_stb.c
ADE_FONT_SRCS := user/lib/freetype/ttf_freetype.c
ADE_CXX_SRCS := apps/ADE/main.cpp apps/ADE/wallpaper.cpp \
                apps/ADE/menubar.cpp apps/ADE/dock.cpp apps/ADE/about.cpp \
                apps/ADE/icons.cpp apps/ADE/display/server.cpp \
                apps/ADE/winmgr/dwm.cpp \
                apps/ADE/compositor/compositor.cpp
ADE_OBJS := $(patsubst %.c,$(ADE_BUILD)/%.o,$(ADE_C_SRCS)) \
            $(patsubst %.c,$(ADE_BUILD)/%.o,$(ADE_FONT_SRCS)) \
            $(patsubst %.cpp,$(ADE_BUILD)/%.o,$(ADE_CXX_SRCS))
ADE_DEPS := $(ADE_OBJS:.o=.d)

# Rule 33: the default wallpaper is converted once at build time into a raw
# RGB888 frame and linked into ADE as a read-only blob.
WALLPAPER_SRC := apps/ADE/web/wallpaper/3pty/img0.jpg
WALLPAPER_RAW := $(ADE_BUILD)/wallpaper.rgb
WALLPAPER_OBJ := $(ADE_BUILD)/wallpaper.o

$(WALLPAPER_RAW): $(WALLPAPER_SRC) tools/wallpaper-raw.py
	@mkdir -p $(dir $@)
	$(PYTHON) tools/wallpaper-raw.py $< $@

$(WALLPAPER_OBJ): $(WALLPAPER_RAW)
	objcopy -I binary -O elf64-x86-64 -B i386:x86-64 \
	  --rename-section .data=.rodata,alloc,load,readonly,data,contents \
	  --redefine-sym _binary_build_ade_wallpaper_rgb_start=ade_wallpaper_rgb_start \
	  --redefine-sym _binary_build_ade_wallpaper_rgb_end=ade_wallpaper_rgb_end \
	  $< $@

$(ADE_BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(ADE_CFLAGS) -c $< -o $@

$(ADE_BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(ADE_CXXFLAGS) -c $< -o $@

$(ADE_BUILD)/user/lib/freetype/ttf_freetype.o: user/lib/freetype/ttf_freetype.c
	@mkdir -p $(dir $@)
	$(CC) $(FREETYPE_CFLAGS) $(ADE_FONT_CFLAGS) -c $< -o $@

$(BUILD)/aqua.uelf: $(ADE_OBJS) $(FREETYPE_OBJS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_LDFLAGS) -Wl,--gc-sections -o $@ $(ADE_OBJS) $(FREETYPE_OBJS)

# ---- ADE client (welcome window) ------------------------------------
WELCOME_SRCS := user/welcome_client.c user/lib/ade_client.c user/userlib.c
WELCOME_HDRS := user/userlib.h user/lib/include/ade_protocol.h \
                user/lib/include/ade_client.h

$(BUILD)/welcome_client.uelf: $(WELCOME_SRCS) $(WELCOME_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/include -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(WELCOME_SRCS)

CALC_SRCS := user/calc_client.c user/lib/ade_client.c user/userlib.c

$(BUILD)/calc_client.uelf: $(CALC_SRCS) $(WELCOME_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/include -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(CALC_SRCS)

# Orchestrd: PID 1 service manager (rule 31).  C++ because it is an
# application, not kernel code (rule 5).
ORCHESTRD_OBJS := $(BUILD)/orchestrd.o

$(BUILD)/orchestrd.o: user/orchestrd.cpp user/userlib.h user/user.ld
	@mkdir -p $(dir $@)
	$(CXX) $(ADE_CXXFLAGS) -c $< -o $@

$(BUILD)/orchestrd.uelf: $(ORCHESTRD_OBJS) $(BUILD)/orchestrd_userlib.o user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_LDFLAGS) -o $@ $(ORCHESTRD_OBJS) $(BUILD)/orchestrd_userlib.o

$(BUILD)/orchestrd_userlib.o: user/userlib.c user/userlib.h
	@mkdir -p $(dir $@)
	$(CC) $(ADE_CFLAGS) -c $< -o $@

TERMINAL_SRCS := user/terminal_client.c user/lib/ade_client.c user/userlib.c

$(BUILD)/terminal_client.uelf: $(TERMINAL_SRCS) $(WELCOME_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/include -Ikernel/include 	  $(USER_LDFLAGS) -o $@ $(TERMINAL_SRCS)

# Setup is text mode on the kernel console: no ADE client, no compositor.
INSTALL_SRCS := user/install_client.c user/userlib.c

$(BUILD)/install_client.uelf: $(INSTALL_SRCS) user/userlib.h user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/include -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(INSTALL_SRCS)

# ---- Ring3 KMS display service (M1) ---------------------------------
DISPLAY_SRCS := apps/display/main.c apps/display/pci.c apps/drivers/glue.c \
                user/userlib.c
DISPLAY_HDRS := user/userlib.h kernel/include/io.h kernel/include/types.h

$(BUILD)/display.uelf: $(DISPLAY_SRCS) $(DISPLAY_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iapps/drivers -Iuser -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(DISPLAY_SRCS)

# ---- Wayland core server and shm demo (M2) --------------------------
WAYLAND_SRCS := apps/wayland/main.c user/userlib.c
WLDEMO_SRCS := user/wl_demo.c user/userlib.c

$(BUILD)/wayland.uelf: $(WAYLAND_SRCS) user/userlib.h user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(WAYLAND_SRCS)

$(BUILD)/wldemo.uelf: $(WLDEMO_SRCS) user/userlib.h user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(WLDEMO_SRCS)

# ---- Stock libwayland client (M5/M6) --------------------------------
# The upstream client core, the generated core/xdg-shell protocol code and
# the libffi SysV backend are built freestanding.  compat.c supplies the libc,
# errno, pthread and socket surface; wayland-os-zos.c replaces the Linux
# descriptor-flag helpers.  --gc-sections drops libffi's Windows/closure code.
WLSTOCK_BUILD := $(BUILD)/wlstock
WLSTOCK_INCLUDES := -Ithird_party/wayland -Ithird_party/wayland/src \
                    -Ithird_party/wayland/protocol -Ithird_party/libffi \
                    -Iuser -Iuser/lib/wayland
WLSTOCK_CFLAGS := $(USER_CFLAGS) -fvisibility=hidden -ffunction-sections \
                  -fdata-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
                  -D_GNU_SOURCE $(WLSTOCK_INCLUDES)
WLSTOCK_HDRS := third_party/wayland/src/wayland-client.h \
                third_party/wayland/src/wayland-client-core.h \
                third_party/wayland/src/wayland-util.h \
                third_party/wayland/src/wayland-private.h \
                third_party/wayland/src/wayland-os.h \
                third_party/wayland/src/wayland-version.h \
                third_party/wayland/protocol/wayland-client-protocol.h \
                third_party/wayland/protocol/xdg-shell-client-protocol.h \
                third_party/libffi/ffi.h third_party/libffi/ffitarget.h \
                third_party/libffi/fficonfig.h third_party/libffi/ffi_common.h \
                user/lib/wayland/compat.c user/lib/wayland/wayland-os-zos.c

WLSTOCK_OBJS := $(WLSTOCK_BUILD)/wayland-client.o \
                $(WLSTOCK_BUILD)/wayland-util.o \
                $(WLSTOCK_BUILD)/connection.o \
                $(WLSTOCK_BUILD)/wayland-protocol.o \
                $(WLSTOCK_BUILD)/xdg-shell-protocol.o \
                $(WLSTOCK_BUILD)/compat.o \
                $(WLSTOCK_BUILD)/wayland-os-zos.o \
                $(WLSTOCK_BUILD)/stock-demo.o \
                $(WLSTOCK_BUILD)/userlib.o \
                $(WLSTOCK_BUILD)/ffi-prep.o \
                $(WLSTOCK_BUILD)/ffi-types.o \
                $(WLSTOCK_BUILD)/ffi-64.o \
                $(WLSTOCK_BUILD)/ffi-unix64.o

$(WLSTOCK_BUILD)/wayland-client.o: third_party/wayland/src/wayland-client.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/wayland-util.o: third_party/wayland/src/wayland-util.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/connection.o: third_party/wayland/src/connection.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/wayland-protocol.o: third_party/wayland/protocol/wayland-protocol.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/xdg-shell-protocol.o: third_party/wayland/protocol/xdg-shell-protocol.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/compat.o: user/lib/wayland/compat.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/wayland-os-zos.o: user/lib/wayland/wayland-os-zos.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/stock-demo.o: user/lib/wayland/stock_demo.c $(WLSTOCK_HDRS) user/userlib.h
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/userlib.o: user/userlib.c user/userlib.h
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -Ikernel/include -c $< -o $@

$(WLSTOCK_BUILD)/ffi-prep.o: third_party/libffi/prep_cif.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/ffi-types.o: third_party/libffi/types.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/ffi-64.o: third_party/libffi/ffi64.c $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(WLSTOCK_CFLAGS) -c $< -o $@

$(WLSTOCK_BUILD)/ffi-unix64.o: third_party/libffi/unix64.S $(WLSTOCK_HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Ithird_party/libffi -c $< -o $@

$(BUILD)/wlstock.uelf: $(WLSTOCK_OBJS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_LDFLAGS) -Wl,--gc-sections -o $@ $(WLSTOCK_OBJS)

# ---- FreeType port (rule 18) ----------------------------------------
FREETYPE_BUILD := $(BUILD)/freetype
FREETYPE_INCLUDES := -Ithird_party/freetype/include -Iuser/lib/freetype \
                     -Iuser -Iuser/lib/include -Ikernel/include
FREETYPE_CFLAGS := $(filter-out -mno-sse -mno-sse2 -mno-mmx -mno-avx,$(USER_CFLAGS)) \
                   -O2 -fno-strict-aliasing -msse2 -mno-avx -fvisibility=hidden -ffunction-sections \
                   -fdata-sections -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 \
                   -D_GNU_SOURCE $(FREETYPE_INCLUDES) -DFT2_BUILD_LIBRARY \
                   -DFT_CONFIG_OPTIONS_H='"ftoption_zos.h"' \
                   -DFT_CONFIG_MODULES_H='"ftmodule_zos.h"'
FREETYPE_SRCS := third_party/freetype/src/base/ftbase.c \
                 third_party/freetype/src/base/ftinit.c \
                 third_party/freetype/src/base/ftsystem.c \
                 third_party/freetype/src/base/ftdebug.c \
                 third_party/freetype/src/base/ftbitmap.c \
                 third_party/freetype/src/base/ftmm.c \
                 third_party/freetype/src/sfnt/sfnt.c \
                 third_party/freetype/src/truetype/truetype.c \
                 third_party/freetype/src/cff/cff.c \
                 third_party/freetype/src/psaux/psaux.c \
                 third_party/freetype/src/psnames/psnames.c \
                 third_party/freetype/src/smooth/smooth.c
FREETYPE_OBJS := $(patsubst third_party/freetype/src/%.c,$(FREETYPE_BUILD)/%.o,$(FREETYPE_SRCS)) \
                 $(FREETYPE_BUILD)/ft_compat.o \
                 $(FREETYPE_BUILD)/setjmp_zos.o

# FREETYPE_OBJS is declared after the Aqua rules, so add this dependency
# after expansion as well; otherwise parallel make can link Aqua before the
# FreeType objects have been built.
$(BUILD)/aqua.uelf: $(FREETYPE_OBJS)

$(FREETYPE_BUILD)/%.o: third_party/freetype/src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(FREETYPE_CFLAGS) -c $< -o $@

# GCC miscompiles FreeType's gray rasterizer at -O1/-O2 with this
# configuration (the host verification crashes in FT_Render_Glyph); keep this
# one translation unit unoptimized until the upstream fix is identified.
$(FREETYPE_BUILD)/smooth/smooth.o: third_party/freetype/src/smooth/smooth.c
	@mkdir -p $(dir $@)
	$(CC) $(FREETYPE_CFLAGS) -O0 -c $< -o $@

$(FREETYPE_BUILD)/ft_compat.o: user/lib/freetype/ft_compat.c
	@mkdir -p $(dir $@)
	$(CC) $(FREETYPE_CFLAGS) -c $< -o $@

$(FREETYPE_BUILD)/setjmp_zos.o: user/lib/freetype/setjmp_zos.S
	@mkdir -p $(dir $@)
	$(CC) -m64 -c $< -o $@

$(FREETYPE_BUILD)/ft_test.o: user/lib/freetype/ft_test.c
	@mkdir -p $(dir $@)
	$(CC) $(FREETYPE_CFLAGS) -Iuser -c $< -o $@

$(BUILD)/ft_test.uelf: $(FREETYPE_OBJS) $(FREETYPE_BUILD)/ft_test.o \
                       $(WLSTOCK_BUILD)/compat.o $(WLSTOCK_BUILD)/userlib.o \
                       user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_LDFLAGS) -Wl,--gc-sections -o $@ $(FREETYPE_BUILD)/ft_test.o \
	  $(FREETYPE_OBJS) $(WLSTOCK_BUILD)/compat.o $(WLSTOCK_BUILD)/userlib.o

# ---- OpenGL 1.1 software renderer (rule 38) -------------------------
# The scalar float pipeline needs XMM registers, so this translation unit
# opts out of the user tree's -mno-sse (same exception as the FreeType
# sources).  heap.c supplies malloc/free for the depth buffer.
GL_CFLAGS := $(filter-out -mno-sse -mno-sse2 -mno-mmx -mno-avx,$(USER_CFLAGS)) \
             -O2 -msse2 -mno-avx -fno-math-errno -Iuser/lib/opengl \
             -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
GL_SRCS := user/lib/opengl/gl.c user/lib/heap.c user/userlib.c
GL_HDRS := user/lib/opengl/GL/gl.h user/userlib.h

$(BUILD)/gl_test.uelf: user/gl_test.c $(GL_SRCS) $(GL_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(GL_CFLAGS) -Iuser $(USER_LDFLAGS) -Wl,--gc-sections -o $@ \
	  user/gl_test.c $(GL_SRCS)

# ---- GBM buffer management -------------------------------------------
# memfd-backed buffers: the same descriptor is mmap-able by the client,
# passable over SCM_RIGHTS to the Wayland server and scannable by /bin/display.
GBM_SRCS := user/lib/gbm/gbm.c user/userlib.c
GBM_HDRS := user/lib/gbm/gbm.h user/userlib.h

$(BUILD)/gbm_test.uelf: user/gbm_test.c $(GBM_SRCS) $(GBM_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/gbm $(USER_LDFLAGS) -o $@ \
	  user/gbm_test.c $(GBM_SRCS)

# ---- static glibc program (requires tools/glibc.py) -------------------
# Built from the port's sysroot with the cross compiler.  The 1 TiB text
# segment keeps user code out of the 0-64 GiB identity map and the forced
# unwind/TLS symbols pull the weak static-libc helpers out of libc.a.
GLC_SYSROOT ?= $(HOME)/glibc-build/sysroot
GLC_CC ?= $(HOME)/gcc-build/install/bin/x86_64-zhaoxu-gcc
GLC_LIB := $(GLC_SYSROOT)/usr/lib

$(OUT)/hello_glibc: user/glibc_hello.c $(GLC_LIB)/libc.a
	@mkdir -p $(OUT)
	@test -f $(GLC_LIB)/libc.a || { \
	  echo "glibc sysroot missing at $(GLC_SYSROOT); run tools/glibc.py"; \
	  exit 1; }
	$(GLC_CC) -isystem $(GLC_SYSROOT)/usr/include -nostdlib -static \
	  -no-pie -O2 -fPIC -Wl,-Ttext-segment=0x10000000000 \
	  $(GLC_LIB)/crt1.o $(GLC_LIB)/crti.o user/glibc_hello.c \
	  $(GLC_LIB)/crtn.o \
	  -Wl,-u,__pthread_unwind -Wl,-u,__call_tls_dtors \
	  -Wl,-u,__printf_buffer_flush_obstack \
	  -Wl,-u,__printf_buffer_flush_dprintf \
	  -L$(GLC_LIB) -lc -lgcc -o $@

# ---- Vulkan software ICD (rule 37) -----------------------------------
# The ICD and its SPIR-V interpreter use scalar floats, so they opt out of
# -mno-sse like the OpenGL and FreeType sources.
VK_CFLAGS := $(filter-out -mno-sse -mno-sse2 -mno-mmx -mno-avx,$(USER_CFLAGS)) \
             -O2 -msse2 -mno-avx -fno-math-errno \
             -Ithird_party/vulkan-headers/include -Iuser/lib/vulkan \
             -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0
VK_SRCS := user/lib/vulkan/vulkan_soft.c user/lib/vulkan/spirv.c \
           user/lib/heap.c user/userlib.c
VK_HDRS := third_party/vulkan-headers/include/vulkan/vulkan.h \
           third_party/vulkan-headers/include/vulkan/vulkan_core.h \
           user/lib/vulkan/spirv.h user/lib/vulkan/test_shaders.h \
           user/userlib.h

$(BUILD)/vk_test.uelf: user/vk_test.c $(VK_SRCS) $(VK_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(VK_CFLAGS) -Iuser $(USER_LDFLAGS) -Wl,--gc-sections -o $@ \
	  user/vk_test.c $(VK_SRCS)

# ---- ZAF graphics (Z0) ----------------------------------------------
ZAF_GFX_HDRS := user/lib/include/zaf_gfx.h user/userlib.h
ZAF_GFX_SRCS := user/zaf_gfx_demo.c user/lib/zaf_gfx_soft.c user/userlib.c

$(BUILD)/zaf_gfx_demo.uelf: $(ZAF_GFX_SRCS) $(ZAF_GFX_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Iuser -Iuser/lib/include -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(ZAF_GFX_SRCS)

# ---- bash: the Ring 3 shell -----------------------------------------
# The vendored GNU bash 5.3 source is cross-built against newlib by
# tools/bash.py and packed as a ZXE image.
$(OUT)/bash.elf: tools/bash.py third_party/bash/configure user/elf.ld
	$(PYTHON) tools/bash.py

bash: $(OUT)/bash.elf

# ---- csh: the default login shell (rule 1) --------------------------
# tcsh 6.24.16 from the Fedora 45 SRPM, cross-built against newlib and the
# ncurses libtinfo by tools/csh.py.
$(OUT)/csh.elf: tools/csh.py third_party/tcsh/tcsh-6.24.16.tar.gz user/elf.ld
	$(PYTHON) tools/csh.py

csh: $(OUT)/csh.elf

# ---- ext4fs: the Ring3 ext4 service --------------------------------
# Owns the OS-independent ext4 core (fs/ext4) and talks to the kernel over
# the fs_rpc page; the kernel keeps its own copy until the VFS is forwarded.
EXT4FS_SRCS := apps/ext4fs/main.c apps/ext4fs/service.c \
               apps/ext4fs/blk.c apps/ext4fs/arena.c \
               fs/ext4/ext4_env.c fs/ext4/ext4_mount.c \
               fs/ext4/ext4_extent.c fs/ext4/ext4_dir.c \
               fs/ext4/ext4_read.c fs/ext4/ext4_alloc.c \
               fs/ext4/ext4_write.c fs/ext4/ext4_format.c \
               user/userlib.c kernel/lib/string.c kernel/lib/printf.c
EXT4FS_HDRS := $(wildcard fs/ext4/*.h) apps/ext4fs/ext4fs.h \
               kernel/include/fs_rpc.h user/userlib.h

$(BUILD)/ext4fs.uelf: $(EXT4FS_SRCS) $(EXT4FS_HDRS) user/user.ld
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -Ifs/ext4 -Iapps/ext4fs -Iuser -Ikernel/include \
	  $(USER_LDFLAGS) -o $@ $(EXT4FS_SRCS)

# ---- OS_5P kexts (rule 50) ------------------------------------------
# A kext payload is linked at its slot in the fixed window, so the loader
# maps it as-is with no runtime relocation.  kext/selftest proves the path.
KEXT_SELFTEST_DIR := $(BUILD)/kext/selftest.kext
KEXT_SELFTEST_SRCS := kext/selftest/main.c
KEXT_SELFTEST_OBJS := $(patsubst %.c,$(BUILD)/%.o,$(KEXT_SELFTEST_SRCS))

$(BUILD)/kext/selftest/main.o: kext/selftest/main.c kernel/include/io287.h \
                               kernel/include/kext.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KEXT_SELFTEST_DIR)/payload: $(KEXT_SELFTEST_OBJS) kext/kext.ld
	@mkdir -p $(dir $@)
	$(LD) -m elf_x86_64 -T kext/kext.ld -nostdlib -static \
	  --build-id=none -o $@ $(KEXT_SELFTEST_OBJS)

# ---- Ring3 drivers: one .udrv per driver (rule 60) -------------------
# The old multi-driver /bin/drivers.udrv service is gone.  Each bundle links
# exactly one driver source plus the shared runtime; the kernel gives each
# its own channel and routes block/input/RTC requests by capability.
DRV_BUILD := $(BUILD)/drv
DRV_ADAFLAGS := -c -gnatp -gnat2022 -O2 -fpie -fno-stack-protector \
                -mno-red-zone -mgeneral-regs-only \
                -mno-sse -mno-sse2 -mno-mmx -mno-avx -Idrivers \
                -I$(DRV_BUILD)/ada
DRV_ADA_SRCS := drivers/ahci.adb drivers/ide.adb \
                drivers/pci.adb drivers/pcie.adb \
                drivers/ps2.adb drivers/mouse.adb drivers/serial.adb \
                drivers/acpi.adb drivers/xhci.adb drivers/usb_msc.adb
DRV_ADA_OBJS := $(patsubst drivers/%.adb,$(DRV_BUILD)/ada/%.o,$(DRV_ADA_SRCS))
DRV_COMMON_SRCS := apps/drivers/common/runtime.c apps/drivers/glue.c \
                   user/userlib.c kernel/lib/printf.c
DRV_INCLUDES := -Iapps/drivers -Iuser -Ikernel/include
DRV_PCI_ADA := $(DRV_BUILD)/ada/pci.o $(DRV_BUILD)/ada/pcie.o

$(DRV_BUILD)/ada/%.o: drivers/%.adb
	@mkdir -p $(dir $@)
	$(ADA) $(DRV_ADAFLAGS) -o $@ $<

# usb_msc withs xhci, so its ALI file must exist before GNAT compiles it.
$(DRV_BUILD)/ada/xhci.o: drivers/xhci.ads
$(DRV_BUILD)/ada/usb_msc.o: $(DRV_BUILD)/ada/xhci.o drivers/usb_msc.ads
$(DRV_BUILD)/ada/pci.o: $(DRV_BUILD)/ada/pcie.o drivers/pcie.ads
$(DRV_BUILD)/ada/ide.o: drivers/ide.ads

# $(1) bundle name, $(2) extra C sources, $(3) Ada objects.
define DRV_BUNDLE
$(BUILD)/drv/$(1).uelf: apps/drivers/$(1)_main.c $(2) $(DRV_COMMON_SRCS) $(3) \
                        user/user.ld
	@mkdir -p $$(dir $$@)
	$(CC) $(USER_CFLAGS) $(DRV_INCLUDES) $(USER_LDFLAGS) -o $$@ \
	  apps/drivers/$(1)_main.c $(2) $(DRV_COMMON_SRCS) $(3)
$(OUT)/$(1).zxe: $(BUILD)/drv/$(1).uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py $$< $$@
$(OUT)/$(1).udrv/manifest: $(OUT)/$(1).zxe tools/udrv-pack.py
	$(PYTHON) tools/udrv-pack.py --name $(1) --version 1 \
	  $(OUT)/$(1).zxe $(OUT)/$(1).udrv
$(RAMFS)/bin/drivers/$(1).udrv/manifest: $(OUT)/$(1).udrv/manifest
	@mkdir -p $$(dir $$@)
	cp $$< $$@
$(RAMFS)/bin/drivers/$(1).udrv/executable: $(OUT)/$(1).udrv/manifest
	@mkdir -p $$(dir $$@)
	cp $(OUT)/$(1).udrv/executable $$@
RAMFS_FILES += $(RAMFS)/bin/drivers/$(1).udrv/manifest \
               $(RAMFS)/bin/drivers/$(1).udrv/executable
endef

# ---- initramfs -------------------------------------------------------
RAMFS := $(BUILD)/initramfs
RAMFS_FILES := $(RAMFS)/bin/init $(RAMFS)/bin/aqua $(RAMFS)/bin/bash \
               $(RAMFS)/bin/csh \
               $(RAMFS)/bin/display.udrv/manifest \
               $(RAMFS)/bin/display.udrv/executable \
               $(RAMFS)/bin/wayland $(RAMFS)/bin/wldemo \
               $(RAMFS)/bin/apps/welcome.zxe $(RAMFS)/bin/apps/calc.zxe \
               $(RAMFS)/bin/apps/install.zxe \
               $(RAMFS)/bin/apps/terminal.zxe \
               $(RAMFS)/bin/orchestrd \
               $(RAMFS)/boot/limine/BOOTX64.EFI \
               $(RAMFS)/boot/limine/limine-bios.sys \
               $(RAMFS)/boot/limine/limine-bios-hdd.bin \
               $(RAMFS)/boot/limine/ROOT.BTRFS \
               $(RAMFS)/etc/motd $(RAMFS)/etc/version $(RAMFS)/etc/os-release \
$(RAMFS)/etc/initrd-release $(RAMFS)/etc/issue $(RAMFS)/etc/issue.net \
$(RAMFS)/etc/hostname $(RAMFS)/etc/machine-id $(RAMFS)/etc/machine-info \
$(RAMFS)/etc/timezone $(RAMFS)/etc/localtime $(RAMFS)/etc/hostid \
$(RAMFS)/etc/vconsole.conf $(RAMFS)/etc/locale.conf $(RAMFS)/etc/shells \
$(RAMFS)/etc/passwd $(RAMFS)/etc/group $(RAMFS)/etc/shadow \
$(RAMFS)/etc/hosts $(RAMFS)/etc/nsswitch.conf $(RAMFS)/etc/resolv.conf \
$(RAMFS)/etc/fstab $(RAMFS)/etc/profile $(RAMFS)/etc/securetty \
$(RAMFS)/etc/csh.cshrc $(RAMFS)/etc/csh.login \
$(RAMFS)/usr/share/zoneinfo/UTC $(RAMFS)/usr/share/zoneinfo/Asia/Shanghai \
               $(RAMFS)/mnt $(RAMFS)/dev/null \
               $(RAMFS)/data/HELLO.TXT $(RAMFS)/data/HELLO.ZXE \
               $(RAMFS)/data/HELLO.ELF \
               $(RAMFS)/data/DOCS/INFO.TXT \
               $(RAMFS)/data/PING.ZXE $(RAMFS)/data/PONG.ZXE \
               $(RAMFS)/data/NET_TEST.ZXE $(RAMFS)/data/M5_TEST.ZXE \
               $(RAMFS)/data/WLSTOCK.ZXE $(RAMFS)/data/FORKEXEC.ZXE \
               $(RAMFS)/data/POSIX_TEST.ZXE

# One bundle per driver (rule 60).  The third argument is the Ada object set:
# PCI-using drivers link pci/pcie, ps2 links ps2/mouse, serial links serial.
$(eval $(call DRV_BUNDLE,serial,,$(DRV_BUILD)/ada/serial.o $(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,ps2,apps/drivers/keyboard.c,$(DRV_BUILD)/ada/ps2.o $(DRV_BUILD)/ada/mouse.o $(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,rtc,apps/drivers/rtc.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,ahci,apps/drivers/ahci_log.c,$(DRV_BUILD)/ada/ahci.o $(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,ide,,$(DRV_BUILD)/ada/ide.o $(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,nvme,apps/drivers/nvme.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,sdhci,apps/drivers/sdhci.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,usb_msc,apps/drivers/usb_log.c,$(DRV_BUILD)/ada/usb_msc.o $(DRV_BUILD)/ada/xhci.o $(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,virtio_scsi,apps/drivers/virtio_scsi.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,mpt_scsi,apps/drivers/mpt_scsi.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,e1000,apps/drivers/e1000.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,hda,apps/drivers/hda.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,ehci,apps/drivers/ehci.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,ohci,apps/drivers/ohci.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,i2c,apps/drivers/i2c_dw.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,spi,apps/drivers/spi_pch.c,$(DRV_PCI_ADA)))
$(eval $(call DRV_BUNDLE,acpi,apps/drivers/acpi_glue.c,$(DRV_BUILD)/ada/acpi.o $(DRV_PCI_ADA)))
# The thermal sensor needs the I2C controller driver; it cannot be a standalone
# one-driver bundle yet, so it is not shipped (rule 60).

# ZXE v1.1 userland dynamic linker.  The kernel loads it as the interpreter
# for every version-2 image; it is a normal ZXE with an entry and no imports.
LDZXE_SRCS := user/ld-zxe/ld.c user/ld-zxe/ld_resolve.S user/userlib.c
$(BUILD)/ld-zxe.uelf: $(LDZXE_SRCS) user/user.ld kernel/include/zxe_format.h
	@mkdir -p $(BUILD)
	$(CC) $(USER_CFLAGS) -Iuser -Ikernel/include $(USER_LDFLAGS) -o $@ \
	  $(LDZXE_SRCS)
$(OUT)/ld-zxe.zxe: $(BUILD)/ld-zxe.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py $< $@
$(RAMFS)/lib/ld-zxe.zxe: $(OUT)/ld-zxe.zxe
	@mkdir -p $(dir $@)
	cp $< $@
RAMFS_FILES += $(RAMFS)/lib/ld-zxe.zxe

# ZXE v1.1 smoke fixture: a version-2 program importing ztest_value from a
# version-2 shared library with a soname.
$(OUT)/ztestmain.zxe: $(BUILD)/ztestmain.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py --v11 $< $@
$(OUT)/libztest.zxe: tools/zxe-fixture-lib.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-fixture-lib.py $@ --v11
$(RAMFS)/lib/libztest.zxe: $(OUT)/libztest.zxe
	@mkdir -p $(dir $@)
	cp $< $@
$(RAMFS)/data/ZTEST11.ZXE: $(OUT)/ztestmain.zxe
	@mkdir -p $(dir $@)
	cp $< $@
RAMFS_FILES += $(RAMFS)/lib/libztest.zxe $(RAMFS)/data/ZTEST11.ZXE

# ZXE v1.1 dlopen library and its smoke test.
$(BUILD)/libzxe.uelf: user/lib/libzxe.c user/user.ld \
                      kernel/include/zxe_format.h
	@mkdir -p $(BUILD)
	$(CC) $(USER_CFLAGS) -Iuser -Ikernel/include $(USER_LDFLAGS) -o $@ \
	  user/lib/libzxe.c
$(OUT)/libzxe.zxe: $(BUILD)/libzxe.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py --v11 --shared $< $@
$(OUT)/zxe11_dl.zxe: $(BUILD)/zxe11_dl.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py --v11 $< $@
$(RAMFS)/lib/libzxe.zxe: $(OUT)/libzxe.zxe
	@mkdir -p $(dir $@)
	cp $< $@
$(RAMFS)/data/ZTESTDL.ZXE: $(OUT)/zxe11_dl.zxe
	@mkdir -p $(dir $@)
	cp $< $@
RAMFS_FILES += $(RAMFS)/lib/libzxe.zxe $(RAMFS)/data/ZTESTDL.ZXE

# zhaoxulib: the native userland runtime, a ZXE v1.1 shared library with a
# stable exported ABI and per-symbol minor versions.
ZLIB_SRCS := user/lib/zhaoxulib/zhaoxulib.c
ZLIB_HDRS := user/lib/zhaoxulib/zhaoxulib.h
$(BUILD)/libzhaoxu.uelf: $(ZLIB_SRCS) $(ZLIB_HDRS) user/user.ld
	@mkdir -p $(BUILD)
	$(CC) $(USER_CFLAGS) -Iuser/lib/zhaoxulib $(USER_LDFLAGS) -o $@ \
	  $(ZLIB_SRCS)
$(OUT)/libzhaoxu.zxe: $(BUILD)/libzhaoxu.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py --v11 --shared $< $@
$(RAMFS)/lib/libzhaoxu.zxe: $(OUT)/libzhaoxu.zxe
	@mkdir -p $(dir $@)
	cp $< $@
RAMFS_FILES += $(RAMFS)/lib/libzhaoxu.zxe

# Client that imports libzhaoxu.zxe through the ZXE v1.1 dynamic linker.
$(BUILD)/zhaoxulib_demo.uelf: user/zhaoxulib_demo.c user/userlib.c \
                              user/userlib.h $(ZLIB_HDRS) user/user.ld
	@mkdir -p $(BUILD)
	$(CC) $(USER_CFLAGS) -Iuser $(USER_LDFLAGS) -o $@ \
	  user/zhaoxulib_demo.c user/userlib.c
$(OUT)/zhaoxulib_demo.zxe: $(BUILD)/zhaoxulib_demo.uelf tools/zxe-pack.py
	@mkdir -p $(OUT)
	$(PYTHON) tools/zxe-pack.py --v11 $< $@
$(RAMFS)/data/ZHAOXULIB_DEMO.ZXE: $(OUT)/zhaoxulib_demo.zxe
	@mkdir -p $(dir $@)
	cp $< $@
RAMFS_FILES += $(RAMFS)/data/ZHAOXULIB_DEMO.ZXE

# OS_5P kext bundle (rule 50).  Rule 62 keeps extensions out of /boot, so
# bundles live under /lib/kext.  The self-test kext ships only in test builds;
# a production image autoloads whatever an administrator installs there.
ifeq ($(KEXT_BOOT_TEST),1)
$(RAMFS)/lib/kext/selftest.kext/payload: $(KEXT_SELFTEST_DIR)/payload
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/lib/kext/selftest.kext/manifest: kext/selftest/manifest
	@mkdir -p $(dir $@)
	cp $< $@

RAMFS_FILES += $(RAMFS)/lib/kext/selftest.kext/manifest \
               $(RAMFS)/lib/kext/selftest.kext/payload
endif

# PNG + text cursor theme.  The compositor loads this from
# /usr/share/cursors/Aqua at startup and falls back to the built-in arrow
# when the directory is absent.
CURSOR_THEME_FILES := $(wildcard initramfs/usr/share/cursors/Aqua/*)
RAMFS_FILES += $(patsubst initramfs/%,$(RAMFS)/%,$(CURSOR_THEME_FILES))

TERMINFO_FILES := $(wildcard initramfs/usr/share/terminfo/*/*)
RAMFS_FILES += $(patsubst initramfs/%,$(RAMFS)/%,$(TERMINFO_FILES))

ifeq ($(NLIBC_BOOT_TEST),1)
RAMFS_FILES += $(RAMFS)/data/NLIB_HELLO.ZXE $(RAMFS)/data/NCURSES_HELLO.ZXE
endif

ifeq ($(BRK_BOOT_TEST),1)
RAMFS_FILES += $(RAMFS)/data/BRK_TEST.ZXE
endif

ifeq ($(GBM_BOOT_TEST),1)
RAMFS_FILES += $(RAMFS)/data/GBM_TEST.ZXE
endif

ifeq ($(GLC_BOOT_TEST),1)
RAMFS_FILES += $(RAMFS)/data/HELLO_GLIBC
endif
$(RAMFS)/data/HELLO_GLIBC: $(OUT)/hello_glibc
	@mkdir -p $(dir $@)
	cp $< $@

ifeq ($(ABI_BOOT_TEST),1)
RAMFS_FILES += $(RAMFS)/data/ANON_TEST.ZXE $(RAMFS)/data/TLS_TEST.ZXE \
               $(RAMFS)/data/FUTEX_TEST.ZXE $(RAMFS)/data/SIGNAL_TEST.ZXE \
               $(RAMFS)/data/INFO_TEST.ZXE $(RAMFS)/data/ELF_TEST.BIN \
               $(RAMFS)/data/LINUX_ABI_TEST.ZXE \
               $(RAMFS)/data/LINUX_ABI2_TEST.ZXE \
               $(RAMFS)/data/CLONE_TEST.ZXE
endif

$(RAMFS)/usr/share/cursors/%: initramfs/usr/share/cursors/%
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/usr/share/terminfo/%: initramfs/usr/share/terminfo/%
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/usr/share/zoneinfo/%: initramfs/usr/share/zoneinfo/%
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/init: $(OUT)/init.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/aqua: $(OUT)/aqua.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/bash: $(OUT)/bash.elf
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/csh: $(OUT)/csh.elf
	@mkdir -p $(dir $@)
	cp $< $@

# toybox 0.8.12, the full untrimmed configuration (rule 39).  Its build needs
# clang/lld and the newlib install from tools/newlib.py, so the ISO only takes
# it when asked: make TOYBOX=1 iso.
ifeq ($(TOYBOX),1)
RAMFS_FILES += $(RAMFS)/bin/toybox
endif

TOYBOX_SOURCES := $(wildcard user/lib/posix/*.c) \
                  $(wildcard user/lib/posix/include/*.h) \
                  $(wildcard user/lib/posix/include/*/*.h) \
                  $(wildcard third_party/bsd-regex/*) \
                  third_party/bsd-regex-port/include/collate.h \
                  $(wildcard third_party/freebsd-libcrypt/*/*) \
                  $(wildcard third_party/freebsd-libcrypt-port/*/*) \
                  $(wildcard third_party/freebsd-libcrypt-port/include/sys/*)

$(OUT)/toybox.zxe: tools/toybox-build.sh $(TOYBOX_SOURCES)
	@test -d $(HOME)/toybox/src || { \
	  echo "toybox sources are missing at $(HOME)/toybox; unpack toybox 0.8.12 there"; \
	  exit 1; }
	sh tools/toybox-build.sh
	$(PYTHON) tools/zxe-pack.py $(HOME)/toybox/src/toybox $@

$(RAMFS)/bin/toybox: $(OUT)/toybox.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Rule 49: the Ring3 driver set is a .udrv bundle whose executable is a ZXE.
# The display service is a userland driver too (rule 49): it ships as a
# .udrv bundle, not as a bare ZXE file.  Rule 45 retired the Ring3 ext4
# service from the shipped image; btrfs is written by kernel/fs/btrfs_install.c.
DISPLAY_BUNDLE := $(OUT)/display.udrv
$(DISPLAY_BUNDLE)/manifest: $(OUT)/display.zxe tools/udrv-pack.py
	$(PYTHON) tools/udrv-pack.py --name display --version 1 \
	  $(OUT)/display.zxe $(DISPLAY_BUNDLE)

$(RAMFS)/bin/display.udrv/manifest: $(DISPLAY_BUNDLE)/manifest
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/display.udrv/executable: $(DISPLAY_BUNDLE)/manifest
	@mkdir -p $(dir $@)
	cp $(DISPLAY_BUNDLE)/executable $@

$(RAMFS)/bin/wayland: $(OUT)/wayland.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/wldemo: $(OUT)/wldemo.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/boot/limine/BOOTX64.EFI: third_party/limine/bin/BOOTX64.EFI
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/boot/limine/limine-bios.sys: third_party/limine/bin/limine-bios.sys
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/boot/limine/limine-bios-hdd.bin: $(BUILD)/limine-bios-hdd.bin
	@mkdir -p $(dir $@)
	cp $< $@

# Fedora 45's mkfs.btrfs produces the ZHAOXUROOT seed image; the tool packs
# its non-zero 4 KiB blocks and the installer grows the recorded device size.
BTRFS_HOST_FILES := $(wildcard tools/btrfs-host/*) \
                    $(wildcard tools/btrfs-host/include/*/*) \
                    third_party/fedora/45/btrfs-progs/btrfs-progs-v7.1.tar.xz
$(BUILD)/btrfs/root.blob: tools/btrfs-root.py $(BTRFS_HOST_FILES)
	@mkdir -p $(dir $@)
	$(PYTHON) tools/btrfs-root.py --out $@

$(RAMFS)/boot/limine/ROOT.BTRFS: $(BUILD)/btrfs/root.blob
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/apps/welcome.zxe: $(OUT)/welcome_client.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/apps/calc.zxe: $(OUT)/calc_client.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/apps/terminal.zxe: $(OUT)/terminal_client.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/orchestrd: $(OUT)/orchestrd.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/bin/apps/install.zxe: $(OUT)/install_client.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# /dev/null is a readable empty file until devfs grows real device nodes;
# shells only need the open to succeed to seat fds 0-2.
$(RAMFS)/dev/%: initramfs/dev/%
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/etc/%: initramfs/etc/%
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/mnt:
	@mkdir -p $@

# Embedded mirror of the FAT32 data volume: /mnt falls back to /data when
# no ZHAOXUDATA disk is present, so disk-less (ISO-only) boots still open
# the sample files. The CJK font is NOT mirrored here on purpose: OVMF
# refuses to boot a BOOTX64.EFI of that size; disk-less boots degrade to
# '?' glyphs until the installer milestone ships data inside the ISO.
$(RAMFS)/data/HELLO.TXT: initramfs/data/hello.txt
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/data/HELLO.ZXE: $(OUT)/hello.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/data/HELLO.ELF: $(BUILD)/hello.uelf
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/data/PING.ZXE: $(OUT)/ping.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/data/PONG.ZXE: $(OUT)/pong.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# M0 transport regression: socketpair, poll, memfd, mmap, SCM_RIGHTS.
$(RAMFS)/data/NET_TEST.ZXE: $(OUT)/net_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# M5 event loop regression: eventfd, timerfd, epoll.
$(RAMFS)/data/M5_TEST.ZXE: $(OUT)/m5_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# M5/M6 stock libwayland client regression.
$(RAMFS)/data/WLSTOCK.ZXE: $(OUT)/wlstock.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# POSIX fork/exec regression: fork a child, reap it, then exec HELLO.ZXE.
$(RAMFS)/data/FORKEXEC.ZXE: $(OUT)/forkexec.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# POSIX pipe/dup2 regression.
$(RAMFS)/data/POSIX_TEST.ZXE: $(OUT)/positest.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Program-break regression (SYS_BRK).
$(RAMFS)/data/BRK_TEST.ZXE: $(OUT)/brk_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Anonymous mapping regression (SYS_MMAP/SYS_MUNMAP/SYS_MPROTECT).
$(RAMFS)/data/ANON_TEST.ZXE: $(OUT)/anon_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Linux ABI regression (SYS_OPENAT..SYS_SETSID, 118-146).
$(RAMFS)/data/LINUX_ABI_TEST.ZXE: $(OUT)/linux_abi_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# GBM buffer regression.
$(RAMFS)/data/GBM_TEST.ZXE: $(OUT)/gbm_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Linux ABI second batch regression (SYS_STATX..SYS_RT_TGSIGQUEUEINFO).
$(RAMFS)/data/LINUX_ABI2_TEST.ZXE: $(OUT)/linux_abi2_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# clone() thread regression (SYS_CLONE/SYS_EXIT).
$(RAMFS)/data/CLONE_TEST.ZXE: $(OUT)/clone_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# TLS base regression (SYS_ARCH_PRCTL).
$(RAMFS)/data/TLS_TEST.ZXE: $(OUT)/tls_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Futex wait/wake regression (SYS_FUTEX).
$(RAMFS)/data/FUTEX_TEST.ZXE: $(OUT)/futex_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Signal delivery regression (SYS_RT_SIGACTION..SYS_KILL).
$(RAMFS)/data/SIGNAL_TEST.ZXE: $(OUT)/signal_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Task, clock and information syscalls (89-112).
$(RAMFS)/data/INFO_TEST.ZXE: $(OUT)/info_test.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# Static ELF startup regression (auxv, envp, brk).
$(RAMFS)/data/ELF_TEST.BIN: $(OUT)/elf_test.elf
	@mkdir -p $(dir $@)
	cp $< $@

# newlib smoke test (printf/malloc through libgloss + crt0).
$(RAMFS)/data/NLIB_HELLO.ZXE: $(OUT)/nlib_hello.zxe
	@mkdir -p $(dir $@)
	cp $< $@

# ncurses smoke test.
$(RAMFS)/data/NCURSES_HELLO.ZXE: $(OUT)/ncurses_hello.zxe
	@mkdir -p $(dir $@)
	cp $< $@

$(RAMFS)/data/DOCS/INFO.TXT: initramfs/data/info.txt
	@mkdir -p $(dir $@)
	cp $< $@

# Rule 48: the live root carries the FHS 3.0+ top-level layout, empty until a
# service populates a directory.
FHS_DIRS := $(RAMFS)/boot $(RAMFS)/dev $(RAMFS)/home $(RAMFS)/home/user \
            $(RAMFS)/lib \
            $(RAMFS)/lib64 $(RAMFS)/media $(RAMFS)/opt $(RAMFS)/proc \
            $(RAMFS)/root $(RAMFS)/run $(RAMFS)/sbin $(RAMFS)/srv \
            $(RAMFS)/sys $(RAMFS)/tmp $(RAMFS)/var \
            $(RAMFS)/usr/bin $(RAMFS)/usr/sbin $(RAMFS)/usr/lib \
            $(RAMFS)/usr/lib64 $(RAMFS)/usr/share $(RAMFS)/usr/include \
            $(RAMFS)/usr/local \
            $(RAMFS)/var/log $(RAMFS)/var/cache $(RAMFS)/var/spool \
            $(RAMFS)/var/tmp
$(FHS_DIRS):
	@mkdir -p $@

$(OUT)/initramfs.tar: $(RAMFS_FILES) $(FHS_DIRS) $(KEXT_STAMP)
	@mkdir -p $(OUT)
	# Drop the retired shell and the pre-bundle driver copy from trees
	# produced before they were replaced, and a stale kext bundle left by a
	# previous KEXT_BOOT_TEST=1 build.
	@rm -rf $(RAMFS)/bin/8sh $(RAMFS)/bin/drivers.udrv \
	  $(RAMFS)/bin/ext4fs $(RAMFS)/bin/ext4fs.udrv $(RAMFS)/bin/display \
	  $(if $(filter 1,$(KEXT_BOOT_TEST)),,$(RAMFS)/lib/kext)
	$(TAR) $(TAR_FORMAT) $(TAR_OWNER) -cf $@ -C $(RAMFS) .

# The BIOS stage 2 stages the whole kernel below the EBDA (448 KiB), and the
# uncompressed initramfs is the largest file-backed part of kernel.elf.
# Embed a zlib stream with an explicit uncompressed size; the kernel inflates
# it before mounting rootfs.  The ISO still ships the raw tar as initrd.img.
INITRAMFS_Z := $(OUT)/initramfs.z

$(INITRAMFS_Z): $(OUT)/initramfs.tar tools/initramfs-compress.py
	$(PYTHON) tools/initramfs-compress.py $< $@

$(BUILD)/initramfs.o: $(INITRAMFS_Z)
	$(OBJCOPY) -I binary -O elf64-x86-64 -B i386:x86-64 \
	  --rename-section .data=.initramfs,alloc,load,readonly,data,contents \
	  --redefine-sym _binary_out_initramfs_z_start=initramfs_start \
	  --redefine-sym _binary_out_initramfs_z_end=initramfs_end \
	  --redefine-sym _binary_out_initramfs_z_size=initramfs_size \
	  $< $@

# ---- FAT32 data volume ----------------------------------------------
DATA_IMG := $(OUT)/data.img

$(DATA_IMG): $(OUT)/hello.zxe $(OUT)/ft_test.zxe $(OUT)/gl_test.zxe $(OUT)/vk_test.zxe $(BUILD)/hello.uelf initramfs/data/hello.txt initramfs/data/info.txt $(FONT_FILES)
	@mkdir -p $(OUT)
	dd if=/dev/zero of=$@ bs=1M count=64 2>/dev/null
	$(MKFS_VFAT) -F 32 -n ZHAOXUDATA $@ >/dev/null
	MTOOLS_SKIP_CHECK=1 $(MMD) -i $@ ::/DOCS
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ initramfs/data/hello.txt ::/HELLO.TXT
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ $(OUT)/hello.zxe ::/HELLO.ZXE
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ $(BUILD)/hello.uelf ::/HELLO.ELF
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ initramfs/data/MiSans-Regular.ttf ::/
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ initramfs/data/MiSansLatinVF.ttf ::/
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ initramfs/data/Inter-Regular.otf ::/
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ $(OUT)/ft_test.zxe ::/FT_TEST.ZXE
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ $(OUT)/gl_test.zxe ::/GL_TEST.ZXE
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ $(OUT)/vk_test.zxe ::/VK_TEST.ZXE
	MTOOLS_SKIP_CHECK=1 $(MCOPY) -o -i $@ initramfs/data/info.txt ::/DOCS/INFO.TXT

# The installer warns when the build is headless: the kernel it copies to the
# target would then boot without Aqua Desktop Environment and without a
# command line.  The flag only lives in -DHEADLESS, so this object follows
# $(HEADLESS_HEADER).
$(BUILD)/kernel/fs/install.o: kernel/fs/install.c $(HEADLESS_HEADER)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -DHEADLESS=$(HEADLESS) -c $< -o $@

# stb_truetype needs scalar float math (SSE2); the rest of the kernel is
# built -mgeneral-regs-only. cpu_init() clears CR0.EM/TS and sets
# CR4.OSFXSR/OSXMMEXCPT before the font engine runs.
FONT_CFLAGS := $(filter-out -mgeneral-regs-only -mno-sse -mno-sse2 \
                 -mno-mmx -mno-avx,$(CFLAGS)) \
               -msse2 -mno-avx -fno-math-errno

$(BUILD)/kernel/font/ttf.o: kernel/font/ttf.c
	@mkdir -p $(dir $@)
	$(CC) $(FONT_CFLAGS) -c $< -o $@

$(BUILD)/kernel/font/stbtt.o: kernel/font/stbtt.c
	@mkdir -p $(dir $@)
	$(CC) $(FONT_CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(CROSS) -m64 -c $< -o $@

$(BUILD)/%.o: %.adb
	@mkdir -p $(dir $@)
	$(ADA) $(ADAFLAGS) -o $@ $<

$(OUT)/kernel.elf: $(OBJS) kernel/linker.ld
	@mkdir -p $(OUT)
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

# Host-side Limine deployment tool (bios-install for ISO images/disk images).
$(BUILD)/limine-host: third_party/limine/limine.c
	@mkdir -p $(BUILD)
	$(HOST_CC) -O2 -std=c99 -D_FILE_OFFSET_BITS=64 -o $@ $<
HOST_CC ?= cc

# Raw Limine BIOS disk image embedded in limine-bios-hdd.h; the installer
# writes its boot sector and stage 2 when creating a BIOS-bootable disk.
$(BUILD)/limine-bios-hdd.bin: third_party/limine/limine-bios-hdd.h \
                              tools/limine-bios-hdd.py
	@mkdir -p $(BUILD)
	$(PYTHON) tools/limine-bios-hdd.py $< $@

clean:
	rm -rf $(BUILD) $(OUT)/kernel.elf $(OUT)/kernel.bin \
	       $(OUT)/init.zxe $(OUT)/hello.zxe $(OUT)/aqua.zxe \
	       $(OUT)/bash.elf $(OUT)/csh.elf $(OUT)/initramfs.tar $(OUT)/initramfs.z \
	       $(OUT)/data.img $(OUT)/efi.img $(OUT)/zhaoxu-os_x64_*_ld.iso \
	       $(OUT)/*.patched $(OUT)/target.img

ifeq ($(ZOS_HOST),macos)
  OVMF_CODE ?= $(firstword $(wildcard /opt/homebrew/share/qemu/edk2-x86_64-code.fd /usr/local/share/qemu/edk2-x86_64-code.fd))
  OVMF_VARS ?= $(firstword $(wildcard /opt/homebrew/share/qemu/edk2-i386-vars.fd /usr/local/share/qemu/edk2-i386-vars.fd))
else ifeq ($(ZOS_HOST),windows)
  OVMF_CODE ?= $(firstword $(wildcard /mingw64/share/qemu/edk2-x86_64-code.fd /mingw64/share/edk2-ovmf/x64/OVMF_CODE.fd /mingw64/share/edk2-ovmf/OVMF_CODE.fd))
  OVMF_VARS ?= $(firstword $(wildcard /mingw64/share/qemu/edk2-i386-vars.fd /mingw64/share/edk2-ovmf/x64/OVMF_VARS.fd /mingw64/share/edk2-ovmf/OVMF_VARS.fd))
else
  OVMF_CODE ?= $(firstword $(wildcard /usr/share/OVMF/OVMF_CODE_4M.fd /usr/share/OVMF/OVMF_CODE.fd /usr/share/edk2/ovmf/OVMF_CODE.fd))
  OVMF_VARS ?= $(firstword $(wildcard /usr/share/OVMF/OVMF_VARS_4M.fd /usr/share/OVMF/OVMF_VARS.fd /usr/share/edk2/ovmf/OVMF_VARS.fd))
endif
QEMU_MACHINE ?= q35
# The PMM manages the full memory map up to 64 GiB (verified at 8 GiB);
# 2 GiB is a realistic default instead of the old 512 MiB toy size.
QEMU_MEM ?= 2048M
QEMU_SMP ?= 4
QEMU_DISPLAY ?= -display none
QEMU_MONITOR ?= none

# Installer plumbing: out/efi.img is the El Torito ESP holding only the UEFI
# loader; out/target.img is the blank disk the graphical installer formats.
TARGET_IMG := $(OUT)/target.img
EFI_IMG := $(OUT)/efi.img

$(TARGET_IMG):
	@mkdir -p $(OUT)
	dd if=/dev/zero of=$@ bs=1M count=256 2>/dev/null

# ISO-only testing (rule 27): the CD carries loader, kernel and assets, so no
# data disk is attached.  run-install adds one blank target for the installer.
run: run-iso

# ---- UEFI ISO --------------------------------------------------------
# Rule 11: ISO files are named zhaoxu-os_x64_{version}_{build-date}_ld.iso.
# version.cfg is the single source; version.h holds the synced macros.  Read
# all five values with one Python call so the ISO metadata matches the build.
VERSION_FIELDS := $(shell $(PYTHON) -c 'import re;q=chr(34);h=open("kernel/include/version.h").read();print(" ".join(re.search("ZHAOXU_"+k+"[ \\t]+"+q+"([^"+q+"]+)"+q,h).group(1) for k in ("VERSION","CODENAME","KERNEL","KERNEL_VERSION","BUILD")))')
ZHAOXU_VERSION := $(word 1,$(VERSION_FIELDS))
ZHAOXU_CODENAME := $(word 2,$(VERSION_FIELDS))
ZHAOXU_KERNEL := $(word 3,$(VERSION_FIELDS))
ZHAOXU_KERNEL_VERSION := $(word 4,$(VERSION_FIELDS))
ZHAOXU_BUILD := $(word 5,$(VERSION_FIELDS))
ISO := $(OUT)/zhaoxu-os_x64_$(ZHAOXU_VERSION)_$(ZHAOXU_BUILD)_ld.iso
ISO_ROOT := $(BUILD)/iso
LIMINE_DIR := third_party/limine
LIMINE_BINS := $(LIMINE_DIR)/bin/limine-bios.sys \
               $(LIMINE_DIR)/bin/limine-bios-cd.bin \
               $(LIMINE_DIR)/bin/limine-uefi-cd.bin \
               $(LIMINE_DIR)/bin/BOOTX64.EFI
LIMINE_CONF := boot/limine.conf

# The shipped ISO is a setup disc: its entry passes "install".  Boot-time
# tests override the staged cmdline with make ISO_CMDLINE= and get the normal
# kernel path instead.  The stamp forces the ISO to rebuild for each value.
ISO_CMDLINE ?= install
ISO_CMDLINE_STAMP := $(BUILD)/iso-cmdline-$(if $(ISO_CMDLINE),$(ISO_CMDLINE),empty).stamp
$(ISO_CMDLINE_STAMP):
	@mkdir -p $(BUILD)
	@rm -f $(BUILD)/iso-cmdline-*.stamp
	@touch $@

# Rule 8/31: Limine is the only boot manager.  The hybrid ISO uses Limine's
# BIOS and UEFI El Torito images; the kernel is loaded through the Limine boot
# protocol, with the flat image and desktop assets as Limine modules.
$(ISO): $(OUT)/kernel.elf $(OUT)/initramfs.tar \
        $(FONT_FILES) $(WALLPAPER_RAW) $(LIMINE_BINS) $(LIMINE_CONF) \
        $(BUILD)/limine-host tools/iso-manifest.py $(ISO_CMDLINE_STAMP)
	@rm -rf $(ISO_ROOT)
	@mkdir -p $(ISO_ROOT)/casper
	@mkdir -p $(ISO_ROOT)/boot/limine $(ISO_ROOT)/EFI/BOOT
	@mkdir -p $(ISO_ROOT)/dists/jammy/main $(ISO_ROOT)/dists/jammy/restricted \
	          $(ISO_ROOT)/dists/jammy/universe $(ISO_ROOT)/dists/jammy/multiverse
	@mkdir -p $(ISO_ROOT)/pool/main $(ISO_ROOT)/pool/restricted \
	          $(ISO_ROOT)/pool/universe $(ISO_ROOT)/pool/multiverse
	@mkdir -p $(ISO_ROOT)/amd64 $(ISO_ROOT)/preseed $(ISO_ROOT)/.disk
	cp $(LIMINE_DIR)/bin/limine-bios.sys $(ISO_ROOT)/boot/limine/
	cp $(LIMINE_DIR)/bin/limine-bios-cd.bin $(ISO_ROOT)/boot/limine/
	cp $(LIMINE_DIR)/bin/limine-uefi-cd.bin $(ISO_ROOT)/boot/limine/
	cp $(LIMINE_DIR)/bin/BOOTX64.EFI $(ISO_ROOT)/EFI/BOOT/BOOTX64.EFI
	cp $(LIMINE_CONF) $(ISO_ROOT)/boot/limine/limine.conf
	cp $(LIMINE_CONF) $(ISO_ROOT)/EFI/BOOT/limine.conf
	@if [ -z "$(ISO_CMDLINE)" ]; then \
	  sed -i '/^    cmdline: install/d' $(ISO_ROOT)/boot/limine/limine.conf \
	    $(ISO_ROOT)/EFI/BOOT/limine.conf; \
	elif [ "$(ISO_CMDLINE)" != "install" ]; then \
	  sed -i 's|^    cmdline: install.*|    cmdline: $(ISO_CMDLINE)|' \
	    $(ISO_ROOT)/boot/limine/limine.conf $(ISO_ROOT)/EFI/BOOT/limine.conf; \
	fi
	cp $(OUT)/kernel.elf $(ISO_ROOT)/boot/limine/kernel.elf
	cp $(OUT)/kernel.elf $(ISO_ROOT)/casper/kernel.elf
	cp $(OUT)/initramfs.tar $(ISO_ROOT)/casper/initrd.img
	# Rules 60/61: a udrv is never renamed to .kext.  The Ring3 driver
	# driver bundles are /bin/drivers/<name>.udrv inside the initramfs;
	# casper/vga10h.kext
	# is reserved for a real single-driver OS_5P kext and is not shipped
	# until that kext exists.
	cp initramfs/data/MiSans-Regular.ttf $(ISO_ROOT)/boot/limine/MiSans.ttf
	cp $(WALLPAPER_RAW) $(ISO_ROOT)/boot/limine/WALL.RGB
	$(MKSQUASHFS) $(BUILD)/initramfs $(ISO_ROOT)/casper/filesystem.squashfs \
	  -noappend -comp gzip -no-progress >/dev/null
	$(PYTHON) tools/iso-manifest.py $(ISO_ROOT) $(ZHAOXU_VERSION) \
	  $(ZHAOXU_CODENAME) $(ZHAOXU_KERNEL) $(ZHAOXU_KERNEL_VERSION) \
	  $(ZHAOXU_BUILD)
	$(XORRISO) -as mkisofs -o $@ -V ZHAOXU_OS -J -R \
	  -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 \
	  -boot-info-table --efi-boot boot/limine/limine-uefi-cd.bin \
	  -efi-boot-part --efi-boot-image --protective-msdos-label $(ISO_ROOT)
	$(BUILD)/limine-host bios-install $@

iso: $(ISO)

# Combined OS_5P image: the FreeBSD personality object set is built inside the
# FreeBSD 15.1 VM (tools/freebsd-vm.py), linked with the current core objects
# by tools/freebsd-link.sh, and pulled back as out/os5p.elf
# (tools/freebsd-recv.py).  The personality entry (port.c) is then really
# linked: the BSD side registers block/display clients with IO/287, IO/287
# matches the PCI nodes, and the image boots the Aqua desktop.  The default
# image parks the personality after the bridge; bsd=full continues into
# mi_startup (the FreeBSD VM machine port is the remaining gate there).
os5p-iso:
	@test -f $(OUT)/os5p.elf || { \
	  echo "missing $(OUT)/os5p.elf"; \
	  echo "build it in the FreeBSD VM: tools/freebsd-vm.py --link,"; \
	  echo "then pull it back with tools/freebsd-recv.py"; exit 1; }
	@cp $(OUT)/os5p.elf $(OUT)/kernel.elf
	@rm -f $(ISO)
	@$(MAKE) -o $(OUT)/kernel.elf iso ISO_CMDLINE=

os5p-full-iso:
	@test -f $(OUT)/os5p.elf || { \
	  echo "missing $(OUT)/os5p.elf"; exit 1; }
	@cp $(OUT)/os5p.elf $(OUT)/kernel.elf
	@rm -f $(ISO)
	@$(MAKE) -o $(OUT)/kernel.elf iso ISO_CMDLINE=bsd=full

# Assemble the native SDK (headers, libzhaoxulib, ZXE packer/checker,
# examples, and the glibc sysroot when it has been built).
sdk: $(OUT)/libzhaoxu.zxe $(OUT)/libzxe.zxe $(OUT)/ld-zxe.zxe
	$(PYTHON) tools/sdk.py

# Regenerate docs/PROJECT_TREE.md from the tree on disk.
tree-doc:
	$(PYTHON) tools/tree-doc.py

# Document the on-disk layout of one installed image (default: the debug
# disk).  IMG=out/other.img selects a different one, read-only.
disk-doc:
	$(PYTHON) tools/disk-doc.py $(if $(IMG),$(IMG),$(OUT)/target.img)

# The CD lives on ide.0; run-install adds one blank target on ide.1.
QEMU_CD := -drive if=none,id=zcd,format=raw,media=cdrom,readonly=on,file=$(ISO) \
           -device ide-cd,drive=zcd,bus=ide.0
QEMU_TARGET_DISK := \
	-drive if=none,id=zdst,format=raw,file=$(TARGET_IMG) \
	-device ide-hd,drive=zdst,bus=ide.1

run-iso: $(ISO)
	@test -n "$(OVMF_CODE)" -a -n "$(OVMF_VARS)" || \
	  { echo "OVMF not found; set OVMF_CODE/OVMF_VARS or run: python3 tools/build.py --check"; exit 1; }
	cp $(OVMF_VARS) $(OUT)/OVMF_VARS.fd
	$(QEMU) -M $(QEMU_MACHINE) -m $(QEMU_MEM) -smp $(QEMU_SMP) \
	  -drive if=pflash,format=raw,unit=0,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,unit=1,file=$(OUT)/OVMF_VARS.fd \
	  $(QEMU_CD) -boot order=d \
	  -net none -serial stdio -monitor $(QEMU_MONITOR) $(QEMU_DISPLAY) -no-reboot

# Installer test: the same CD plus one blank target disk.
run-install: $(ISO) $(TARGET_IMG)
	@test -n "$(OVMF_CODE)" -a -n "$(OVMF_VARS)" || \
	  { echo "OVMF not found; set OVMF_CODE/OVMF_VARS or run: python3 tools/build.py --check"; exit 1; }
	cp $(OVMF_VARS) $(OUT)/OVMF_VARS.fd
	$(QEMU) -M $(QEMU_MACHINE) -m $(QEMU_MEM) -smp $(QEMU_SMP) \
	  -drive if=pflash,format=raw,unit=0,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,unit=1,file=$(OUT)/OVMF_VARS.fd \
	  $(QEMU_CD) $(QEMU_TARGET_DISK) -boot order=d \
	  -net none -serial stdio -monitor $(QEMU_MONITOR) $(QEMU_DISPLAY) -no-reboot

# Feature debugging boots one installed disk image, never the read-only ISO.
# out/target.img is the single debug image: install once with run-install,
# then boot it directly here.  Do not create a second disk image per test.
run-disk:
	@test -f $(TARGET_IMG) || \
	  { echo "no $(TARGET_IMG): run 'make run-install' once to install"; exit 1; }
	@test -n "$(OVMF_CODE)" -a -n "$(OVMF_VARS)" || \
	  { echo "OVMF not found; set OVMF_CODE/OVMF_VARS or run: python3 tools/build.py --check"; exit 1; }
	cp $(OVMF_VARS) $(OUT)/OVMF_VARS.fd
	$(QEMU) -M $(QEMU_MACHINE) -m $(QEMU_MEM) -smp $(QEMU_SMP) \
	  -drive if=pflash,format=raw,unit=0,readonly=on,file=$(OVMF_CODE) \
	  -drive if=pflash,format=raw,unit=1,file=$(OUT)/OVMF_VARS.fd \
	  $(QEMU_TARGET_DISK) -boot order=c \
	  -net none -serial stdio -monitor $(QEMU_MONITOR) $(QEMU_DISPLAY) -no-reboot

# Legacy BIOS: SeaBIOS boots the El Torito image (ZhaoxuBootloader stage 1).
run-bios: $(ISO)
	$(QEMU) -M $(QEMU_MACHINE) -m $(QEMU_MEM) -smp $(QEMU_SMP) \
	  $(QEMU_CD) -boot order=d \
	  -net none -serial stdio -monitor $(QEMU_MONITOR) $(QEMU_DISPLAY) -no-reboot

run-install-bios: $(ISO) $(TARGET_IMG)
	$(QEMU) -M $(QEMU_MACHINE) -m $(QEMU_MEM) -smp $(QEMU_SMP) \
	  $(QEMU_CD) $(QEMU_TARGET_DISK) -boot order=d \
	  -net none -serial stdio -monitor $(QEMU_MONITOR) $(QEMU_DISPLAY) -no-reboot

-include $(DEPS)
-include $(ADE_DEPS)
