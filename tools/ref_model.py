#!/usr/bin/env python3
"""Float reference model of the original "atlantis" swim and steering (SPEC 5.6, 7).

  ref_model.py SEED TICKS [--scale S]   -> deterministic text dump after TICKS ticks on stdout

A plain-Python (double precision) port of the maths in the original xscreensaver sources
(swim.c SharkPilot / SharkMiss / WhalePilot, atlantis.c InitFishs, and the htail / vtail /
segN / pitch / chomp expressions of DrawShark, DrawWhale, DrawDolphin).  The C port for the
Amiga (src/sim.c, src/deform.c) is proved against this file's dump.

Differences from the original, all deliberate and listed here:

1. RANDOM NUMBERS.  The original calls random() through NRAND / LRAND / frand.  Here every random
   number comes from one 31-bit linear congruential generator (the same one Rubik's reference
   model uses), so a seeded run is reproducible and a C port can match it bit for bit:

       state' = (state * 1103515245 + 12345) & 0x7FFFFFFF        (LCG_A, LCG_C, LCG_MASK)
       output = state' >> 8                                       (LCG_SHIFT; 23 bits, 0..8388607)
       Lcg(seed): state = seed & 0x7FFFFFFF
       NRAND(n)  = output % n
       LRAND()   = output
       frand(f)  = f * output / 8388608.0                         (0 <= result < f)

   The draw ORDER is part of the contract: InitFishs draws, per shark, x, y, z, psi; then
   whaledir; then the dolphin (offset, v, htail, loop_scale); then the mother whale (offset, v,
   htail, loop_scale); then the baby's htail.  During a tick, the only draws are in SharkPilot
   (see 3), one per shark per tick at most, in shark order 0..3.

2. 1/50 s TICKS (SPEC 5.6).  The original advances once per 25 ms frame (40 fps).  A tick is
   20 ms, so every per-frame increment is multiplied by `scale` (default 0.8): angle steps, speed
   changes, positions, the htail decrement and the vtail smoothing factor.  Thresholds
   (10 and 45 degree heading windows, the 0.25 degree pitch dead band, speed limits, sharksize)
   are not scaled.  With scale = 1.0 the model is the original, frame for frame.
   * htail keeps the original's integer truncation per FRAME, then scales it:
     htail' = fmod(htail - scale * (int)(5 * tail_speed_scale * v), 360) (C remainder, sign of the
     dividend kept, so htail may be negative; sin() does not care).  Sharks pass tail_speed_scale
     1.0: DrawShark uses (int)(5 * v) and ignores the field.
   * dtheta is stored in per-ORIGINAL-FRAME units ((theta - thetal) / scale) so the tail-flick
     amplitude segup = thrash * vtail does not shrink at 50 Hz.
   * The two random events are drawn with integer thresholds so their rate per real second is
     the original's: wander flip  = nrand(10000) < round(100 * scale)   (original: NRAND(100) > 98,
     i.e. 1 in 100 per frame; the spec's "about 2 percent" is wrong), spurt start =
     nrand(10000) < round(25 * scale) (original: !NRAND(400)).  The draw happens whenever the
     original evaluates its NRAND, so the stream order is the original's.

3. Source quirks kept on purpose: `sign` starts at 0 (calloc) so a wandering shark turns -1 degree
   per frame until its first flip, and afterwards +1 degree for ever (the flip toggles between -1
   and 1, but the turn uses `sign ? 1 : -1`, which is +1 for both); psi of the whales is never
   wrapped; RAD = 57.295 and RRAD = 0.01745 are the original's rounded constants; dolphin
   v = 5 + frand(2) is 5..7 although the source comment says "5 +- 1".

4. Float width.  The original uses C float (32 bit) and the C library's sin / cos / atan; this
   model uses doubles.  Agreement to well under a pixel is expected; bit equality with the
   original is not claimed.  The Amiga port is compared against THIS model, not the original.

5. Speed noise (added with the C port).  A shark's v moves in steps of 0.16 / 0.04 per tick and is
   compared with 1.0, 3.0 and 5.0 and truncated in int(5 * v) for the tail phase.  In double (and
   float) arithmetic 1.04 - 0.04 is 1.0000000000000002, so whether `v > 1.0` or `int(5 * v) == 8`
   holds depends on rounding noise that fixed point does not have.  v is therefore rounded to 9
   decimals after every change and int() adds 1e-6, which gives what the exact decimal arithmetic
   would give (and what the fixed-point port computes).
"""
import math
import sys

RAD = 57.295
RRAD = 0.01745
LCG_A, LCG_C, LCG_MASK, LCG_SHIFT = 1103515245, 12345, 0x7FFFFFFF, 8

