#!/usr/bin/env python3
"""Check an emulator KEYS log (atlantissaver KEYS, measurement build) against what each hotkey must do.

  tests/emu/check_keys.py build/emu/k13/atl-keys-k13.txt [build/emu/k13/atl-flicker-k13.txt]

The program presses real keys through input.device (src/main.c do_keys) and logs, per key, the settings and the
display state ("R key"), and KSTEP frames later what the screen showed ("R frame"). This script keeps its own model
of the documented keys (README / SPEC 3; independent of src/keys.c) and checks every step: the settings, the
creatures shown and ticked, the polygons and vertices drawn at the chosen level of detail, the pens in the
screen's colour map, the water copper list and swap, the help text pixels and window title, pause, the quit by
Esc and by a mouse click, and that no memory is lost. With a FLICKER log it also checks the memory round trip with
every hotkey between frames (R memtrip-keys). Exit status 0 = all checks pass.
"""
import re
import sys

COUNTS = {  # polygons, vertices per LOD (build/mesh/counts.txt, SPEC 5.2)
    "shark": [(97, 74), (48, 28), (24, 15), (10, 9)],
    "whale": [(161, 115), (82, 49), (39, 27), (16, 16)],
    "dolphin": [(181, 126), (91, 56), (46, 30), (16, 16)],
}

bad = []
checks = 0


def check(cond, msg):
    global checks
    checks += 1
    if not cond:
        bad.append(msg)


def parse(path):
    out = []
    for line in open(path, encoding="latin-1"):
        line = line.rstrip("\r\n")
        m = re.match(r"R (\S+) (.*)", line)
        if not m:
            continue
        kind, rest = m.groups()
        d = {}
        title = None
        if " title=" in rest:
            rest, title = rest.split(" title=", 1)
        for k, v in re.findall(r"(\w+)=(\S+)", rest):
            d[k] = v
        m2 = re.search(r"steps=\d+ of (\d+)", rest)      # the m5-r1 / r2 logs wrote "steps=N of M"
        if m2:
            d["of"] = m2.group(1)
        if title is not None:
            d["title"] = title
        out.append((kind, d))
    return out


def scene(n):
    """creatures shown and ticked for n (SPEC 3): sharks, dolphin from 2, mother whale from 3, baby at 7"""
    nsharks = 1 if n <= 3 else min(n - 2, 4)
    kinds = ["shark"] * nsharks + (["dolphin"] if n >= 2 else []) + (["whale"] if n >= 3 else []) + (["whale"] if n >= 7 else [])
    live = sum(1 << i for i in range(nsharks)) | (16 if n >= 2 else 0) | (32 if n >= 3 else 0) | (64 if n >= 7 else 0)
    return nsharks, kinds, live


def sums(kinds, k, lods):
    """every (polygons, vertices) of k of the kinds, each at one of lods"""
    res = set()

    def rec(i, left, p, v):
        if left == 0:
            res.add((p, v))
            return
        if i == len(kinds):
            return
        rec(i + 1, left, p, v)
        for L in lods:
            pp, vv = COUNTS[kinds[i]][L]
            rec(i + 1, left - 1, p + pp, v + vv)
    rec(0, k, 0, 0)
    return res


