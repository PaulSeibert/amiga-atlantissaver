#!/usr/bin/env python3
"""Render icon art (art/*.txt) to a PNG, enlarged the way Workbench shows it: 8x wide, 16x tall (Workbench pixels are twice
as tall as wide), so a label that reads as text can be judged as a picture.

Usage: arttopng.py [--palette 13|20] ART.txt [ART2.txt ...] OUT.png   (several arts are put side by side)
Palettes: 13 = Workbench 1.3 (blue, white, black, orange); 20 = Workbench 2.0+ (grey, black, white, blue).
Pure Python (zlib), no imaging library needed.
"""
import struct
import sys
import zlib

PAL = {"13": {".": (0, 85, 170), "W": (255, 255, 255), "K": (0, 0, 0), "O": (255, 136, 0)},
       "20": {".": (149, 149, 149), "W": (0, 0, 0), "K": (255, 255, 255), "O": (59, 103, 162)}}


def load(path):
    return [r.rstrip("\r\n") for r in open(path) if r.strip() and not r.startswith("#")]


def png(rows, path):
    h, w = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + b"".join(bytes(px) for px in row) for row in rows)
    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def main():
    a = sys.argv[1:]
    pal = PAL["13"]
    if a and a[0] == "--palette":
        pal = PAL[a[1]]
        a = a[2:]
    arts = [load(p) for p in a[:-1]]
    gap = [pal["."]] * (8 * 3)
    height = max(len(x) for x in arts)
    rows = []
    for y in range(height):
        line = []
        for k, art in enumerate(arts):
            row = art[y] if y < len(art) else "." * len(art[0])
            for ch in row:
                line += [pal[ch]] * 8
            if k < len(arts) - 1:
                line += gap
        rows += [line] * 16
    png(rows, a[-1])


if __name__ == "__main__":
    main()
