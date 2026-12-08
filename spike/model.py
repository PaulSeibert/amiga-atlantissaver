#!/usr/bin/env python3
"""M0 spike: per-unit costs and the frame model from the recorded runs.

    spike/model.py [results/k13 results/k31 ...]   -> prints the tables (results/model.txt)

Reads the "R key=value" lines of atl-bench-<tag>.txt and atl-scene-<tag>.txt. All costs are
microseconds on the machine of that run; 1 tick = 1/50 s = 20000 us (DateStamp, Rubik's method).
"""
import math
import os
import sys

TICK = 20000.0
SWAP_US = 1.2 * TICK          # Rubik DEVELOPMENT.md: 1.20 vertical blanks per swap (FLICKER)


def rlines(path):
    out = []
    if not os.path.exists(path):
        return out
    for ln in open(path, encoding="latin-1"):
        if ln.startswith("R "):
            parts = ln.split()
            first = 2
            if "=" in parts[1]:
                first = 1
            d = {"_": parts[1].split("=")[0]}
            for p in parts[first:]:
                if "=" in p:
                    k, v = p.split("=", 1)
                    try:
                        d[k] = int(v)
                    except ValueError:
                        d[k] = v
            out.append(d)
    return out


def linfit(xs, ys):
    n = len(xs)
    mx, my = sum(xs) / n, sum(ys) / n
    sxx = sum((x - mx) ** 2 for x in xs)
    sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys))
    b = sxy / sxx if sxx else 0.0
    return my - b * mx, b


