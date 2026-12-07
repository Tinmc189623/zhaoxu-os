# Mesa port status

Mesa 25.3.6 is the intended OpenGL implementation for stock GL/Mesa
applications.  It is **not built into the image yet**: Mesa needs a working C
library, and the glibc 2.44 port is still incomplete.  This note records the
concrete state so the next session does not repeat the discovery.

## Source and integrity

- Tarball: `https://archive.mesa3d.org/mesa-25.3.6.tar.xz` (41 MiB, release
  date 2026-02-20).  The directory publishes a GPG signature
  (`mesa-25.3.6.tar.xz.sig`), not a checksum file.
- Always run `xz -t mesa-25.3.6.tar.xz` and record `sha256sum` after a
  complete download; a resumed/truncated fetch still looks like a file but
  fails `xz -t` ("Unexpected end of input"), which happened during this
  session.

## Toolchain already present (WSL2)

- `~/gcc-build/install/bin/x86_64-zhaoxu-gcc` (GCC 16.2.1, bare target; its
  sysroot has no `libc.a`/`crt1.o` yet).
- `~/binutils-build`, `~/glibc-build` (configured, no `libc.a`),
  `~/newlib/install/x86_64-elf` (used by toybox, not Mesa).
- `~/mesa-venv` provides Meson 1.12.1 and Ninja for the eventual build.

## Why Mesa cannot configure today

Meson's compiler sanity check compiles and links a C program.  The
`x86_64-zhaoxu` GCC has no C library in its sysroot, and
`tools/glibc.py` does not produce `libc.a`.  Pointing Mesa at newlib is not a
port: Mesa uses pthreads, `dlopen`, `mmap`, `getenv`, wchar/locale and
`clock_gettime(CLOCK_MONOTONIC)`; newlib lacks the pthread surface.

Once `~/glibc-build/install/usr/lib/libc.a` exists, Mesa can be configured
with a cross file that sets `c = x86_64-zhaoxu-gcc`, `cpp`, `strip`,
`ar`/`ranlib`, `pkg-config` disabled, and:

```
-Dgallium-drivers=softpipe
-Dvulkan-drivers=
-Dplatforms=
-Dglx=disabled -Degl=disabled -Dgles1=disabled -Dgles2=disabled
-Dllvm=disabled -Dosmesa=true
```

The software OpenGL that ships today is `user/lib/opengl` (`GL_BOOT_TEST=1`);
it is not Mesa.

## glibc 2.44 progress (2026-12-03)

**`libc.a` now builds** (26.5 MiB, in `~/glibc-build/build/libc.a`, with
`crt1.o`, `crti.o`, `crtn.o`, `libm.a` and `libpthread.a`). Two environment
workarounds were required and are outside the repo:

- The cross binutils 2.47 assembler rejects `cmpq $(16 / 1), %rdx` and an
  outer parenthesis around a memory operand, which breaks glibc's x86_64
  string routines. Replacing
  `~/binutils-build/install/bin/x86_64-zhaoxu-as` with a wrapper that execs
  `/usr/bin/as` (GNU as 2.46) lets the whole tree assemble.
- The Fedora SRPM's `intl/plural.c` is empty, so a real bison is needed. This
  session built Bison 3.8.2 into `~/bison-build/install` and put it first on
  `PATH` for the make run.

The port now also carries the sysdeps `Makefile` (builds `not_cancel` and
`setvmaname`), Linux `dl-sysdep.c`/`dl-sysdep.h`/`dl-parse_auxv.h`,
`bits/in.h`, `bits/param.h`, `bits/types/__sigset_t.h`,
`bits/types/siginfo_t.h`, `sigsetops.h`, `timer_routines.c`,
`readonly-area-fallback.c`, `syscall_cancel.c` and the rt timer overrides.
Headers install into a sysroot with
`make install-headers DESTDIR=$HOME/glibc-build/sysroot`.

**Remaining before a runnable glibc program:**

1. Linking a static test program still fails on missing hidden symbols:
   `__gettid`, `__gettext_free_exp`, `__gettextparse`,
   `_dl_tunable_set_hwcaps`, `__rseq_offset`, `_rseq_size` (missing
   sysdeps objects) and on `R_X86_64_32S` relocations when linked at the
   Zhaoxu 1 TiB user base. The static libc is non-PIC; either it must be
   rebuilt with PIC/static-PIE, or the kernel needs a safe low-address user
   load window that does not alias the 0-64 GiB identity map.
2. The auxiliary programs (`pwd`, `zic`, `zdump`, `iconvconfig`,
   `iconv_prog`, `locale`) still fail to link; `libc.a` itself is complete.
3. NPTL runtime validation (TLS, SIGSETXID, clone/fork) after the link.

