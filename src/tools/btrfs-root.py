#!/usr/bin/env python3
"""Build the compressed btrfs root template the installer writes.

The on-disk filesystem comes from Fedora 45's mkfs.btrfs (rule 45): this
script creates a 128 MiB seed filesystem with the ZHAOXUROOT label, verifies
it with the matching `btrfs check`, and packs only the non-zero 4 KiB blocks
into a small blob for the initramfs.  At install time the kernel expands the
blob onto the target partition and raises total_bytes/dev_item.total_bytes to
the real partition size, which is exactly what `btrfs filesystem resize max`
records on disk.

Blob layout (little endian):

    offset 0   char[8]  "ZBTRFS1\\0"
    offset 8   u32      block size (4096)
    offset 12  u32      template block count
    offset 16  u32      present block count
    offset 20  u32      flags (0)
    offset 24  u64      template size in bytes
    offset 32  u32[]    present block indexes, ascending
    ...                 present * block size bytes, same order

usage:
    python3 tools/btrfs-root.py --out build/btrfs/root.blob
    python3 tools/btrfs-root.py --check
"""
from __future__ import annotations

import argparse
import pathlib
import struct
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
BTRFS_SRC = ROOT / "build" / "btrfs-progs"
BTRFS_TARBALL = (ROOT / "third_party" / "fedora" / "45" / "btrfs-progs" /
                 "btrfs-progs-v7.1.tar.xz")
MKFS = BTRFS_SRC / "mkfs.btrfs"
CHECK = BTRFS_SRC / "btrfs"
BUILD_SH = ROOT / "tools" / "btrfs-host" / "build.sh"

BLOCK = 4096
TEMPLATE_BYTES = 128 * 1024 * 1024
LABEL = "ZHAOXUROOT"
MAGIC = b"ZBTRFS1\0"


def run(command: list[str]) -> None:
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        sys.stderr.write(result.stdout)
        sys.stderr.write(result.stderr)
        raise SystemExit(f"command failed: {' '.join(command)}")


def ensure_tools() -> None:
    if MKFS.is_file() and CHECK.is_file():
        return
    if not BUILD_SH.is_file() or not BTRFS_TARBALL.is_file():
        raise SystemExit(f"missing {BUILD_SH} or {BTRFS_TARBALL}")
    print("btrfs-root: building host mkfs.btrfs/btrfs", flush=True)
    run(["sh", str(BUILD_SH)])
    if not MKFS.is_file() or not CHECK.is_file():
        raise SystemExit("btrfs-root: host tools still missing")


def make_template(path: pathlib.Path) -> None:
    with path.open("wb") as image:
        image.truncate(TEMPLATE_BYTES)
    run([str(MKFS), "-f", "-L", LABEL, str(path)])
    run([str(CHECK), "check", str(path)])


def pack(image: pathlib.Path, output: pathlib.Path) -> tuple[int, int]:
    indexes: list[int] = []
    blocks: list[bytes] = []
    with image.open("rb") as source:
        for offset in range(0, TEMPLATE_BYTES, BLOCK):
            block = source.read(BLOCK)
            if any(block):
                indexes.append(offset // BLOCK)
                blocks.append(block)
    header = struct.pack("<8sIIIIQ", MAGIC, BLOCK, TEMPLATE_BYTES // BLOCK,
                         len(indexes), 0, TEMPLATE_BYTES)
    with output.open("wb") as target:
        target.write(header)
        target.write(struct.pack(f"<{len(indexes)}I", *indexes))
        for block in blocks:
            target.write(block)
    return len(indexes), output.stat().st_size


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", type=pathlib.Path,
                        default=ROOT / "build" / "btrfs" / "root.blob")
    parser.add_argument("--check", action="store_true",
                        help="only report whether the host tools are built")
    args = parser.parse_args()

    if args.check:
        present = MKFS.is_file() and CHECK.is_file()
        print(f"btrfs-root: host tools {'ready' if present else 'missing'}")
        return 0 if present else 1

    ensure_tools()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="zhaoxu-btrfs-") as work:
        image = pathlib.Path(work) / "root.img"
        make_template(image)
        count, size = pack(image, args.out)
    print(f"btrfs-root: {count} blocks, {size} bytes -> {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
