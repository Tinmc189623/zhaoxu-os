# Zhaoxu OS SDK

`make sdk` in `src/` stages `out/zhaoxu-sdk-<os_version>/` and packages it as
`out/zhaoxu-sdk-<os_version>.tar.xz`.  The SDK is assembled by
`tools/sdk.py` from build outputs; it never contains generated objects from
an unrelated version.

## Layout

```
zhaoxu-sdk-<version>/
├── Makefile                 # example build rules (hello -> ZXE)
├── README.md
├── include/
│   ├── userlib.h            # int 0x80 userland ABI
│   ├── zhaoxulib.h          # native runtime library API
│   ├── zxe_format.h         # ZXE v1/v1.1 on-disk layout
│   ├── ade_protocol.h       # Aqua desktop protocol
│   ├── ade_client.h
│   └── zaf_gfx.h
├── lib/
│   ├── libzhaoxu.zxe        # zhaoxulib, ZXE v1.1 shared
│   ├── libzxe.zxe           # dlopen/dlsym runtime
│   └── ld-zxe.zxe           # ZXE v1.1 dynamic linker
├── examples/
│   ├── hello.c
│   ├── zhaoxulib_demo.c
│   └── user.ld              # ZXE PIE linker script
├── bin/
│   ├── zxe-pack.py
│   └── zxe-check.py
└── glibc/                   # present after tools/glibc.py builds libc.a
    ├── include/             # glibc 2.44 public headers
    └── lib/                 # libc.a, libm.a, crt1.o, crti.o, crtn.o
```

## Two program models

1. **ZXE v1.1 (native).**  Programs are PIE ELF images packed with
   `tools/zxe-pack.py --v11`.  Dependencies are named by soname and resolved
   by the kernel plus `ld-zxe.zxe`; imported functions are bound through
   per-slot lazy stubs.  `libzhaoxu.zxe` is the shared runtime: it exports 13
   versioned functions (`zxlib_version`, `zxlib_write`, `zxlib_map`, …) and
   carries soname, interp and per-symbol minor-version tables.
2. **glibc static.**  Once `tools/glibc.py` has produced `libc.a`, the
   `glibc/` directory lets a cross compiler link conventional C programs.
   Static glibc on Zhaoxu must be PIC because user images load at 1 TiB;
   `tools/glibc.py` builds through a wrapper that appends `-fPIC` after
   glibc's own `-fno-pie`.

## Building an example

Inside the SDK:

```sh
make APP=hello
python3 bin/zxe-check.py out/hello.zxe
```

The Makefile uses the same freestanding flags as the tree (`-fpie`,
`-mno-red-zone`, `-mno-sse`, `user.ld`).  For a ZXE v1.1 client with a
dependency, add `.zxe.deps`, `.zxe.imports` and optional `.zxe.versions`
sections as in `examples/zhaoxulib_demo.c`.

## Native API

`zhaoxulib` deliberately stays small: version, init, read/write/open/close,
puts/putn, anonymous map/unmap, spawn/wait and uptime.  Everything else is
reachable through `userlib.h`'s syscall wrappers.  The ABI version is
`(1 << 16) | 1`; exported symbols carry minor version 1.

## Build-time workarounds carried by the port

- `~/binutils-build/install/bin/x86_64-zhaoxu-as` must exec the host
  `/usr/bin/as`: binutils 2.47 rejects `$(expr)` immediates and an outer
  parenthesis around a memory operand used by glibc's x86_64 string code.
- A real Bison is required because Fedora's source tree leaves
  `intl/plural.c` empty; `tools/glibc.py` prefers
  `~/bison-build/install/bin/bison`.
- `make install-headers DESTDIR=$HOME/glibc-build/sysroot` stages the glibc
  headers; `tools/sdk.py` copies them when present.