`tools/glibc.py` now compiles through a wrapper that appends `-fPIC` after
glibc's own `-fno-pie`, because a non-PIC static libc cannot link at the
Zhaoxu 1 TiB user base (`R_X86_64_32S` truncation).  A clean PIC rebuild
gets through `csu`, `string`, `signal` and `nptl`, then stops in `elf` at
`sysdeps/x86_64/dl-procruntime.c` / `dl-procinfo.c` ("expected ';' before
'unsigned'") — more x86 sysdeps/configure pieces are missing for a fully
clean build.  The earlier non-PIC `libc.a` remains staged in
`~/glibc-build/sysroot/usr/lib` and in the SDK archive.

The full build command used this session:

```
PATH=$HOME/bison-build/install/bin:/usr/bin:/bin \
  make -C $HOME/glibc-build/build -j8
```

**Port pieces added to `third_party/glibc-port`:**

- NPTL futex backend over `SYS_FUTEX` (92): the generic
  `sysdeps/nptl/lowlevellock-futex.h` is used with the port's `bits/syscall.h`
  mapping; the `clockid_t`/`CLOCK_*` gap was fixed by a port
  `futex-internal.h`/`lowlevellock-futex.h` that include `<time.h>` and
  `<atomic.h>`.
- Time64 selection: `__ASSUME_TIME64_SYSCALLS=1` plus `*_time64` aliases in
  `bits/syscall.h`.
- `internal-signals.h` (SIGCANCEL/SIGSETXID/SI_TKILL), `internal-sigset.h`,
  `getrandom-internal.h` (vDSO state hooks as no-ops), `getrandom.c`
  (one-syscall wrapper).
- Linux-compatible `bits/` pieces: `fcntl.h` (AT_*), `ioctls.h`, `mman.h`,
  `sched.h`, `posix_opt.h`, `siginfo-arch.h`, `local_lim.h` (OPEN_MAX).
- Source overrides: `fstat.c`/`fstat64.c`/`fstatat.c`/`fstatat64.c`,
  `lstat.c`/`lstat64.c`, `stat.c`/`stat64.c`, `mknodat.c`, `opendir.c`,
  `sigwait.c`, `getpagesize.c`, `getcwd.c`, `arc4random.c`,
  `strerror_l.c`, `internaltypes.h`, `readonly-area-fallback.c`,
  `syscall_cancel.c`, `sys/reg.h`, `linux/prctl.h`, `linux/types.h`,
  `gnu/lib-names.h`, `sigaltstack-offsets.h`.

**Remaining build blockers:**

1. The x86_64 string assembly (`memmove-vec-unaligned-erms.S`,
   `memcmp-sse2.S`, `wmemcmp`) is rejected by this toolchain's `gas` with
   "unbalanced parenthesis in operand 1". The macros expand to an outer
   parenthesis around a whole memory operand (e.g.
   `prefetcht0 ((128)(%rsi))`, `cmpq $( / ), %rdx`). Repro outside the build
   shows `prefetcht0 (128)(%rsi)` and `prefetcht0 128(%rsi)` assemble, but
   the double-parenthesized form does not. A full fix is either a toolchain
   assembler fix or porting those string routines to C; it is the current
   hard gate.
2. `intl/plural.c`: the build tries to regenerate the shipped parser with
   `bison`, which is not installed. Touching the shipped `plural.c` is not
   enough because the rule targets `build/intl/plural.c`; a real bison (or a
   build patch that copies the shipped file) is needed.
3. After `libc.a`, NPTL still needs runtime validation: TLS setup, the
   `SIGSETXID` broadcast, stack/guard handling and the `fork`/`clone`
   semantics against Zhaoxu's syscall ABI.

## glibc 2.44 blockers found earlier (2026-12-03)

`python3 tools/glibc.py` configures successfully and then fails while
building the shared `libc.a`.  The port files in
`third_party/glibc-port/sysdeps/unix/sysv/zhaoxu/` fix some of them already:

- Added `internal-signals.h`: Zhaoxu reserves RT signals 32/33 for
  `SIGCANCEL`/`SIGSETXID`; without it `nptl/nptl_setxid.c` does not compile.
- Renamed the `sys/stat.h` overlay guard (`ZHAOXU_POSIX_SYS_STAT_OVERLAY_H`)
  so the `port-include` copy and the repo copy no longer suppress each
  other's `#include_next <sys/stat.h>` (toybox build fix).

Still failing (each is a missing sysdeps/header piece):

- `io/fstat.c`: `AT_EMPTY_PATH` — needs a port `bits/fcntl.h`/GNU constants.
- `socket/sockatmark.c`: `SIOCATMARK`; `sysdeps/unix/ifreq.c`: `SIOCGIFCONF`
  — needs `bits/ioctls.h` with the socket ioctls.
- `nptl/nptl_setxid.c`: `SI_TKILL` — needs `bits/siginfo-arch.h`.
- `misc/fd_to_filename.c`: generic `arch-fd_to_filename.h` refuses to
  compile — needs a port header with `FD_TO_FILENAME_PREFIX`.
- `dirent/opendir.c`: the generic two-argument `__opendirat` conflicts with
  the four-argument declaration in `include/dirent.h` — needs the Linux-style
  `opendir.c`.
- `nptl/lowlevellock.c`: `futex-internal.h` loses `clockid_t` and the
  low-level futex implementation is Linux-specific — NPTL needs a Zhaoxu
  `futex-internal.h` over `SYS_FUTEX` (92), which the kernel already provides.
- `sysdeps/posix/sigwait.c`: `do_sigitid` is expected from the Linux
  implementation — needs a port `sigwait.c`.

The hard part is NPTL: its futex internals are OS-specific.  The kernel
already supplies `clone` (147), `futex` (92), `rt_sig*` (93-97) and
`set_robust_list` (100), so a Zhaoxu futex backend is feasible, but it is a
dedicated porting project rather than a header fix.

## open-vm-tools

open-vm-tools is not started: it is a glibc userland project and cannot be
compiled before `libc.a` links.  Its configure also requires GLib (and
therefore `pkg-config`, threads, iconv and a working dynamic loader),
libdnet, libmspack, libxml2 and OpenSSL; on a bare ZXE system those are
further ports.  The VMware backdoor itself (IN/OUT on port `0x5658`) is
independent of open-vm-tools and could be a native `udrv` later, but rule 42
forbids presenting such a driver as open-vm-tools.