NUM_SHARKS = 4
SHARKSPEED = 100
SHARKSIZE = 6000
WHALESPEED = 250
DOLPHIN_CHOMP = 100


class Lcg:
    def __init__(self, seed):
        self.state = seed & LCG_MASK

    def next(self):
        self.state = (self.state * LCG_A + LCG_C) & LCG_MASK
        return self.state >> LCG_SHIFT

    def nrand(self, n):
        return self.next() % n

    def frand(self, f):
        return f * self.next() / 8388608.0


class Fish:
    def __init__(self, x=0.0, y=0.0, z=0.0, phi=0.0, theta=0.0, psi=0.0, v=0.0, htail=0.0,
                 vtail=0.0, tail_speed_scale=0.0, loop_scale=0.0, dtheta=0.0, spurt=0, attack=0, sign=0):
        self.x, self.y, self.z = x, y, z
        self.phi, self.theta, self.psi = phi, theta, psi
        self.v = v
        self.htail, self.vtail = htail, vtail
        self.tail_speed_scale, self.loop_scale = tail_speed_scale, loop_scale
        self.dtheta = dtheta
        self.spurt, self.attack, self.sign = spurt, attack, sign


# ----------------------------------------------------------------------------- deformation
def htail_step(htail, v, tail_speed_scale, scale=1.0):
    ts = 1.0 if tail_speed_scale == 0.0 else tail_speed_scale
    return math.fmod(htail - scale * int(5 * ts * v + 1e-6), 360.0)


def shark_segs(htail, v):
    """X offsets (seg1..seg4) of the four shark groups."""
    thrash = 50 * v
    return (0.6 * thrash * math.sin(htail * RRAD),
            1.8 * thrash * math.sin((htail + 45) * RRAD),
            3 * thrash * math.sin((htail + 90) * RRAD),
            4 * thrash * math.sin((htail + 110) * RRAD))


def shark_segup(v, vtail):
    return 50 * v * vtail


def shark_chomp(v):
    return -(v - 2) * 200 if v > 2 else 0.0


def whale_segs(htail, v):
    """seg0..seg7 (Y offsets) of the whale."""
    thrash = 70 * v
    mult = (1.5, 2.5, 3.7, 4.8, 6, 6.5, 6.5, 6.5)
    phase = (0, 10, 15, 23, 28, 35, 40, 55)
    return tuple(m * thrash * math.sin((htail + p) * RRAD) for m, p in zip(mult, phase))


def whale_pitch(htail, v):
    return v * math.sin((htail - 160) * RRAD)


def whale_chomp(v):
    return -(v - 2) * 200 if v > 2 else 0.0


def dolphin_segs(htail, v):
    """seg0..seg7 (Y offsets) of the dolphin; seg3 repeats seg0 (multiplier 1, phase 0)."""
    thrash = 70 * v
    mult = (1, 2, 3, 1, 4, 4.5, 5, 6)
    phase = (0, 4, 6, 0, 10, 15, 20, 30)
    return tuple(m * thrash * math.sin((htail + p) * RRAD) for m, p in zip(mult, phase))


def dolphin_pitch(htail, v):
    return v * math.sin((htail + 180) * RRAD)


# ----------------------------------------------------------------------------- pilots
def shark_pilot(f, rng, sharkspeed=SHARKSPEED, scale=1.0):
    step = 0.5 * scale
    X, Y, Z = 60000.0 - f.x, 0.0 - f.y, 0.0 - f.z
    thetal = f.theta
    horiz = math.sqrt(X * X + Y * Y)
    if horiz == 0.0:
        ttheta = RAD * (math.copysign(math.pi / 2, Z) if Z != 0.0 else 0.0)
    else:
        ttheta = RAD * math.atan(Z / horiz)
    if ttheta > f.theta + 0.25:
        f.theta += step
    elif ttheta < f.theta - 0.25:
        f.theta -= step
    f.theta = max(-90.0, min(90.0, f.theta))
    f.dtheta = (f.theta - thetal) / scale

    tpsi = RAD * math.atan2(Y, X)
    f.attack = 0
    if abs(tpsi - f.psi) < 10.0:
        f.attack = 1
    elif abs(tpsi - f.psi) < 45.0:
        if f.psi > tpsi:
            f.psi -= step
            if f.psi < -180.0:
                f.psi += 360.0
        elif f.psi < tpsi:
            f.psi += step
            if f.psi > 180.0:
                f.psi -= 360.0
    else:
        if rng.nrand(10000) < int(round(100 * scale)):
            f.sign = 1 if f.sign < 0 else -1
        f.psi += (1.0 if f.sign else -1.0) * scale
        if f.psi > 180.0:
            f.psi -= 360.0
        if f.psi < -180.0:
            f.psi += 360.0

    if f.attack:
        if f.v < 1.1:
            f.spurt = 1
        if f.spurt:
            f.v += 0.2 * scale
        if f.v > 5.0:
            f.spurt = 0
        if f.v > 1.0 and not f.spurt:
            f.v -= 0.2 * scale
    else:
        if rng.nrand(10000) < int(round(25 * scale)) and not f.spurt:
            f.spurt = 1
        if f.spurt:
            f.v += 0.05 * scale
        if f.v > 3.0:
            f.spurt = 0
        if f.v > 1.0 and not f.spurt:
            f.v -= 0.05 * scale

    f.v = round(f.v, 9)                  # see the module docstring, item 5
    k = sharkspeed * scale * f.v
    f.x += k * math.cos(f.psi / RAD) * math.cos(f.theta / RAD)
    f.y += k * math.sin(f.psi / RAD) * math.cos(f.theta / RAD)
    f.z += k * math.sin(f.theta / RAD)


