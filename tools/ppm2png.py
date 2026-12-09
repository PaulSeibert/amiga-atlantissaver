#!/usr/bin/env python3
"""ppm2png.py DIR -- host tool (not shipped): convert every DIR/*.ppm (P6) to PNG and build DIR/sheet.png,
a contact sheet of the fixed-pose views (rows: creature and pose, columns: L0..L3) and the seeded
scenes, with the view names under the images."""
import glob, os, sys
from PIL import Image, ImageDraw

d = sys.argv[1]
names = sorted(os.path.basename(p)[:-4] for p in glob.glob(os.path.join(d, "*.ppm")))
ims = {}
for n in names:
    im = Image.open(os.path.join(d, n + ".ppm"))
    im.save(os.path.join(d, n + ".png"))
    ims[n] = im
poses = sorted({n.rsplit("-L", 1)[0] for n in names if "-L" in n})
scenes = [n for n in names if n.startswith("scene-")]
cw, ch = 160, 100
rows = len(poses) + (len(scenes) + 3) // 4
sheet = Image.new("RGB", (cw * 4, (ch + 12) * rows), (30, 30, 30))
dr = ImageDraw.Draw(sheet)
for r, p in enumerate(poses):
    for l in range(4):
        n = "%s-L%d" % (p, l)
        if n in ims:
            sheet.paste(ims[n].resize((cw, ch), Image.NEAREST), (l * cw, r * (ch + 12)))
            dr.text((l * cw + 2, r * (ch + 12) + ch), n, fill=(255, 255, 255))
for i, n in enumerate(scenes):
    r, c = len(poses) + i // 4, i % 4
    sheet.paste(ims[n].resize((cw, ch), Image.NEAREST), (c * cw, r * (ch + 12)))
    dr.text((c * cw + 2, r * (ch + 12) + ch), n, fill=(255, 255, 255))
sheet.save(os.path.join(d, "sheet.png"))
big = Image.new("RGB", (640 * 2, 400 * 2))
print("wrote", len(names), "PNGs and sheet.png")
