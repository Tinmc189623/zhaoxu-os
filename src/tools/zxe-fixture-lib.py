#!/usr/bin/env python3
"""Emit a minimal ZXE shared library used by the dynamic-link smoke test.

The library exports ztest_value (returns 42) from a CODE segment.  With
--v11 it is a ZXE v1.1 image carrying a soname and an interpreter table, so
the lazy-binding path can find it by soname.

usage: zxe-fixture-lib.py out/libztest.zxe [--v11]
"""

import struct
import sys
from pathlib import Path

MAGIC = b"ZXE\x00"
HEADER = 128
DIR = 24
SEG = 48
EXP = 24
PAGE = 4096
SONAME = b"libztest.zxe\x00"
INTERP = b"/lib/ld-zxe.zxe\x00"

# mov eax, 42; ret
CODE = bytes([0xB8, 42, 0, 0, 0, 0xC3])


def main(argv: list[str]) -> int:
    if len(argv) not in (2, 3) or (len(argv) == 3 and argv[2] != "--v11"):
        raise SystemExit("usage: zxe-fixture-lib.py out.zxe [--v11]")
    v11 = len(argv) == 3

    strings = b"\x00" + b"ztest_value\x00"
    name_offset = 1

    tables = [(1, SEG), (4, EXP), (6, len(strings))]
    if v11:
        tables += [(7, len(SONAME)), (11, len(INTERP))]
    dir_count = len(tables)
    dir_end = HEADER + DIR * dir_count
    offsets = []
    cursor = (dir_end + 7) & ~7
    for kind, size in tables:
        entry = 1 if kind in (6, 7, 11) else (SEG if kind == 1 else EXP)
        offsets.append((kind, cursor, size, entry))
        cursor = (cursor + size + 7) & ~7
    payload_at = cursor
    image_size = PAGE * 2
    file_size = payload_at + len(CODE)

    out = bytearray()
    out += MAGIC
    out += struct.pack("<6H", 2 if v11 else 1, 0x3E, HEADER, 1, DIR,
                       dir_count)
    out += struct.pack("<4Q", file_size, 0, image_size, HEADER)
    out += b"\x00" * 16
    out += struct.pack("<2I", 1, 0)
    out += b"\x00" * 56
    if len(out) != HEADER:
        raise SystemExit("header size")

    for kind, offset, size, entry in offsets:
        count = 1 if kind in (1, 4) else size
        out += struct.pack("<IIQII", kind, 1, offset, count, entry)

    for kind, offset, size, _entry in offsets:
        out += b"\x00" * (offset - len(out))
        if kind == 1:
            out += struct.pack("<IIQQQQQ", 1, 0b101, payload_at, len(CODE),
                               PAGE, PAGE, PAGE)
        elif kind == 4:
            out += struct.pack("<IIQII", name_offset, 1, PAGE, 0, 1)
        elif kind == 6:
            out += strings
        elif kind == 7:
            out += SONAME
        elif kind == 11:
            out += INTERP
    out += b"\x00" * (payload_at - len(out))
    out += CODE

    if len(out) != file_size:
        raise SystemExit(f"internal size {len(out)} != {file_size}")

    Path(argv[1]).write_bytes(out)
    print(f"fixture library: {'v1.1' if v11 else 'v1'} {file_size} bytes -> "
          f"{argv[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
