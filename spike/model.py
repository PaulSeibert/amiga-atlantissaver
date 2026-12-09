#!/usr/bin/env python3
"""M0 spike: per-unit costs and the frame model from the recorded runs.

    spike/model.py [results/k13 results/k31 ...]   -> prints the tables (results/model.txt)
    spike/model.py --m2 results/k13-run1 results/k13-<m2 run>   -> M2 kernels (results/kmodel-*.txt)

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


# ==================================================================== M2: the assembly kernels
# spike/model.py --m2 M0DIR M2DIR: M0's measured sort, clear, Own/Disown and swap (atlcost BENCH
# in M0DIR) with M2's measured transform, deformation, cull and fill costs (atlkern KBENCH in
# M2DIR, files atk-kbench-<tag>.txt / atk-kscene-<tag>.txt), the kernel scene validation and
# the triangle budget of the 3-creature default scene (D1).
M2_SCENE3 = [("shark", 23, 18, 18), ("dolphin", 44, 35, 27), ("whale", 39, 31, 26)]
VNAME = {0: "C (M0 pipeline)", 1: "asm math + blit_quad", 2: "C math + k_blit_tri", 3: "all kernels, k_blit_tri",
         4: "all kernels, k_blit_list", 5: "k_blit_list + dirty clear", 6: "all kernels, guard band"}


class M2:
    def __init__(self, m0, d):
        tag = [t for t in os.path.basename(d.rstrip("/")).split("-") if t[:1] == "k"][0]
        self.m0 = m0
        b = rlines(os.path.join(d, f"atk-kbench-{tag}.txt"))
        self.scene = rlines(os.path.join(d, f"atk-kscene-{tag}.txt"))
        g = {}
        for r in b:
            g.setdefault(r["_"], []).append(r)
        self.g = g
        self.xf = {}
        for meth in (0, 1, 2):
            rows = [r for r in g.get("kxform", []) if r["meth"] == meth]
            if rows:
                self.xf[meth] = linfit([r["n"] for r in rows], [r["ticks"] * TICK / r["iters"] for r in rows])
        self.deform = {}
        for r in g.get("kdeform", []):
            self.deform[(r["kind"], r["meth"])] = (r["nmut"], r["ticks"] * TICK / r["iters"])
        self.cull = {}
        for meth in (0, 1):
            rows = [r for r in g.get("kcull", []) if r["meth"] == meth]
            if rows:
                self.cull[meth] = linfit([r["m"] for r in rows], [r["ticks"] * TICK / r["iters"] for r in rows])
        self.fill = {}
        self.fill_rows = []
        for meth in (0, 1, 2):
            for real in (1, 0):
                for dith in (0, 1):
                    rows = [r for r in g.get("kfill", []) if r["meth"] == meth and r["real"] == real and r["dith"] == dith]
                    if not rows:
                        continue
                    px = [r["pix10"] / 10.0 for r in rows]
                    us = [r["ticks"] * TICK / r["n"] for r in rows]
                    self.fill[(meth, real, dith)] = linfit(px, us)
                    for p, u, r in zip(px, us, rows):
                        self.fill_rows.append((meth, real, dith, r["a"], p, u, r["waits"] / r["n"]))
        self.checks = {k: g.get(k, []) for k in ("kxcheck", "kdcheck", "kccheck", "kreport")}

    def dvert(self, meth):
        v = [us / n for (kind, m), (n, us) in self.deform.items() if m == meth]
        return sum(v) / len(v)

    def creature(self, P, V, nvis, area, nmut, kern):
        """kern: dict of which kernels: xform (0 C, 2 asm table), deform, cull (0/1), fill (0, 1, 2)"""
        t = {}
        t["deform"] = self.dvert(kern["deform"]) * nmut
        a, b = self.xf[kern["xform"]]
        t["xform"] = a + b * V
        a, b = self.cull[kern["cull"]]
        t["cull"] = a + b * P
        t["sort"] = self.m0.sort_cost(nvis)
        a, b = self.fill[(kern["fill"], 1, 0)]
        t["fill"] = a * nvis + b * area
        return t

    def frame(self, fishes, kern):
        parts = {"deform": 0, "xform": 0, "cull": 0, "sort": 0, "fill": 0}
        first = None
        for f in fishes:
            t = self.creature(*f, kern=kern)
            if first is None:
                first = t["deform"] + t["xform"] + t["cull"] + t["sort"]
            for k in parts:
                parts[k] += t[k]
        parts["clear"] = max(0.0, self.m0.clear["bltclear"] - first)
        parts["own"] = self.m0.own
        return sum(parts.values()), parts


KERN = {0: dict(xform=0, deform=0, cull=0, fill=0), 1: dict(xform=2, deform=1, cull=1, fill=0),
        2: dict(xform=0, deform=0, cull=0, fill=1), 3: dict(xform=2, deform=1, cull=1, fill=1),
        4: dict(xform=2, deform=1, cull=1, fill=2), 5: dict(xform=2, deform=1, cull=1, fill=2),
        6: dict(xform=2, deform=1, cull=1, fill=1)}


def m2_main(m0dir, d):
    m0 = Costs(m0dir)
    c = M2(m0, d)
    print(f"==================== M2 kernels, {os.path.basename(d.rstrip('/'))} (M0 costs from {os.path.basename(m0dir.rstrip('/'))})")
    for k, rows in c.checks.items():
        for r in rows:
            print(f"   check {k}: " + " ".join(f"{a}={b}" for a, b in r.items() if a != "_"))
    print("1. transform + project (fit: us per call + us per vertex)")
    for meth, name in ((0, "C xform_project"), (1, "k_xform, divs.w"), (2, "k_xform, table")):
        if meth in c.xf:
            a, b = c.xf[meth]
            print(f"   {name:18s} {a:6.0f} + {b:6.1f} us/vertex")
    print("2. deformation per creature (us): " + ", ".join(
        f"{'whale' if k else 'shark'} {n} mutable {'asm' if m else 'C'} {us:.0f}" for (k, m), (n, us) in sorted(c.deform.items()))
          + f"; per mutable vertex C {c.dvert(0):.1f}, asm {c.dvert(1):.1f}")
    print("2b. cull + shade + key (fit: us per call + us per triangle)")
    for meth, name in ((0, "C cull_shade"), (1, "k_cull")):
        if meth in c.cull:
            a, b = c.cull[meth]
            print(f"   {name:18s} {a:6.0f} + {b:6.1f} us/triangle")
    print("3. triangle fill (us per triangle): filler  real/CPU-only  pens  area  pixels  us  blitter polls/tri")
    run1 = any(r["_"] == "kscenedirty" for r in c.scene)     # m2k-*-r1: variants 4/5 = k_blit_list (dropped)
    names = {0: "blit_quad  ", 1: "k_blit_tri ", 2: "k_blit_list" if run1 else "k_blit_tri+guard"}
    for meth, real, dith, a, p, u, w in c.fill_rows:
        print(f"   {names[meth]} {'real' if real else 'CPU '} {'dither' if dith else 'flat  '} {a:4d} {p:6.1f} {u:7.0f}  {w:6.1f}")
    for (meth, real, dith), (a, b) in sorted(c.fill.items()):
        print(f"   fit {names[meth]} {'real' if real else 'CPU-only'} {'dither' if dith else 'flat'}: {a:.0f} us + {b:.2f} us/pixel")
    # scenes
    if not run1:
        VNAME[4] = "all kernels + guard band"; KERN[4] = dict(xform=2, deform=1, cull=1, fill=2)
    stats = {(r["lod"], r["fish"], r["var"]): r for r in c.scene if r["_"] == "kscenestat"}
    draws = {(r["lod"], r["fish"], r["var"]): r for r in c.scene if r["_"] == "kscenedraw"}
    lives = {(r["lod"], r["fish"], r["var"]): r for r in c.scene if r["_"] == "kscenelive"}
    over = [lives[k]["ticks"] * TICK / lives[k]["frames"] - draws[k]["ticks"] * TICK / draws[k]["frames"]
            for k in lives if k in draws]
    ov = sum(over) / len(over) if over else SWAP_US
    print(f"scenes: swap term = live minus draw-only, mean over the scenes: {ov / 1000:.1f} ms")
    print("   LOD fish variant                         tris  vis  pixels  pred draw ms (parts)  meas draw ms  pred fps  meas fps")
    for key in sorted(lives):
        lod, nf, var = key
        s = stats.get(key)
        if not s or not s["area"]:                       # the list variant keeps no pixel stats
            s2 = stats.get((lod, nf, 3)) or s
            s = dict(s, area=s2["area"], vis10=s2["vis10"])
        fishes_def = M2_SCENE3 if nf == 3 else [M2_SCENE3[0]] * 3 + M2_SCENE3[1:]
        if lod == 1:
            l1 = {"shark": (45, 36, 29), "dolphin": (87, 70, 50), "whale": (78, 62, 41)}
            fishes_def = [(n,) + l1[n] for n, _, _, _ in fishes_def]
        tris = sum(P for _, P, _, _ in fishes_def)
        vis_frac = s["vis10"] / 10.0 / s["tris"]
        fl = [(P, V, P * vis_frac, s["area"] * P / s["tris"], m) for _, P, V, m in fishes_def]
        pred, parts = c.frame(fl, KERN[var])
        md = draws[key]["ticks"] * TICK / draws[key]["frames"] / 1000
        mf = lives[key]["frames"] * 50.0 / lives[key]["ticks"]
        print(f"   L{lod}  {nf}   {VNAME[var]:30s} {s['tris']:4d} {s['vis10'] / 10:5.1f} {s['area']:6d}  {pred / 1000:6.1f} "
              f"({', '.join(f'{k} {v / 1000:.1f}' for k, v in parts.items())})  {md:6.1f}  {1e6 / (pred + ov):5.2f}  {mf:5.2f}")
    # budget for the default scene shape: 3 creatures with the shark/dolphin/whale split
    print("triangle budget, 3 creatures (shark/dolphin/whale split of D1), V = 0.8 P, 45 % visible, all kernels:")
    base_pix = None
    for key in stats:
        if key[0] == 2 and key[1] == 3 and stats[key]["area"]:
            base_pix = stats[key]["area"]
    base_pix = base_pix or 6000
    split = [23 / 106.0, 44 / 106.0, 39 / 106.0]
    for pix in (base_pix, 2 * base_pix):
        for fps in (8, 12):
            for rule, rl in ((1.0, "frame"), (0.7, "70 % rule")):
                limit = rule * 1e6 / fps
                out = []
                for var in (0, 4 if not run1 else 3):
                    best = 0
                    for P in range(6, 1500, 2):
                        fl = [(P * f, 0.8 * P * f, P * f * VISF, pix * f, 0.56 * P * f) for f in split]
                        dd, _ = c.frame(fl, KERN[var])
                        if dd + ov <= limit:
                            best = P
                    out.append(best)
                print(f"   {pix:5d} px {fps:2d} fps ({rl:9s} {limit / 1000:5.1f} ms incl. swap): C P <= {out[0]:4d} (~{out[0] * VISF:.0f} drawn), "
                      f"{VNAME[4 if not run1 else 3]} P <= {out[1]:4d} (~{out[1] * VISF:.0f} drawn)")


if __name__ == "__main__":
    if len(sys.argv) > 3 and sys.argv[1] == "--m2":
        m2_main(sys.argv[2], sys.argv[3])
    else:
        main()