def shark_miss(fishes, i, sharksize=SHARKSIZE, scale=1.0):
    me = fishes[i]
    for j, o in enumerate(fishes):
        if j == i:
            continue
        X, Y, Z = o.x - me.x, o.y - me.y, o.z - me.z
        R = math.sqrt(X * X + Y * Y + Z * Z)
        thetal = me.theta
        if R < sharksize:
            if Z > 0.0:
                me.theta -= 1.0 * scale
            else:
                me.theta += 1.0 * scale
        me.dtheta += (me.theta - thetal) / scale


def whale_pilot(f, whalespeed=WHALESPEED, whaledir=False, scale=1.0):
    tss = 1.0 / (1.0 if f.loop_scale == 0.0 else f.loop_scale)
    f.psi += tss * (-0.5 if whaledir else 0.5) * scale
    f.phi = -20.0 if whaledir else 20.0
    f.theta = 0.0
    k = whalespeed * scale * f.v
    f.x += k * math.cos(f.psi / RAD) * math.cos(f.theta / RAD)
    f.y += k * math.sin(f.psi / RAD) * math.cos(f.theta / RAD)
    f.z += k * math.sin(f.theta / RAD)


# ----------------------------------------------------------------------------- scene
class Sim:
    """InitFishs state plus tick().  Draw order of the original: Animate (pilots), then draw
    (which updates htail and, for sharks, vtail)."""

    def __init__(self, seed, scale=0.8, num_sharks=NUM_SHARKS):
        self.seed, self.scale, self.ticks = seed, scale, 0
        self.rng = r = Lcg(seed)
        self.sharkspeed, self.whalespeed, self.sharksize = SHARKSPEED, WHALESPEED, SHARKSIZE
        self.sharks = []
        for _ in range(num_sharks):
            f = Fish()
            f.x = 70000.0 + r.nrand(self.sharksize)
            f.y = float(r.nrand(self.sharksize))
            f.z = float(r.nrand(self.sharksize))
            f.psi = r.nrand(360) - 180.0
            f.v = 1.0
            self.sharks.append(f)
        self.whaledir = bool(r.next() & 1)
        psi0 = 90.0 if self.whaledir else -90.0
        off = r.nrand(20000) - 10000
        d = self.dolph = Fish(x=30000.0, y=float(off), z=float(off), phi=-20.0, theta=0.0, psi=psi0)
        d.v = 5.0 + r.frand(2.0)
        d.tail_speed_scale = 0.5
        d.htail = float(r.nrand(360))
        d.loop_scale = 1.0 + r.frand(0.5)
        off = r.nrand(40000) - 20000
        m = self.mom = Fish(x=70000.0, y=float(off), z=float(off), phi=-20.0, theta=0.0, psi=psi0)
        m.v = 2.5 + r.frand(1.0)
        m.tail_speed_scale = 1.0 / 3.0
        m.htail = float(r.nrand(360))
        m.loop_scale = 1.0 + r.frand(0.5)
        b = self.baby = Fish(x=m.x - 10000.0, y=m.y - 2000.0, z=m.z - 2000.0, phi=m.phi, theta=m.theta, psi=m.psi)
        b.v = m.v
        b.tail_speed_scale = 1.0
        b.htail = float(r.nrand(360))
        b.loop_scale = m.loop_scale

    def tick(self):
        s = self.scale
        for i, f in enumerate(self.sharks):
            shark_pilot(f, self.rng, self.sharkspeed, s)
            shark_miss(self.sharks, i, self.sharksize, s)
        for f in (self.dolph, self.mom, self.baby):
            whale_pilot(f, self.whalespeed, self.whaledir, s)
        for f in self.sharks:  # DrawShark: htail, then vtail smoothed toward the turn rate
            f.htail = htail_step(f.htail, f.v, 1.0, s)
            f.vtail += (f.dtheta - f.vtail) * 0.1 * s
            f.vtail = max(-0.5, min(0.5, f.vtail))
        for f in (self.dolph, self.mom, self.baby):
            f.htail = htail_step(f.htail, f.v, f.tail_speed_scale, s)
        self.ticks += 1

    def creatures(self):
        names = ["shark%d" % i for i in range(len(self.sharks))] + ["dolphin", "mom", "baby"]
        return list(zip(names, self.sharks + [self.dolph, self.mom, self.baby]))

    def dump(self):
        out = ["atlantis seed=%d ticks=%d scale=%g" % (self.seed, self.ticks, self.scale)]
        for name, f in self.creatures():
            out.append("%-7s %.3f %.3f %.3f %.4f %.4f %.4f %.4f %.3f %.4f" % (
                name, f.x, f.y, f.z, f.phi, f.theta, f.psi, f.v, f.htail, f.vtail))
        return "\n".join(out) + "\n"