class Costs:
    def __init__(self, d):
        tag = os.path.basename(d.rstrip("/")).split("-")[0]
        self.tag = tag
        b = rlines(os.path.join(d, f"atl-bench-{tag}.txt"))
        self.scene = rlines(os.path.join(d, f"atl-scene-{tag}.txt"))
        g = {}
        for r in b:
            g.setdefault(r["_"], []).append(r)
        self.g = g
        # 1. transform: us per call (fixed) + us per vertex
        xs = [r["n"] for r in g["xform"]]
        ys = [r["ticks"] * TICK / r["iters"] for r in g["xform"]]
        self.xf_call, self.xf_vert = linfit(xs, ys)
        self.xform_rows = [(r["n"], r["ticks"] * TICK / r["iters"], r["ticks"] * TICK / r["iters"] / r["n"])
                           for r in g["xform"]]
        # 2. deform: us per creature (shark 38 / whale 64 mutable)
        self.deform = {r["nmut"]: r["ticks"] * TICK / r["iters"] for r in g["deform"]}
        self.def_vert = sum(v / k for k, v in self.deform.items()) / len(self.deform)
        # 3. cull per triangle; sort: fit a*n + b*n^2 over the visible counts per call
        self.cull_rows = []
        cx, cy = [], []
        sn, ss = [], []
        for r in g["cull"]:
            per_call = r["tcull"] * TICK / r["iters"]
            vis = r["vis"] / r["iters"]
            sort = (r["tsort"] - r["tcull"]) * TICK / r["iters"]
            self.cull_rows.append((r["m"], vis, per_call, per_call / r["m"], sort))
            cx.append(r["m"]); cy.append(per_call)
            sn.append(vis); ss.append(sort)
        self.cull_call, self.cull_tri = linfit(cx, cy)
        # sort ~ a*n + b*n^2 (least squares through the origin, two unknowns)
        s11 = sum(n * n for n in sn); s12 = sum(n ** 3 for n in sn); s22 = sum(n ** 4 for n in sn)
        t1 = sum(n * s for n, s in zip(sn, ss)); t2 = sum(n * n * s for n, s in zip(sn, ss))
        det = s11 * s22 - s12 * s12
        self.sort_a = (t1 * s22 - t2 * s12) / det
        self.sort_b = (s11 * t2 - s12 * t1) / det
        # 4. fill: per triangle = a + b * pixels, per filler and pen kind
        self.fill = {}
        self.fill_rows = []
        for blit in (0, 1):
            for dith in (0, 1):
                rows = [r for r in g["fill"] if r["blit"] == blit and r["dith"] == dith]
                px = [r["pix10"] / 10.0 for r in rows]
                us = [r["ticks"] * TICK / r["n"] for r in rows]
                self.fill[(blit, dith)] = linfit(px, us)
                for p, u, r in zip(px, us, rows):
                    self.fill_rows.append((blit, dith, r["a"], p, u, r["declined"]))
        self.own = g["ownblit"][0]["ticks"] * TICK / g["ownblit"][0]["n"]
        cl = {r["kind"]: r["ticks"] * TICK / r["n"] for r in g["clear"]}
        self.clear = cl
        self.swap = {r["method"]: (r["ticks"] * TICK / r["n"], r["vb"] / r["n"]) for r in g["swap"]}
        self.gfx = g["kick"][0]["gfx"]

    def sort_cost(self, n):
        return self.sort_a * n + self.sort_b * n * n

    def creature(self, P, V, nvis, area, nmut, blit):
        """us for one creature: matrix (~0.3 ms measured inside xform's call cost is not
        included: a few hundred cycles), deform, transform, cull, sort, fills"""
        a, b = self.fill[(blit, 0)]
        t = {}
        t["deform"] = self.def_vert * nmut
        t["xform"] = self.xf_call + self.xf_vert * V
        t["cull"] = self.cull_call + self.cull_tri * P
        t["sort"] = self.sort_cost(nvis)
        t["fill"] = a * nvis + b * area
        return t

    def frame(self, fishes, blit, overlap=True):
        """fishes: list of (P, V, nvis, area, nmut); returns draw time (us), parts"""
        parts = {"deform": 0, "xform": 0, "cull": 0, "sort": 0, "fill": 0}
        first_math = None
        for f in fishes:
            t = self.creature(*f, blit=blit)
            if first_math is None:
                first_math = t["deform"] + t["xform"] + t["cull"] + t["sort"]
            for k in parts:
                parts[k] += t[k]
        clr = self.clear["bltclear"]
        parts["clear"] = max(0.0, clr - first_math) if overlap else clr
        parts["own"] = self.own if blit else 0.0
        return sum(parts.values()), parts

    def live(self, draw_us):
        """frame period with the swap: the swap call, then the next vertical blank"""
        method = 1 if self.gfx >= 39 else 0
        call_us, vb = self.swap[method]
        # the swap alone (nothing drawn) takes `vb` blanks; its own CPU part is (vb - 1) frames
        # of waiting at most: model the call as the extra beyond one blank
        extra = max(0.0, (vb - 1.0)) * TICK
        n = math.ceil((draw_us + extra) / TICK - 1e-9)
        return max(1, n) * TICK, n


def scene_table(c):
    rows = []
    stats = {}
    for r in c.scene:
        if r["_"] == "scenestat":
            stats[(r["lod"], r["blit"])] = r
    draws = {(r["lod"], r["blit"]): r for r in c.scene if r["_"] == "scenedraw"}
    lives = {(r["lod"], r["blit"]): r for r in c.scene if r["_"] == "scenelive"}
    return stats, draws, lives


# the synthetic scenes (atlcost.c scene_setup): per creature (P, V, deformable vertices)
SCENES = {
    1: [("shark", 45, 36, 29)] * 3 + [("dolphin", 87, 70, 50), ("whale", 78, 62, 41)],
    2: [("shark", 23, 18, 18)] * 3 + [("dolphin", 44, 35, 27), ("whale", 39, 31, 26)],
    0: [("shark", 91, 74, 49)] * 4 + [("dolphin", 175, 134, 97), ("whale", 155, 117, 81), ("baby", 155, 117, 81)],
}


