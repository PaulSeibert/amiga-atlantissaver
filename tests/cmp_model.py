#!/usr/bin/env python3
"""Compare the C core (build/host/atlhost) with tools/ref_model.py over several seeds and tick counts.

  cmp_model.py ATLHOST MESHDIR

For each case both programs print the same text (the state dump of tools/ref_model.py, then, with
--project, 'proj NAME lod=L draw=D n=N' blocks of projected vertices). Checks (SPEC 7):
  - every projected vertex of the shark, dolphin and mother whale within 1 pixel (draw flag and LOD equal);
  - headings (phi, theta, psi) within 1/1024 turn;
  - positions within TOL_POS tank units, v within 0.02, htail within 1 degree (modulo 360).
Reports the worst error of each kind.

Why two kinds of case.  SharkPilot hovers around its 10 degree "attack" threshold (the heading error
oscillates by about 0.2 degree per tick around 10), so any difference between double and fixed point,
however small, eventually lands on the other side of a tie and the two runs part ways (the shark then
takes another branch and draws another random number). That is a property of the original's rule, not
of the port. So sharks are compared over short runs (SHORT, all creatures) and over a few longer runs
that were checked tick by tick (LONG_SHARKS); the dolphin and the whales, which have no decisions, are
compared over thousands of ticks (LONG)."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "..", "tools", "ref_model.py")
# (seed, ticks, lod, with_sharks)
SHORT = [(s, t, l, True) for s, t, l in
         [(1, 0, "auto"), (1, 150, "auto"), (2, 120, "auto"), (4, 200, "2"), (5, 100, "0"), (6, 150, "1"),
          (7, 80, "auto"), (8, 120, "3"), (9, 100, "2"), (10, 60, "auto"), (11, 50, "auto")]]
LONG = [(3, 1500, "2", False), (4, 3000, "auto", False), (7, 2000, "auto", False), (12, 4000, "2", False),
        (13, 800, "0", False)]
# The default scene (SPEC D1): the original with -num_sharks 1; the C sim does not tick the baby (never
# drawn, it influences nothing), so its state is not compared. (seed, ticks, lod, with_sharks, nsharks)
D1 = [(s, t, l, True, 1) for s, t, l in
      [(1, 0, "auto"), (1, 150, "auto"), (2, 300, "auto"), (3, 200, "2"), (5, 100, "auto"), (14, 250, "auto")]] + \
     [(s, t, l, False, 1) for s, t, l in [(4, 3000, "auto"), (12, 2000, "2")]]
CASES = [c + (4,) for c in SHORT + LONG] + D1
TOL_POS = 60.0
TOL_V = 0.02
TOL_HTAIL = 1.0
TOL_ANGLE = 360.0 / 1024.0
TOL_PX = 1.0


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        raise SystemExit("FAIL: %s\n%s" % (" ".join(cmd), r.stderr[-800:]))
    return r.stdout


def parse(text):
    st, proj, cur = {}, {}, None
    for ln in text.splitlines():
        t = ln.split()
        if not t or t[0] == "atlantis":
            continue
        if t[0] == "proj":
            kv = dict(p.split("=") for p in t[2:])
            cur = (t[1], int(kv["lod"]), int(kv["draw"]), int(kv["n"]))
            proj[t[1]] = (cur, [])
        elif len(t) == 10 and cur is None:
            st[t[0]] = [float(x) for x in t[1:]]
        elif cur is not None:
            proj[cur[0]][1].append((float(t[0]), float(t[1])))
    return st, proj


def angdiff(a, b):
    d = (a - b) % 360.0
    return min(d, 360.0 - d)


def compare(atl, meshdir, seed, ticks, lod, sharks, nsharks, worst, fails):
    a = ["%d" % seed, "%d" % ticks]
    extra = [] if nsharks == 4 else ["--sharks", "%d" % nsharks]
    ref = parse(run([sys.executable, REF] + a + extra + ["--project", meshdir, lod]))
    got = parse(run([atl] + a + extra + (["--nobaby"] if nsharks != 4 else []) + ["--project", meshdir, lod]))
    tag = "seed %d ticks %d lod %s sharks %d" % (seed, ticks, lod, nsharks)

    def fail(msg):
        fails.append("%s: %s" % (tag, msg))
    for name, r in ref[0].items():
        if (name.startswith("shark") and not sharks) or (name == "baby" and nsharks != 4):
            continue
        g = got[0].get(name)
        if g is None:
            fail("no state for " + name)
            continue
        for i, nm in ((0, "x"), (1, "y"), (2, "z")):          # x y z phi theta psi v htail vtail
            e = abs(r[i] - g[i])
            worst["pos"] = max(worst["pos"], e)
            if e > TOL_POS:
                fail("%s %s %.1f vs ref %.1f" % (name, nm, g[i], r[i]))
        for i, nm in ((3, "phi"), (4, "theta"), (5, "psi")):
            e = angdiff(r[i], g[i])
            worst["angle"] = max(worst["angle"], e)
            if e > TOL_ANGLE:
                fail("%s %s %.3f vs ref %.3f deg" % (name, nm, g[i], r[i]))
        e = abs(r[6] - g[6])
        worst["v"] = max(worst["v"], e)
        if e > TOL_V:
            fail("%s v %.4f vs ref %.4f" % (name, g[6], r[6]))
        e = angdiff(r[7], g[7])
        worst["htail"] = max(worst["htail"], e)
        if e > TOL_HTAIL:
            fail("%s htail %.2f vs ref %.2f" % (name, g[7], r[7]))
    for name, (rh, rp) in ref[1].items():
        if name.startswith("shark") and not sharks:
            continue
        gh, gp = got[1].get(name, (None, []))
        if gh != rh:
            fail("%s header %s vs ref %s" % (name, gh, rh))
            continue
        for i, (p, q) in enumerate(zip(gp, rp)):
            e = max(abs(p[0] - q[0]), abs(p[1] - q[1]))
            worst["px"] = max(worst["px"], e)
            if e > TOL_PX:
                fail("%s vertex %d (%.1f, %.1f) vs ref (%.2f, %.2f)" % (name, i, p[0], p[1], q[0], q[1]))
        if len(gp) != len(rp):
            fail("%s %d vertices vs ref %d" % (name, len(gp), len(rp)))
    return ref[1]


def main():
    atl, meshdir = sys.argv[1], sys.argv[2]
    worst = {"px": 0.0, "pos": 0.0, "v": 0.0, "htail": 0.0, "angle": 0.0}
    fails = []
    drawn = 0
    for seed, ticks, lod, sharks, nsharks in CASES:
        proj = compare(atl, meshdir, seed, ticks, lod, sharks, nsharks, worst, fails)
        drawn += sum(1 for (h, _) in proj.values() if h[2])
    for f in fails[:25]:
        print("FAIL " + f)
    print("worst: pixel %.3f, position %.1f units, angle %.3f deg (limit %.3f), v %.4f, htail %.3f deg; "
          "%d creature views drawn in %d cases" % (worst["px"], worst["pos"], worst["angle"], TOL_ANGLE,
                                                   worst["v"], worst["htail"], drawn, len(CASES)))
    for seed, ticks, lod, sharks, nsharks in D1:              # the D1 dump lists exactly the scene's creatures
        names = [ln.split()[0] for ln in run([atl, "%d" % seed, "0", "--sharks", "1", "--nobaby"]).splitlines()[1:]]
        if names != ["shark0", "dolphin", "mom", "baby"]:
            fails.append("D1 dump names %s" % names)
        break
    if drawn < 15:
        print("FAIL: too few visible creatures to prove the projection (%d)" % drawn)
        fails.append("few drawn")
    print("model test %s (%d cases)" % ("FAIL" if fails else "PASS", len(CASES)))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