# ----------------------------------------------------------------------------- camera and projection
# The original's view (atlantis.c reshape): gluPerspective(400.0, w/h, 1.0, 2000000.0) with an identity
# model-view matrix: the camera is at the origin looking down -z, fovy 400 degrees acts as 40 degrees
# (tan(200 deg) = tan(20 deg)), so the focal length is cot(200 deg) * (h / 2) = 274.75 pixels on a
# 320 x 200 screen with square pixels, centre (160, 100).  FishTransform (swim.c) is
# translate(y, z, -x) * rotate(-psi, y) * rotate(theta, x) * rotate(-phi, z), applied after the
# creature's own Draw transform (the static part is baked into the Amiga meshes, tools/mkmesh.py BAKE;
# the pitch rotation of whale and dolphin stays dynamic).  Camera space here is X right, Y up, depth
# D = -z_gl = x_fish - z.
FOCAL_PX = 100.0 / math.tan(math.radians(200.0))
CX, CY = 160, 100
DEPTH_MAX = 520000.0     # tank units: the Amiga holds depth in 16-bit units of 16 tank units
NEAR_MARGIN = 8800.0     # the nearest vertex must be this far in front of the camera (16 units per camera
                         # unit, and the Amiga projection needs a camera depth of at least 552 units)
LOD_FAR_PX = 20          # L3 when the body is shorter than this many pixels
DEFAULT_LOD = 2
KIND_OF = {"shark": "shark", "dolphin": "dolphin", "mom": "whale", "baby": "whale"}


