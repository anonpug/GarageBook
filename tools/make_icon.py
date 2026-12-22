#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Draw release/icon.png, GarageBook's NBT Manager menu icon.

The same family as MEthanol's icon (the BMW orange tile, bold white shapes, a
row of dots filled part of the way), with a motif of its own: a closed service
book with a wrench on its cover, over the dots of a service interval. Drawn
from shapes only (no fonts or other images) at 4x and reduced, so the file can
be remade exactly. Manager wants a non-interlaced 256 x 256 8-bit RGBA PNG of
at most 128 KiB.
"""
import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SIZE, SCALE = 256, 4
TOP, BOTTOM = (0xFF, 0x7A, 0x26), (0xC2, 0x3A, 0x00)  # light top-left, dark bottom-right
WHITE = (255, 255, 255, 255)
DIM = (255, 255, 255, 90)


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

    # The book is a mask: the wrench and the lines cut through to the tile.
    book = Image.new("L", (n, n), 0)
    b = ImageDraw.Draw(book)
    left, top, right, bottom = n * 0.265, n * 0.13, n * 0.735, n * 0.735
    b.rounded_rectangle((left, top, right, bottom), radius=n * 0.045, fill=255)
    b.rectangle((left + n * 0.072, top, left + n * 0.088, bottom - n * 0.085), fill=0)  # the spine
    b.rounded_rectangle((left + n * 0.045, bottom - n * 0.085, right + n * 0.02, bottom - n * 0.038),
                        radius=n * 0.02, fill=0)  # the pages, seen from below
    b.rectangle((left + n * 0.075, bottom - n * 0.069, right, bottom - n * 0.054), fill=255)

    # The wrench, from its open jaw to the ring at the other end.
    cx, cy, reach = (left + n * 0.088 + right) / 2, (top + bottom - n * 0.085) / 2, n * 0.125
    ax, ay = math.cos(math.radians(-50)), math.sin(math.radians(-50))
    jaw, ring = (cx + ax * reach, cy + ay * reach), (cx - ax * reach, cy - ay * reach)

    def disc(at, radius, fill):
        b.ellipse((at[0] - radius, at[1] - radius, at[0] + radius, at[1] + radius), fill=fill)

    b.line([jaw, ring], fill=0, width=int(n * 0.056))
    disc(jaw, n * 0.076, 0)
    disc(ring, n * 0.054, 0)
    disc(ring, n * 0.022, 255)
    mouth, side = n * 0.029, (-ay, ax)
    start, end = (jaw[0] - ax * n * 0.012, jaw[1] - ay * n * 0.012), (jaw[0] + ax * n * 0.1, jaw[1] + ay * n * 0.1)
    b.polygon([(p[0] + s * side[0] * mouth, p[1] + s * side[1] * mouth)
               for p, s in ((start, 1), (end, 1), (end, -1), (start, -1))], fill=255)

    glyph = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    glyph.paste(Image.new("RGBA", (n, n), WHITE), (0, 0), book)
    g = ImageDraw.Draw(glyph)
    dots, lit, dot = 9, 6, n * 0.028
    for i in range(dots):
        x, y = n / 2 + (i - (dots - 1) / 2) * n * 0.0735, n * 0.855
        g.ellipse((x - dot, y - dot, x + dot, y + dot), fill=WHITE if i < lit else DIM)
    icon.alpha_composite(glyph)
    return icon.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else "release/icon.png")
    draw().save(out, "PNG", optimize=True)
    print(f"{out}: {out.stat().st_size} bytes")


if __name__ == "__main__":
    main()
