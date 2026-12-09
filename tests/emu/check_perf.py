#!/usr/bin/env python3
"""Emulator perf gate (M5): the frame rates of a WinUAE run against tests/emu/perf_live.txt.

  tests/emu/check_perf.py RESULTDIR TAG          e.g. build/emu/k13 k13

Reads atl-flicker-TAG.txt ("R live", the saver as it runs: full screen, sim in real time, swap every frame) and
atl-bench-TAG.txt ("R realloop", "R render"), and checks each line of the threshold file for TAG:
  TAG live    SCENE  MIN_FPS     the live scene at the default water and swap (FLICKER pass of the scene)
  TAG loop    SCENE  POSED MIN   BENCH real loop with the 68000 kernels (posed 1 = all three creatures in view)
  TAG render  CASE   MIN_FPS     BENCH render-only case (0 = L2 blitter)
A threshold is raised in the commit that earns it, so this check is red on the run before. Exit 0 = all pass.
"""
import os
import re
import sys


def rlines(path, kind):
    out = []
    if not os.path.exists(path):
        return out
    for line in open(path, encoding="latin-1"):
        m = re.match(r"R %s (.*)" % kind, line.strip())
        if m:
            out.append(dict(re.findall(r"(\w+)=(-?\d+)", m.group(1))))
    return out


def fps(d):
    return int(d["frames"]) * 50.0 / max(1, int(d["ticks"]))


def main():
    rdir, tag = sys.argv[1], sys.argv[2]
    here = os.path.dirname(os.path.abspath(__file__))
    live = rlines(os.path.join(rdir, f"atl-flicker-{tag}.txt"), "live")
    loop = rlines(os.path.join(rdir, f"atl-bench-{tag}.txt"), "realloop")
    rend = rlines(os.path.join(rdir, f"atl-bench-{tag}.txt"), "render")
    bad = n = 0
    for line in open(os.path.join(here, "perf_live.txt")):
        f = line.split("#")[0].split()
        if not f or f[0] != tag:
            continue
        n += 1
        if f[1] == "live":
            scene, want = f[2], float(f[3])
            # the first pass of the scene is the default one (FLICKER passes 0..2); M4-order / M3 passes come later
            got = [fps(d) for d in live if d["scene"] == scene]
            val = got[0] if got else None
        elif f[1] == "loop":
            scene, posed, want = f[2], f[3], float(f[4])
            got = [fps(d) for d in loop if d["scene"] == scene and d["posed"] == posed and d["asm"] == "1"]
            val = got[0] if got else None
            scene = f"{scene} posed {posed}"
        else:
            case, want = f[2], float(f[3])
            got = [fps(d) for d in rend if d["case"] == case]
            val = got[0] if got else None
            scene = f"case {case}"
        ok = val is not None and val >= want
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {tag} {f[1]:6s} {scene:14s} {('%.2f' % val) if val is not None else 'missing':>8s} fps (min {want})")
    print(f"check_perf {tag}: {n} checks, {bad} failed")
    return 1 if bad or not n else 0


if __name__ == "__main__":
    sys.exit(main())