def main():
    dirs = sys.argv[1:] or [os.path.join(os.path.dirname(os.path.abspath(__file__)), "results", t)
                            for t in ("k13", "k31")]
    for d in dirs:
        if not os.path.exists(d):
            continue
        c = Costs(d)
        print(f"==================== {c.tag} (graphics V{c.gfx})")
        print("1. transform + project:  N  us/call  us/vertex")
        for n, us, uv in c.xform_rows:
            print(f"   {n:4d} {us:9.0f} {uv:8.1f}")
        print(f"   fit: {c.xf_call:.0f} us per call + {c.xf_vert:.1f} us per vertex")
        print("2. deformation: " + ", ".join(f"{k} mutable vertices {v:.0f} us" for k, v in sorted(c.deform.items()))
              + f"  (~{c.def_vert:.1f} us per mutable vertex incl. the group set-up)")
        print("3. cull+shade+key / sort:  M  visible  us/call  us/tri  sort us")
        for m, vis, pc, pt, so in c.cull_rows:
            print(f"   {m:4d} {vis:7.1f} {pc:8.0f} {pt:7.1f} {so:8.0f}")
        print(f"   fit: cull {c.cull_call:.0f} + {c.cull_tri:.1f} us/tri; sort {c.sort_a:.1f} us*n + {c.sort_b:.3f} us*n^2")
        print("4. triangle fill (us per triangle):  filler pens  area  pixels  us  [declined]")
        for blit, dith, a, p, u, dec in c.fill_rows:
            print(f"   {'blitter' if blit else 'CPU    '} {'dither' if dith else 'flat  '} {a:4d} {p:6.1f} {u:7.0f}"
                  + (f"  declined {dec}" if dec else ""))
        for k, (a, b) in sorted(c.fill.items()):
            print(f"   fit {'blitter' if k[0] else 'CPU'} {'dither' if k[1] else 'flat'}: {a:.0f} us + {b:.2f} us/pixel")
        print(f"   Own+Disown blitter per frame: {c.own:.0f} us")
        print("5. clear: " + ", ".join(f"{k} {v / 1000:.2f} ms" for k, v in c.clear.items()))
        print("6. swap: " + ", ".join(f"{'ScrollVPort' if m else 'MakeScreen+RethinkDisplay'} {v[0] / 1000:.1f} ms, {v[1]:.2f} VB"
                                      for m, v in sorted(c.swap.items())))
        stats, draws, lives = scene_table(c)
        over = []
        print("validation (synthetic scenes): LOD path  tris/verts  visible  pixels  predicted draw ms  measured draw ms"
              "  predicted fps  measured fps")
        for (lod, blit), s in sorted(stats.items()):
            fishes = SCENES[lod]
            vis_frac = s["vis10"] / 10.0 / s["tris"]
            area = s["area"]
            fl = []
            for name, P, V, nmut in fishes:
                nv = P * vis_frac
                fl.append((P, V, nv, area * P / s["tris"], nmut))
            pred, parts = c.frame(fl, blit)
            period = pred + SWAP_US
            dr = draws.get((lod, blit)); lv = lives.get((lod, blit))
            mdraw = dr["ticks"] * TICK / dr["frames"] / 1000 if dr else float("nan")
            mfps = lv["frames"] * 50.0 / lv["ticks"] if lv else float("nan")
            print(f"   L{lod} {'blit' if blit else 'CPU '} {s['tris']:4d}/{s['verts']:4d} {s['vis10'] / 10:6.1f} {area:6d}"
                  f"  {pred / 1000:7.1f} ({', '.join(f'{k} {v / 1000:.1f}' for k, v in parts.items())})"
                  f"  {mdraw:7.1f}  {1e6 / period:5.2f}  {mfps:5.2f}")
            if dr and lv:
                over.append(lv["ticks"] * TICK / lv["frames"] - dr["ticks"] * TICK / dr["frames"])
        ov = sum(over) / len(over) if over else TICK
        print(f"   swap term in the model: {SWAP_US / 1000:.0f} ms (1.2 vertical blanks per swap, Rubik FLICKER);"
              f" measured here (live minus draw-only, mean over the scenes): {ov / 1000:.1f} ms")
        budget(c, SWAP_US)
        print()


