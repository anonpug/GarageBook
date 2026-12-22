#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Draw release/icon.png, GarageBook's NBT Manager menu icon.

MEthanol's tile (BMW orange, rounded, white dotted gauge) around an open
service book with a tick. Drawn from shapes only (no fonts or other images) at
4x and reduced, so the file can be remade exactly. Manager wants a
non-interlaced 256 x 256 8-bit RGBA PNG of at most 128 KiB.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SIZE, SCALE = 256, 4
TOP, BOTTOM = (0xFF, 0x7A, 0x26), (0xC2, 0x3A, 0x00)  # light top-left, dark bottom-right
WHITE = (255, 255, 255, 255)
DIM = (255, 255, 255, 90)
INK = (0xD8, 0x4A, 0x08, 255)


def draw():
    n = SIZE * SCALE
    tile = Image.new("RGBA", (n, n))
    px = tile.load()
    for y in range(n):
        for x in range(n):
            t = (x + y) / (2 * (n - 1))
            px[x, y] = tuple(round(a + (b - a) * t) for a, b in zip(TOP, BOTTOM)) + (255,)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), radius=int(n * 0.2), fill=255)
    icon = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    icon.paste(tile, (0, 0), mask)

    glyph = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    g = ImageDraw.Draw(glyph)
    cx, cy, ring, dot = n / 2, n * 0.52, n * 0.36, n * 0.026
    dots, lit = 27, 19  # MEthanol's 270-degree gauge, filled from its start
    for i in range(dots):
        angle = math.radians(135 + 270 * i / (dots - 1))
        x, y = cx + ring * math.cos(angle), cy + ring * math.sin(angle)
        g.ellipse((x - dot, y - dot, x + dot, y + dot), fill=WHITE if i < lit else DIM)

    # The open book: two pages leaning on the spine.
    half, high, lean, gap = n * 0.205, n * 0.27, n * 0.035, n * 0.010
    top = cy - high / 2
    for side in (-1, 1):
        inner, outer = cx + side * gap, cx + side * half
        g.polygon([(inner, top + lean), (outer, top), (outer, top + high), (inner, top + high + lean)], fill=WHITE)
    # Lines on the left page, a tick on the right one.
    for i in range(4):
        y = top + high * (0.22 + 0.2 * i)
        width = half * (0.62 if i < 3 else 0.4)
        x = cx - half * 0.82
        slope = lean / half
        g.line([(x, y + (half - (cx - x)) * slope), (x + width, y + (half - (cx - x - width)) * slope)], fill=INK,
               width=int(n * 0.016))
    tick = [(cx + half * 0.24, cy + high * 0.06), (cx + half * 0.44, cy + high * 0.24), (cx + half * 0.80, cy - high * 0.18)]
    g.line(tick, fill=INK, width=int(n * 0.030), joint="curve")
    for x, y in (tick[0], tick[2]):
        r = n * 0.015
        g.ellipse((x - r, y - r, x + r, y + r), fill=INK)
    icon.alpha_composite(glyph)
    return icon.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "release/icon.png")
    draw().save(out, "PNG", optimize=True)
    print(f"{out}: {out.stat().st_size} bytes")


if __name__ == "__main__":
    main()
