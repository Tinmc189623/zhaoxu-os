#!/usr/bin/env python3
"""Assemble the Zhaoxu OS SDK from the build outputs.

    python3 tools/sdk.py            # stage out/zhaoxu-sdk-<version>/ and tar.xz
    python3 tools/sdk.py --check    # report what would be staged

The SDK contains the native userland headers and libraries (userlib and
zhaoxulib), the ZXE v1.1 runtime linker, the glibc static sysroot when it has
been built, examples and a Makefile template.
"""

import argparse
import re
import shutil
import sys
import tarfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "out"
VERSION_CFG = ROOT.parent / "version.cfg"

HEADERS = [
    "user/userlib.h",
    "user/lib/zhaoxulib/zhaoxulib.h",
    "kernel/include/zxe_format.h",
    "user/lib/include/ade_protocol.h",
    "user/lib/include/ade_client.h",
    "user/lib/include/zaf_gfx.h",
]

NATIVE_LIBS = [
    ("out/libzhaoxu.zxe", "lib/libzhaoxu.zxe"),
    ("out/libzxe.zxe", "lib/libzxe.zxe"),
    ("out/ld-zxe.zxe", "lib/ld-zxe.zxe"),
]

EXAMPLES = [
    ("user/hello.c", "examples/hello.c"),
    ("user/zhaoxulib_demo.c", "examples/zhaoxulib_demo.c"),
]

TOOLS = [
    ("tools/zxe-pack.py", "bin/zxe-pack.py"),
    ("tools/zxe-check.py", "bin/zxe-check.py"),
]

GLIBC_SYSROOT = Path.home() / "glibc-build" / "sysroot"
GLIBC_LIBS = ["libc.a", "libm.a", "libpthread.a", "crt1.o", "crti.o",
              "crtn.o", "libc_nonshared.a"]

MAKEFILE = """\
# Zhaoxu OS SDK example Makefile.
#
#   make APP=hello            -> out/hello.zxe
#
# CC/CFLAGS/LDFLAGS default to the tree's freestanding user toolchain; set
# ZXECC to a cross compiler wrapper if you keep one outside the SDK.

CC      ?= cc
PYTHON  ?= python3
APP     ?= hello
SDK     := $(dir $(lastword $(MAKEFILE_LIST)))
INCLUDE := -I$(SDK)include -I$(SDK)examples
CFLAGS  ?= -m64 -std=gnu11 -O2 -ffreestanding -fpie -fno-stack-protector \\
           -mno-red-zone -mno-sse -mno-sse2 -mno-mmx -mno-avx
LDFLAGS ?= -nostdlib -Wl,-shared -Wl,-Bsymbolic,--build-id=none \\
           -Wl,-z,max-page-size=0x1000 -T$(SDK)examples/user.ld

out/$(APP).uelf: $(SDK)examples/$(APP).c $(SDK)include/userlib.h
	@mkdir -p out
	$(CC) $(CFLAGS) $(INCLUDE) $(LDFLAGS) -o $@ $<

out/$(APP).zxe: out/$(APP).uelf
	$(PYTHON) $(SDK)bin/zxe-pack.py $< $@

app: out/$(APP).zxe

check: out/$(APP).zxe
	$(PYTHON) $(SDK)bin/zxe-check.py $<
"""

README = """\
# Zhaoxu OS SDK

This bundle contains what a native ZXE program needs:

- `include/userlib.h` - the int 0x80 userland ABI
- `include/zhaoxulib.h` - the native runtime library API (libzhaoxu.zxe)
- `include/zxe_format.h`, `include/ade_protocol.h`,
  `include/ade_client.h`, `include/zaf_gfx.h`
- `lib/libzhaoxu.zxe`, `lib/libzxe.zxe`, `lib/ld-zxe.zxe`
- `glibc/` when the glibc 2.44 port has been built (static sysroot)
- `examples/` and a Makefile template
- `bin/zxe-pack.py`, `bin/zxe-check.py`

Build an example with:

    make -C . APP=hello
    python3 bin/zxe-check.py out/hello.zxe

The ZXE v1.1 format supports soname/rpath/interp and per-symbol minor
versions; `libzhaoxu.zxe` is a shared image that clients import through the
ZXE dynamic linker.
"""


def version() -> str:
    """Read os_version from version.cfg."""
    text = VERSION_CFG.read_text(encoding="utf-8")
    match = re.search(r"^os_version\s*=\s*([^\s#]+)", text, re.MULTILINE)
    return match.group(1) if match else "unknown"


def stage() -> Path:
    """Copy the SDK pieces into out/zhaoxu-sdk-<version>/."""
    name = f"zhaoxu-sdk-{version()}"
    target = OUT / name
    if target.exists():
        shutil.rmtree(target)
    (target / "include").mkdir(parents=True)
    (target / "lib").mkdir()
    (target / "examples").mkdir()
    (target / "bin").mkdir()

    for source, dest in [(h, "include/" + Path(h).name) for h in HEADERS]:
        path = ROOT / source
        if path.is_file():
            shutil.copy2(path, target / dest)
    for source, dest in NATIVE_LIBS:
        path = ROOT / source
        if path.is_file():
            shutil.copy2(path, target / dest)
    for source, dest in EXAMPLES:
        path = ROOT / source
        if path.is_file():
            shutil.copy2(path, target / dest)
    for source, dest in TOOLS:
        path = ROOT / source
        if path.is_file():
            shutil.copy2(path, target / dest)
    linker = ROOT / "user/user.ld"
    if linker.is_file():
        shutil.copy2(linker, target / "examples/user.ld")

    glibc = target / "glibc"
    if GLIBC_SYSROOT.is_dir():
        shutil.copytree(GLIBC_SYSROOT / "usr/include", glibc / "include",
                        dirs_exist_ok=True)
        (glibc / "lib").mkdir(parents=True, exist_ok=True)
        for lib in GLIBC_LIBS:
            path = GLIBC_SYSROOT / "usr/lib" / lib
            if path.is_file():
                shutil.copy2(path, glibc / "lib" / lib)

    (target / "Makefile").write_text(MAKEFILE, encoding="utf-8")
    (target / "README.md").write_text(README, encoding="utf-8")
    return target


def package(target: Path) -> Path:
    """Produce out/<sdk-name>.tar.xz next to the staging directory."""
    archive = target.parent / (target.name + ".tar.xz")
    with tarfile.open(archive, "w:xz") as tar:
        tar.add(target, arcname=target.name)
    return archive


def check() -> int:
    """Report the presence of each SDK input."""
    missing = []
    for source, _dest in NATIVE_LIBS + EXAMPLES + TOOLS:
        if not (ROOT / source).is_file():
            missing.append(source)
    for header in HEADERS:
        if not (ROOT / header).is_file():
            missing.append(header)
    print(f"sdk: version {version()}")
    print(f"sdk: glibc sysroot {'present' if GLIBC_SYSROOT.is_dir() else 'absent'}")
    if missing:
        print("sdk: missing " + ", ".join(missing))
        return 1
    print("sdk: all native inputs present")
    return 0


def main() -> int:
    """Parse arguments and stage or check the SDK."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    options = parser.parse_args()
    if options.check:
        return check()
    target = stage()
    archive = package(target)
    print(f"sdk: staged {target}")
    print(f"sdk: packaged {archive}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
