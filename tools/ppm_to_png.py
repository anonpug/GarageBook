#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Turns every .ppm of a folder into a .png beside it and removes the .ppm."""
import struct
import sys
import zlib
from pathlib import Path


def chunk(tag, body):
    return struct.pack(">I", len(body)) + tag + body + struct.pack(">I", zlib.crc32(tag + body))


def main():
    frames = sorted(Path(sys.argv[1]).glob("*.ppm"))
    for path in frames:
        magic, size, limit, rgb = path.read_bytes().split(b"\n", 3)
        width, height = map(int, size.split())
        if magic != b"P6" or limit != b"255" or len(rgb) != width * height * 3:
            raise SystemExit(f"{path.name}: not a whole picture")
        rows = b"".join(b"\0" + rgb[y * width * 3 : (y + 1) * width * 3] for y in range(height))
        path.with_suffix(".png").write_bytes(
            b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))
        path.unlink()
    print(f"{len(frames)} pictures")


if __name__ == "__main__":
    main()
