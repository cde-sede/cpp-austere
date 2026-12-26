#!/usr/bin/env python3
"""round_segments.py PROGRAM COPY: a 64-bit Mach-O program with the sizes of its writable segments
rounded up to whole pages, as the macOS kernel maps them. zig's linker leaves them exact, and Darling then does
not map the last page of zero-filled data. Used by tooling/darling.sh."""

import os
import struct
import sys

SEGMENT_64 = 0x19
WRITABLE = 2
PAGE = 4096


def main() -> None:
    with open(sys.argv[1], "rb") as file:
        data = bytearray(file.read())
    count = struct.unpack_from("<I", data, 16)[0]
    at = 32
    for _ in range(count):
        kind, size = struct.unpack_from("<II", data, at)
        if kind == SEGMENT_64 and struct.unpack_from("<I", data, at + 60)[0] & WRITABLE:
            bytes_mapped = struct.unpack_from("<Q", data, at + 32)[0]
            struct.pack_into("<Q", data, at + 32, (bytes_mapped + PAGE - 1) // PAGE * PAGE)
        at += size
    with open(sys.argv[2], "wb") as file:
        file.write(data)
    os.chmod(sys.argv[2], 0o755)


main()