def _rot(axis, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    if axis == 0:
        return [[1, 0, 0], [0, c, -s], [0, s, c]]
    if axis == 1:
        return [[c, 0, s], [0, 1, 0], [-s, 0, c]]
    return [[c, -s, 0], [s, c, 0], [0, 0, 1]]


def _mm(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def creature_terms(kind, f):
    """Group offsets by term name (the names the groups in the mesh JSON use)."""
    if kind == "shark":
        t = {"seg%d" % (i + 1): v for i, v in enumerate(shark_segs(f.htail, f.v))}
        t["segup"] = shark_segup(f.v, f.vtail)
        t["chomp"] = shark_chomp(f.v)
    elif kind == "whale":
        t = {"seg%d" % i: v for i, v in enumerate(whale_segs(f.htail, f.v))}
        t["chomp"] = whale_chomp(f.v)
    else:
        t = {"seg%d" % i: v for i, v in enumerate(dolphin_segs(f.htail, f.v))}
        t["chomp"] = float(DOLPHIN_CHOMP)
    return t


def creature_pitch(kind, f):
    if kind == "whale":
        return whale_pitch(f.htail, f.v)
    if kind == "dolphin":
        return dolphin_pitch(f.htail, f.v)
    return 0.0


def project_vertices(info, lod, terms, pitch_deg, f, focal=FOCAL_PX):
    """Deform, bake, pitch, place and project every vertex of one LOD of a creature (mesh JSON entry):
    returns [(sx, sy, depth)] as floats (sx, sy in pixels, y down)."""
    lv = info["lods"][lod]
    d, o = info["bake"]["d"], info["bake"]["o"]
    raw = [list(v["p"]) for v in lv["vertices"]]
    for g in lv["groups"]:
        a = "xyz".index(g["axis"])
        for i in g["vertices"]:
            raw[i][a] += g["mult"] * terms[g["term"]]
    r = _mm(_mm(_rot(1, -f.psi), _rot(0, f.theta)), _rot(2, -f.phi))
    r = _mm(r, _rot(0, pitch_deg))
    out = []
    for p in raw:
        b = [d[a] * p[a] + o[a] for a in range(3)]
        cam = [sum(r[i][k] * b[k] for k in range(3)) for i in range(3)]
        X, Y, D = f.y + cam[0], f.z + cam[1], f.x - cam[2]
        out.append((CX + focal * X / D, CY - focal * Y / D, D))
    return out


def creature_visible(x, y, z, radius, focal=FOCAL_PX):
    """Is the creature (bounding sphere of `radius` around its origin) worth drawing?  In front by
    NEAR_MARGIN, within the 16-bit depth range, and its bounding circle touches the 320 x 200 screen."""
    if x - radius < NEAR_MARGIN or x > DEPTH_MAX:
        return False
    return (abs(y) - radius) * focal <= x * CX and (abs(z) - radius) * focal <= x * CY


def lod_for(bodylen, depth, fixed=None, focal=275.0):
    """Fixed level, or L2 normally and L3 once the body is under LOD_FAR_PX pixels long (the Amiga
    uses a focal length of 275 for this rule)."""
    if fixed is not None:
        return fixed
    return 3 if bodylen * focal < LOD_FAR_PX * depth else DEFAULT_LOD


def baked_extent(info):
    """(longest side of the baked L0 bounding box, largest distance from the origin) in tank units."""
    d, o = info["bake"]["d"], info["bake"]["o"]
    pts = [[d[a] * v["p"][a] + o[a] for a in range(3)] for v in info["lods"][0]["vertices"]]
    side = max(max(p[a] for p in pts) - min(p[a] for p in pts) for a in range(3))
    return side, max(math.sqrt(sum(c * c for c in p)) for p in pts)


def projection_dump(sim, meshdir, lod_arg, names=("shark0", "dolphin", "mom")):
    """Text block of the projected vertices of the shown creatures, in the format the C REPORT prints:
    'proj NAME lod=L draw=0|1 n=N' then N lines 'sx sy' (floats here, integers on the Amiga)."""
    import json
    infos = {}
    for kn in ("shark", "whale", "dolphin"):
        with open("%s/%s.json" % (meshdir, kn)) as fh:
            infos[kn] = json.load(fh)
    out = []
    byname = dict(sim.creatures())
    for nm in names:
        f = byname[nm]
        kind = KIND_OF["shark" if nm.startswith("shark") else nm]
        info = infos[kind]
        body, rad = baked_extent(info)
        rad = int(round(rad)) + 1
        body = int(round(body))
        lod = lod_for(body, f.x, None if lod_arg == "auto" else int(lod_arg))
        vis = creature_visible(f.x, f.y, f.z, rad)
        if not vis:
            out.append("proj %s lod=%d draw=0 n=0" % (nm, lod))
            continue
        pts = project_vertices(info, lod, creature_terms(kind, f), creature_pitch(kind, f), f, 275.0)
        out.append("proj %s lod=%d draw=1 n=%d" % (nm, lod, len(pts)))
        out.extend("%.3f %.3f" % (p[0], p[1]) for p in pts)
    return "\n".join(out) + "\n"


def main(argv):
    args = argv[1:]
    scale = 0.8
    meshdir = lod_arg = None
    nsharks = NUM_SHARKS
    if "--sharks" in args:                       # the original's -num_sharks (1..4)
        i = args.index("--sharks")
        nsharks = int(args[i + 1])
        del args[i:i + 2]
    if "--scale" in args:
        i = args.index("--scale")
        scale = float(args[i + 1])
        del args[i:i + 2]
    if "--project" in args:                      # --project MESHDIR LOD (0..3 or auto)
        i = args.index("--project")
        meshdir, lod_arg = args[i + 1], args[i + 2]
        del args[i:i + 3]
    if len(args) != 2:
        raise SystemExit("usage: ref_model.py SEED TICKS [--scale S] [--sharks N] [--project MESHDIR LOD]")
    s = Sim(int(args[0]), scale, nsharks)
    for _ in range(int(args[1])):
        s.tick()
    sys.stdout.write(s.dump())
    if meshdir:
        sys.stdout.write(projection_dump(s, meshdir, lod_arg))


if __name__ == "__main__":
    main(sys.argv)