# visible pixels per creature in the synthetic scenes (9000 px for 3 sharks + dolphin + whale,
# split by length x radius): shark ~100 px long, dolphin ~120, whale ~170, baby whale ~75
PIX = {"shark": 1180, "dolphin": 1660, "whale": 3800, "baby": 765}
LODS = {"shark": (91, 74, 45, 36, 23, 18), "dolphin": (175, 134, 87, 70, 44, 35),
        "whale": (155, 117, 78, 62, 39, 31), "baby": (155, 117, 78, 62, 39, 31)}
VISF = 0.45                     # visible fraction after the cull (scenes: 0.42-0.47)


def creature_tuple(name, lod):
    P, V = LODS[name][2 * lod], LODS[name][2 * lod + 1]
    return (P, V, P * VISF, PIX[name], int(V * 0.7))


def predict(c, fishes, blit, ov):
    draw, _ = c.frame(fishes, blit)
    per = draw + ov
    return draw, 1e6 / per


def budget(c, ov):
    print("predicted (model, visible fraction 0.45, creature sizes as the synthetic scene):")
    print("   scene                                   P     V   blitter draw ms / fps   CPU draw ms / fps")
    rows = [
        ("1 shark L1", [("shark", 1)]),
        ("2 sharks L1", [("shark", 1)] * 2),
        ("3 sharks L2", [("shark", 2)] * 3),
        ("3 sharks + dolphin + whale L2", [("shark", 2)] * 3 + [("dolphin", 2), ("whale", 2)]),
        ("3 sharks + dolphin + whale L1", [("shark", 1)] * 3 + [("dolphin", 1), ("whale", 1)]),
        ("2 sharks L2 + dolphin L2 + whale L2", [("shark", 2)] * 2 + [("dolphin", 2), ("whale", 2)]),
        ("1 shark L2 + dolphin L2 + whale L2", [("shark", 2), ("dolphin", 2), ("whale", 2)]),
        ("all 7 at L2", [("shark", 2)] * 4 + [("dolphin", 2), ("whale", 2), ("baby", 2)]),
        ("all 7 at L1", [("shark", 1)] * 4 + [("dolphin", 1), ("whale", 1), ("baby", 1)]),
        ("all 7 at L0 (the original)", [("shark", 0)] * 4 + [("dolphin", 0), ("whale", 0), ("baby", 0)]),
    ]
    for name, fl in rows:
        t = [creature_tuple(n, l) for n, l in fl]
        P = sum(x[0] for x in t); V = sum(x[1] for x in t)
        db, fb = predict(c, t, 1, ov)
        dc, fc = predict(c, t, 0, ov)
        print(f"   {name:36s} {P:4d} {V:5d}   {db / 1000:7.0f} / {fb:5.2f}        {dc / 1000:7.0f} / {fc:5.2f}")
    # polygon budget: N = 5 equal creatures, V = 0.8 P, scene pixels 9000 (or 18000)
    print("polygon budget (5 creatures, V = 0.8 P, 45 % visible): largest P per frame that fits")
    for pix in (9000, 18000):
        for target, label in ((8, "8 fps"), (12, "12 fps")):
            for rule, rl in ((1.0, "frame"), (0.7, "70 % rule")):
                limit = rule * 1e6 / target
                out = []
                for blit in (1, 0):
                    best = 0
                    for P in range(5, 1200, 5):
                        p1 = P / 5.0
                        t = [(p1, 0.8 * p1, p1 * VISF, pix / 5.0, int(0.56 * p1))] * 5
                        d, _ = c.frame(t, blit)
                        if d + ov <= limit:
                            best = P
                    out.append(best)
                print(f"   {pix:5d} px, {label:6s} ({rl:9s}, {limit / 1000:5.1f} ms incl. swap): blitter P <= {out[0]:4d}"
                      f" (~{out[0] * VISF:.0f} drawn), CPU P <= {out[1]:4d} (~{out[1] * VISF:.0f} drawn)")


if __name__ == "__main__":
    main()