def main():
    recs = parse(sys.argv[1])
    v39 = "k13" not in sys.argv[1]       # the log of KS1.3 (graphics V34) or a V39+ Kickstart
    runs = [r for r in recs if r[0] == "keysrun"]
    check(len(runs) == 2, f"two KEYS runs logged, got {len(runs)}")
    # the state model, per run
    run = 0
    st = None
    last_key = None
    pal_seen = {}
    i = 0
    for kind, d in recs:
        if kind == "inject":
            if st is None:
                st = dict(count=3, lod=-1, pal=1, water=2 if v39 else 3, scroll=0, help=0, paused=0, full=run)
            code, qual = int(d["code"]), int(d["qual"])
            prev = dict(st)
            if int(d["class"]) == 2:          # a mouse click
                st["clicked"] = 1
                continue
            shift = qual != 0
            pad = {0x1D: 1, 0x1E: 2, 0x1F: 3, 0x2D: 4, 0x2E: 5, 0x2F: 6, 0x3D: 7}
            if 1 <= code <= 7 and not shift:
                st["count"] = code
            elif code in pad:
                st["count"] = pad[code]
            elif code in (0x0C, 0x1B, 0x5E):
                st["count"] = min(7, st["count"] + 1)
            elif code in (0x0B, 0x3A) and shift:
                st["help"] ^= 1
            elif code in (0x0B, 0x3A, 0x4A):
                st["count"] = max(1, st["count"] - 1)
            elif code == 0x28:
                st["lod"] = -1 if st["lod"] >= 3 else st["lod"] + 1
            elif code == 0x19:
                st["pal"] = (st["pal"] + 1) % 3
            elif code == 0x24:
                if v39:
                    st["water"] = 3 if st["water"] == 2 else 2
                elif st["water"] == 3:
                    st["water"], st["scroll"] = 2, 1
                else:
                    st["water"], st["scroll"] = 3, 0
            elif code in (0x25, 0x5F):
                st["help"] ^= 1
            elif code == 0x40:
                st["paused"] ^= 1
            elif code == 0x23:
                st["full"] ^= 1
            elif code in (0x45, 0x10):
                st["quit"] = 1
            last_key = (int(d["step"]), code, prev)
        elif kind == "key":
            step = int(d["step"]) - 1
            tag = f"run {run} step {step} key {last_key[1]:#x}"
            check(step == last_key[0], f"{tag}: logged step {step}, injected {last_key[0]}")
            for k, field in (("count", "count"), ("lod", "lod"), ("pal", "pal"), ("water", "water"), ("help", "help"),
                             ("paused", "paused"), ("full", "full")):
                check(int(d[field]) == st[k], f"{tag}: {field} {d[field]}, want {st[k]}")
            if not v39:
                check(int(d["scroll"]) == st["scroll"], f"{tag}: scroll {d['scroll']}, want {st['scroll']}")
            ns, kinds, live = scene(st["count"])
            check(int(d["shown"]) == st["count"], f"{tag}: {d['shown']} creatures shown, want {st['count']}")
            check(int(d["nsharks"]) == ns, f"{tag}: {d['nsharks']} sharks simulated, want {ns}")
            check(int(d["live"]) == live, f"{tag}: ticked mask {d['live']}, want {live}")
            check(int(d["cfglod"]) == st["lod"], f"{tag}: renderer LOD {d['cfglod']}, want {st['lod']}")
            pal_seen.setdefault(st["pal"], set()).add((d["pen1"], d["pen8"]))
            if st["full"]:
                check(d["hw1"] == d["pen1"] and d["hw8"] == d["pen8"], f"{tag}: screen colours {d['hw1']} {d['hw8']} != pens {d['pen1']} {d['pen8']}")
                cop = int(d["cop"])
                if st["water"] == 3:
                    check(0 < cop <= 2 * 9 + 2, f"{tag}: water 3 has {cop} copper instructions (9 changes)")
                else:
                    check(cop >= 2 * 97, f"{tag}: water 2 has {cop} copper instructions (97 changes)")
                check(int(d["swap"]) == (1 if v39 else st["scroll"]), f"{tag}: swap {d['swap']} (1 = ScrollVPort)")
            st["key_ticks"] = int(d["ticks"])
        elif kind == "frame":
            step = int(d["step"])
            tag = f"run {run} frame after step {step}"
            ns, kinds, live = scene(st["count"])
            cr, polys, verts = int(d["creatures"]), int(d["polys"]), int(d["verts"])
            check(cr <= st["count"], f"{tag}: {cr} creatures drawn, at most {st['count']}")
            lods = [2, 3] if st["lod"] < 0 else [st["lod"]]
            check((polys, verts) in sums(kinds, cr, lods),
                  f"{tag}: {polys} polygons {verts} vertices are not {cr} of {kinds} at LOD {lods}")
            if int(d["full"]):
                if "textleft" in d:
                    check(int(d["textleft"]) == 0, f"{tag}: {d['textleft']} text pixels left of x 8 (a line wrapped)")
                if st["help"]:
                    check(int(d["helptext"]) > 200, f"{tag}: help on but {d['helptext']} text pixels")
                else:
                    check(int(d["helptext"]) == 0, f"{tag}: help off but {d['helptext']} text pixels")
            else:
                t = d.get("title", "")
                check(t.startswith("Atlantissaver"), f"{tag}: window title '{t}'")
                if st["help"]:
                    check("1-7 +- creatures" in t, f"{tag}: help on, title '{t}'")
                else:
                    check("1-7 +- creatures" not in t, f"{tag}: help off, title '{t}'")
            if st["paused"]:
                check(int(d["ticks"]) == st["key_ticks"], f"{tag}: paused but the sim ticked ({st['key_ticks']} -> {d['ticks']})")
            elif last_key and last_key[1] == 0x40:
                check(int(d["ticks"]) > st["key_ticks"], f"{tag}: resumed but the sim did not tick")
        elif kind == "keysrun":
            tag = f"run {run}"
            check(int(d["ok"]) == 1, f"{tag}: the run failed (display)")
            check(int(d["steps"]) == int(d["of"]), f"{tag}: {d['steps']} of {d['of']} steps done")
            want_quit = 2 if run == 1 else 1
            check(int(d["quit"]) == want_quit, f"{tag}: quit reason {d['quit']}, want {want_quit} (1 key, 2 click)")
            check(int(d["any"]) == 0 and int(d["chip"]) == 0, f"{tag}: memory not returned: {d['any']} bytes, chip {d['chip']}")
            run += 1
            st = None
    # every palette style gave its own pens, and the same style the same pens
    for p, s in pal_seen.items():
        check(len(s) == 1, f"palette {p}: more than one pen set {sorted(s)}")
    check(len({next(iter(s)) for s in pal_seen.values()}) == len(pal_seen) == 3, f"palette styles seen {sorted(pal_seen)}")
    if len(sys.argv) > 2:
        mk = [d for k, d in parse(sys.argv[2]) if k == "memtrip-keys"]
        check(len(mk) == 1, "FLICKER log has one memtrip-keys line")
        for d in mk:
            check(int(d["any"]) == 0 and int(d["chip"]) == 0, f"memtrip with every hotkey: {d['any']} bytes, chip {d['chip']} not returned")
            check(int(d["keys"]) == 21, f"memtrip-keys pressed {d['keys']} keys")
    for b in bad:
        print("FAIL:", b)
    print(f"check_keys: {checks} checks, {len(bad)} failed ({'V39+' if v39 else 'below V39'})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
