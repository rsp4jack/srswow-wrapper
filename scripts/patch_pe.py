#!/usr/bin/env python3
"""Set PE OS/subsystem version fields to 5.00 for best-effort Windows 2000 loading.

Zig's clang driver rejects a version after /subsystem:..., so we patch the
optional header after linking.  This does not change imports or code.
"""
import struct
import sys


def patch(path: str) -> None:
    with open(path, "rb") as f:
        data = bytearray(f.read())
    if data[:2] != b"MZ":
        raise SystemExit(f"{path}: not a PE file (no MZ)")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe_off:pe_off + 4] != b"PE\0\0":
        raise SystemExit(f"{path}: missing PE signature")
    opt = pe_off + 24
    magic = struct.unpack_from("<H", data, opt)[0]
    if magic not in (0x10B, 0x20B):
        raise SystemExit(f"{path}: unknown optional header magic 0x{magic:x}")
    old = struct.unpack_from("<HHHHHH", data, opt + 40)
    # MajorOS, MinorOS, MajorImage, MinorImage, MajorSubsystem, MinorSubsystem
    struct.pack_into("<HHHHHH", data, opt + 40, 5, 0, 5, 0, 5, 0)
    with open(path, "wb") as f:
        f.write(data)
    print(f"patched {path}: OS/image/subsystem {old[0]}.{old[1]}/{old[2]}.{old[3]}/{old[4]}.{old[5]} -> 5.0")


if __name__ == "__main__":
    for p in sys.argv[1:]:
        patch(p)
