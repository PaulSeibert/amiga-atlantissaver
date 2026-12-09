#!/usr/bin/env python3
"""Crop a WinUAE window capture to the Amiga picture and write a small PNG (palette image, at most N colours).

Usage: cropshot.py IN.png OUT.png [--box X0 Y0 X1 Y1] [--colors 16] [--info]
  --box     the part to keep, in capture pixels (default: the whole emulated display of the test presets, 720x568 at
            (8, 31) in a 736x630 capture; the window frame and the status bar are cut away)
  --colors  quantise to at most this many colours (default 16: the Amiga screens are 16 colours, and the PNG stays
            small; the Aminet archive wants Screenshot.png under 60 KB)
  --info    only print the size and the number of colours of IN.png
Needs Pillow (python3 -c 'import PIL').
"""
import sys
from PIL import Image


def main():
    a = sys.argv[1:]
    if "--info" in a:
        im = Image.open(a[0]).convert("RGB")
        print(im.size, len(im.getcolors(1 << 24)), "colours")
        return
    src, dst = a[0], a[1]
    box = (8, 31, 728, 599)
    colors = 16
    i = 2
    while i < len(a):
        if a[i] == "--box":
            box = tuple(int(v) for v in a[i + 1:i + 5])
            i += 5
        elif a[i] == "--colors":
            colors = int(a[i + 1])
            i += 2
        else:
            raise SystemExit("unknown option " + a[i])
    im = Image.open(src).convert("RGB").crop(box)
    n = len(im.getcolors(1 << 24))
    if n > colors:
        im = im.quantize(colors=colors, method=Image.MEDIANCUT, dither=Image.NONE)
    else:
        im = im.quantize(colors=max(n, 2), method=Image.MEDIANCUT, dither=Image.NONE)
    im.save(dst, optimize=True)
    print(dst, im.size, min(n, colors), "colours (from %d)" % n)


if __name__ == "__main__":
    main()
