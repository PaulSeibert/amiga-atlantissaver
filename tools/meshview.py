#!/usr/bin/env python3
"""meshview.py MESHDIR OUT.png -- host tool (not shipped): render the L0..L3 meshes of every
creature side by side (flat-shaded, painter's algorithm, back faces culled) from the side and from
above, so the quality of the decimated levels can be judged by eye (thin tips lost at low LOD).
MESHDIR is the output folder of tools/mkmesh.py (one JSON per creature). Needs Pillow."""
import json, math, os, sys
from PIL import Image, ImageDraw, ImageFont

CREATURES = ("shark", "dolphin", "whale")
TILE_W, TILE_H = 330, 150
LIGHT = (0.3, 1.0, 0.5)
BG = (0, 60, 110)


def unit(a):
    l = math.sqrt(sum(x * x for x in a))
    return [x / l for x in a] if l else [0.0, 0.0, 0.0]


def project(p, view):
    # the creatures lie along the z axis. side: screen (z, -y), depth x (+x toward the viewer);
    # top: screen (z, x), depth y (+y toward the viewer)
    if view == "side":
        return p[2], -p[1], p[0]
    return p[2], p[0], p[1]


def render_tile(draw, ox, oy, lod, view, scale, cx, cy):
    L = unit(LIGHT)
    cam = (1.0, 0.0, 0.0) if view == "side" else (0.0, 1.0, 0.0)
    items = []
    for p in lod["polygons"]:
        pts = [lod["vertices"][i]["p"] for i in p["v"]]
        n = p["n"]
        if sum(n[i] * cam[i] for i in range(3)) <= 0:
            continue
        pr = [project(q, view) for q in pts]
        depth = sum(q[2] for q in pr) / len(pr)
        shade = 0.28 + 0.72 * max(0.0, sum(n[i] * L[i] for i in range(3)))
        items.append((depth, [(ox + TILE_W / 2 + (q[0] - cx) * scale, oy + TILE_H / 2 + (q[1] - cy) * scale) for q in pr], shade))
    items.sort(key=lambda t: t[0])
    for _, poly, shade in items:
        col = tuple(int(c * shade) for c in (118, 168, 203))
        draw.polygon(poly, fill=col, outline=tuple(int(c * shade * 0.7) for c in (118, 168, 203)))


def main(meshdir, out):
    rows = [(c, v) for c in CREATURES for v in ("side", "top")]
    img = Image.new("RGB", (TILE_W * 4 + 80, TILE_H * len(rows) + 24), BG)
    draw = ImageDraw.Draw(img)
    try:
        font = ImageFont.load_default()
    except Exception:
        font = None
    for r, (cname, view) in enumerate(rows):
        with open(os.path.join(meshdir, cname + ".json")) as f:
            m = json.load(f)
        pts0 = [v["p"] for v in m["lods"][0]["vertices"]]
        proj = [project(p, view) for p in pts0]
        xs, ys = [q[0] for q in proj], [q[1] for q in proj]
        cx, cy = (min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2
        scale = min((TILE_W - 12) / (max(xs) - min(xs)), (TILE_H - 12) / (max(ys) - min(ys)))
        draw.text((4, 24 + r * TILE_H + 4), "%s\n%s" % (cname, view), fill=(255, 255, 255), font=font)
        for c, lod in enumerate(m["lods"]):
            ox, oy = 80 + c * TILE_W, 24 + r * TILE_H
            render_tile(draw, ox, oy, lod, view, scale, cx, cy)
            if r == 0:
                pass
            draw.text((ox + TILE_W - 120, oy + TILE_H - 14), "L%d %d poly %d tri" % (lod["lod"], len(lod["polygons"]), lod["triangles"]),
                      fill=(255, 255, 200), font=font)
    for c in range(4):
        draw.text((80 + c * TILE_W + 4, 6), "L%d" % c, fill=(255, 255, 255), font=font)
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    img.save(out)
    print("wrote", out, img.size)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit(__doc__.split("\n")[0])
    main(sys.argv[1], sys.argv[2])
