#!/usr/bin/env python3
"""mkmesh.py SRC_DIR OUT_DIR [--c FILE] -- Atlantissaver host tool (not shipped).

Reads the original atlantis sources (shark.c, whale.c, dolphin.c; atlantis.c for the notices)
from SRC_DIR (read only; they are never copied into this repository) and writes, per creature,
OUT_DIR/<creature>.json with three levels of detail, plus OUT_DIR/counts.txt, and with --c a
generated meshes.c that carries the original licence notices in its header.

What it extracts (SPEC section 5.2 and 5.3):
  * the P### / iP### vertex tables (rest pose = iP### where the original has one);
  * every glBegin/glNormal3fv/glVertex3fv polygon, in source order, with the normals the original
    supplied (kept as orig_n) and a geometric unit normal n computed from the rest pose;
  * the vertices the swim code moves, grouped exactly as in DrawShark / DrawWhale / DrawDolphin:
    a group is (axis, term, mult), e.g. ("x", "seg3", 1.0) for "P043[0] = iP043[0] + seg3",
    ("y", "segup", 17.0), ("y", "seg3", 1.1), ("y", "chomp", 1.0);
  * the draw order (dolphin / whale: the Draw function's call list; shark: the Fish_N ordering
    functions and the switch in DrawShark that picks one from the model-view matrix).
Hexagons are triangulated (fan, first rotation whose triangles all face the polygon normal) so
L0 has only triangles and quads.  Quads stay quads (one fill instead of two) wherever the original
has them and decimation keeps them; a quad that is non-planar (more than QUAD_FLAT_TOL of the body
length) or not convex in the rest pose is split into two triangles in the output of every level.

LOD ladder: L1 about 1/2, L2 about 1/4 of the L0 polygon count and L3 about 12 polygons (far
creatures), from ONE greedy sequence of
half-edge collapses (remove vertex u, keep vertex v where it is) ordered by the Garland-Heckbert
quadric error (sum of squared distances of the kept position from the planes of the faces around
both ends, plus edge planes on open boundaries).  Rules that keep the animation intact:
  * u and v must belong to exactly the same set of swim groups (a static vertex only merges with
    static vertices), so the surviving vertex moves like both of its parents;
  * no group may lose its last vertex, and no vertex may be left without a polygon;
  * a collapse is rejected if any surviving polygon would turn by more than about 53 degrees
    (cos < 0.6) or collapse to zero area: this keeps winding and normals consistent.
Quality number: max over the L0 vertices of the distance to the vertex that replaced it, as a
fraction of the body length (longest side of the L0 bounding box).
"""
import json, math, os, re, sys

CREATURES = (
    # name, source file, part-function prefix, draw function, optional ordering prefix
    ("shark", "shark.c", "Fish", "DrawShark"),
    ("whale", "whale.c", "Whale", "DrawWhale"),
    ("dolphin", "dolphin.c", "Dolphin", "DrawDolphin"),
)
# LOD ladder: L0 original, L1 about 1/2, L2 about 1/4 of the L0 polygons, L3 about 12 polygons (far)
# The static part of each Draw function's transform (before the dynamic pitch rotation of whale and
# dolphin), baked into the generated vertices: p' = D * p + O (a diagonal scale, a rotation by 180
# degrees about y = sign flips of x and z, and a z translation). The swim offsets are added in the
# original's raw object space, so each group multiplier is scaled by D of its axis. Checked against
# the source's own glScalef / glTranslatef / glRotatef lines (BAKE_SRC) so a changed source fails loudly.
BAKE = {
    "shark": ((2.0, 1.0, 1.0), (0.0, 0.0, -3000.0)),
    "whale": ((-3.0, 3.0, -3.0), (0.0, 0.0, 8000.0)),
    "dolphin": ((-1.0, 1.0, -1.0), (0.0, 0.0, 7000.0)),
}
BAKE_SRC = {
    "shark": ["glTranslatef(0, 0, -3000);", "glScalef(2, 1, 1);"],
    "whale": ["glRotatef(pitch, 1, 0, 0);", "glTranslatef(0, 0, 8000);", "glRotatef(180, 0, 1, 0);",
              "glScalef(3, 3, 3);"],
    "dolphin": ["glRotatef(pitch, 1, 0, 0);", "glTranslatef(0, 0, 7000);", "glRotatef(180, 0, 1, 0);"],
}
LOD_TARGETS = (None, 0.5, 0.25, 12)   # fraction (< 1) of the L0 count, or an absolute count (>= 1)
MIN_COS = 0.6
QUAD_FLAT_TOL = 0.012   # a quad whose 4th vertex is farther than this fraction of the body length
                        # from the plane of the other three (about one pixel on screen) is split


# ----------------------------------------------------------------------------- source parsing
def strip_if0(text):
    out, skip = [], 0
    for line in text.split("\n"):
        s = line.strip()
        if skip:
            if re.match(r"#\s*if", s):
                skip += 1
            elif re.match(r"#\s*endif", s):
                skip -= 1
            continue
        if re.match(r"#\s*if\s+0\b", s):
            skip = 1
            continue
        out.append(line)
    return "\n".join(out)


def read_source(src_dir, fn):
    with open(os.path.join(src_dir, fn), encoding="utf-8", newline="") as f:
        return f.read().replace("\r\n", "\n")


def parse_arrays(text):
    arr = {}
    for m in re.finditer(r"^static\s+(?:const\s+)?float\s+(i?[NP]\d+)\[3\]\s*=\s*\{([^}]*)\};", text, re.M):
        arr[m.group(1)] = [float(x) for x in m.group(2).split(",")]
    return arr


def parse_parts(text, prefix):
    """Polygon-list functions PrefixNNN(GLenum cap) -> {name: [polygon, ...]}; polygon =
    [(vertex id, normal id or None), ...] in source order."""
    parts = {}
    for m in re.finditer(r"^(%s\d+)\(GLenum cap\)\s*\{(.*?)^\}" % prefix, text, re.M | re.S):
        polys, cur, normal = [], None, None
        for t in re.finditer(r"glBegin|glEnd|glNormal3fv\((N\d+)\)|glVertex3fv\((P\d+)\)", m.group(2)):
            s = t.group(0)
            if s == "glBegin":
                cur, normal = [], None
            elif s == "glEnd":
                polys.append(cur)
                cur = None
            elif s.startswith("glNormal"):
                normal = t.group(1)
            else:
                cur.append((t.group(2), normal))
                normal = None
        parts[m.group(1)] = polys
    return parts


def parse_draw(text, fn_name, prefix):
    m = re.search(r"^%s\(fishRec \* fish, int wire\)\s*\{(.*?)^\}" % fn_name, text, re.M | re.S)
    if not m:
        raise SystemExit("mkmesh: %s not found" % fn_name)
    body = m.group(1)
    groups = {}
    for a in re.finditer(r"^\s*P(\d+)\[(\d)\]\s*=\s*iP\1\[\2\]\s*\+\s*([^;]+);", body, re.M):
        vid, axis, expr = "P" + a.group(1), "xyz"[int(a.group(2))], a.group(3).strip()
        e = re.fullmatch(r"(chomp|segup|seg\d)(?:\s*\*\s*([\d.]+))?", expr)
        if not e:
            raise SystemExit("mkmesh: unhandled deformation expression %r" % expr)
        key = (axis, e.group(1), float(e.group(2) or 1.0))
        groups.setdefault(key, []).append(vid)
    calls = re.findall(r"^\s*(%s\d+)\(cap\);" % prefix, body, re.M)
    xforms = [l.strip() for l in body.split("\n") if re.match(r"\s*gl(Translatef|Rotatef|Scalef)\(", l)]
    return groups, calls, xforms


def parse_orderings(text, prefix, draw_body_text):
    """Shark: Fish_N functions (call lists) and the switch case -> Fish_N."""
    orders = {}
    for m in re.finditer(r"^(%s_\d+)\(GLenum cap\)\s*\{(.*?)^\}" % prefix, text, re.M | re.S):
        orders[m.group(1)] = re.findall(r"(%s\d+)\(cap\);" % prefix, m.group(2))
    cases = {}
    for c in re.finditer(r"case\s+(\d+):\s*(%s_\d+)\(cap\);" % prefix, draw_body_text):
        cases[int(c.group(1))] = c.group(2)
    return orders, cases


def read_notices(src_dir):
    """Header text from atlantis.c, verbatim: everything before the first preprocessor line that
    follows the SGI notice, minus the '#if 0 sccsid' block."""
    t = read_source(src_dir, "atlantis.c")
    end_marker = "OpenGL(TM) is a trademark of Silicon Graphics, Inc.\n */"
    end = t.index(end_marker) + len(end_marker)
    head = t[:end]
    head = re.sub(r"#if 0\n.*?#endif\n\n?", "", head, count=1, flags=re.S)
    return head


# ----------------------------------------------------------------------------- vector helpers
def sub(a, b): return [a[0] - b[0], a[1] - b[1], a[2] - b[2]]
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
def length(a): return math.sqrt(dot(a, a))
def unit(a):
    l = length(a)
    return [a[0] / l, a[1] / l, a[2] / l] if l > 0 else [0.0, 0.0, 0.0]


def newell(pts):
    n = [0.0, 0.0, 0.0]
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    return n  # length = 2 * area


# ----------------------------------------------------------------------------- L0 mesh
def build_l0(name, src_dir, fn, prefix, drawfn):
    text = strip_if0(read_source(src_dir, fn))
    arr = parse_arrays(text)
    parts = parse_parts(text, prefix)
    groups_src, calls, xforms = parse_draw(text, drawfn, prefix)
    m = re.search(r"^%s\(fishRec \* fish, int wire\)\s*\{(.*?)^\}" % drawfn, text, re.M | re.S)
    orders, cases = parse_orderings(text, prefix, m.group(1))

    src_polys = []  # (part, [(vid, nid)])
    for pname in sorted(parts):
        for poly in parts[pname]:
            src_polys.append((pname, poly))
    n_source = len(src_polys)
    n_hex = sum(1 for _, p in src_polys if len(p) == 6)

    def rest(vid):
        return list(arr.get("i" + vid, arr[vid]))

    used_ids = sorted({v for _, p in src_polys for v, _ in p}, key=lambda s: int(s[1:]))
    idx = {v: i for i, v in enumerate(used_ids)}
    verts = [{"id": v, "p": rest(v)} for v in used_ids]
    # sanity: the working P### initial value equals the rest copy iP### where both exist
    mismatch = [v for v in used_ids if ("i" + v) in arr and arr[v] != arr["i" + v]]

    # mutable vertices that no polygon uses (dead data in the original): reported, not emitted
    unref = [{"id": v, "axis": k[0], "term": k[1], "mult": k[2]}
             for k, ids in sorted(groups_src.items()) for v in ids if v not in idx]
    groups_src = {k: [v for v in ids if v in idx] for k, ids in groups_src.items()}
    groups_src = {k: ids for k, ids in groups_src.items() if ids}

    lo = [min(v["p"][a] for v in verts) for a in range(3)]
    hi = [max(v["p"][a] for v in verts) for a in range(3)]
    body_length = max(hi[a] - lo[a] for a in range(3))

    polys, dup_fixed, no_normal = [], 0, 0
    for si, (pname, p) in enumerate(src_polys):
        ids = [idx[v] for v, _ in p]
        nrm = [arr[n] for _, n in p if n]
        # drop immediate repeats (a "quad" that is really a triangle)
        clean = []
        for i in ids:
            if not clean or clean[-1] != i:
                clean.append(i)
        if len(clean) > 1 and clean[0] == clean[-1]:
            clean.pop()
        if len(clean) != len(ids):
            dup_fixed += 1
        on = None
        if nrm:
            s = [sum(x[a] for x in nrm) for a in range(3)]
            on = unit(s)
        else:
            no_normal += 1
        shape = [clean]
        if len(clean) > 4:
            shape = fan_triangulate(clean, verts)
        for q in shape:
            polys.append({"v": q, "orig_n": on, "part": pname, "source_index": si})

    for k, q in enumerate(polys):
        nn = unit(newell([verts[i]["p"] for i in q["v"]]))
        q["n"] = nn
        q["src"] = k

    muts = {}
    for key, ids in groups_src.items():
        muts[key] = sorted(idx[v] for v in ids)
    info = {
        "name": name, "source_file": fn, "source_polygons": n_source, "source_hexagons": n_hex,
        "source_vertices": len(used_ids), "body_length": body_length,
        "bbox": [lo, hi], "dup_vertex_polygons_fixed": dup_fixed, "polygons_without_normals": no_normal,
        "pose_mismatch": mismatch, "unreferenced_mutable": unref,
        "draw_order": calls if calls else None,
        "shark_order_variants": ({str(k): orders[v] for k, v in sorted(cases.items())} if cases else None),
        "draw_transforms": xforms,
    }
    return info, verts, polys, muts


def fan_triangulate(ids, verts):
    pts = [verts[i]["p"] for i in ids]
    nrm = newell(pts)
    n = len(ids)
    for r in range(n):
        rot = ids[r:] + ids[:r]
        ok = True
        tris = []
        for k in range(1, n - 1):
            t = [rot[0], rot[k], rot[k + 1]]
            tn = newell([verts[i]["p"] for i in t])
            if dot(tn, nrm) <= 0:
                ok = False
                break
            tris.append(t)
        if ok:
            return tris
    raise SystemExit("mkmesh: cannot triangulate polygon %s" % ids)


# ----------------------------------------------------------------------------- decimation
def outer_plane(n, d):
    p = [n[0], n[1], n[2], d]
    return [[p[i] * p[j] for j in range(4)] for i in range(4)]


def madd(a, b, w=1.0):
    return [[a[i][j] + w * b[i][j] for j in range(4)] for i in range(4)]


def qerr(q, p):
    v = [p[0], p[1], p[2], 1.0]
    return sum(v[i] * q[i][j] * v[j] for i in range(4) for j in range(4))


def decimate(verts, polys, sig, body_length, targets):
    """Greedy half-edge collapse.  Returns {target polygon count: (alive polygons, parent map)}."""
    pos = {i: v["p"] for i, v in enumerate(verts)}
    alive_polys = {k: list(p["v"]) for k, p in enumerate(polys)}  # ancestor index -> vertex list
    zero = [[0.0] * 4 for _ in range(4)]
    quad = {i: zero for i in pos}
    edges = {}
    for k, vs in alive_polys.items():
        pts = [pos[i] for i in vs]
        nn = newell(pts)
        area2 = length(nn)
        n = unit(nn)
        d = -dot(n, pts[0])
        qf = outer_plane(n, d)
        for i in vs:
            quad[i] = madd(quad[i], qf, area2 / 2)
        for a in range(len(vs)):
            e = (vs[a], vs[(a + 1) % len(vs)])
            edges.setdefault(frozenset(e), []).append((k, e))
    for e, uses in edges.items():  # open boundary edges: plane through the edge, perpendicular to the face
        if len(uses) == 1:
            k, (a, b) = uses[0]
            ev = sub(pos[b], pos[a])
            el = length(ev)
            fn = unit(newell([pos[i] for i in alive_polys[k]]))
            m = unit(cross(unit(ev), fn))
            qe = outer_plane(m, -dot(m, pos[a]))
            for i in (a, b):
                quad[i] = madd(quad[i], qe, el * el)
    parent = {}
    usage = {}
    for vs in alive_polys.values():
        for i in vs:
            usage[i] = usage.get(i, 0) + 1
    group_members = {}
    for i, s in sig.items():
        for g in s:
            group_members.setdefault(g, set()).add(i)
    L2 = body_length * body_length

    def valid(u, v):
        """None if collapsing u into v is not allowed, else (changes, dropped, new usage delta)."""
        changes, dropped = {}, []
        delta = {}
        for k, vs in alive_polys.items():
            if u not in vs:
                continue
            if v in vs:
                a, b = vs.index(u), vs.index(v)
                if (a - b) % len(vs) not in (1, len(vs) - 1):
                    return None
                nv = [x for x in vs if x != u]
            else:
                nv = [v if x == u else x for x in vs]
            old = newell([pos[i] for i in vs])
            for i in vs:
                delta[i] = delta.get(i, 0) - 1
            if len(nv) < 3:
                dropped.append(k)
                continue
            new = newell([pos[i] for i in nv])
            lo_, ln_ = length(old), length(new)
            if ln_ < 1e-9 * L2 or ln_ < 0.02 * lo_ or dot(old, new) / (lo_ * ln_) < MIN_COS:
                return None
            changes[k] = nv
            for i in nv:
                delta[i] = delta.get(i, 0) + 1
        # a vertex that loses its last polygon disappears: its groups must survive elsewhere
        for i, dl in delta.items():
            if i != u and usage.get(i, 0) + dl <= 0:
                for g in sig[i]:
                    if not any(j != i and j != u and usage.get(j, 0) + delta.get(j, 0) > 0 for j in group_members[g]):
                        return None
        return changes, dropped, delta

    snaps = {}
    want = sorted(targets, reverse=True)
    while True:
        cur = len(alive_polys)
        while want and cur <= want[0]:
            t = want.pop(0)
            snaps[t] = ({k: list(v) for k, v in alive_polys.items()}, dict(parent))
        if not want:
            return snaps
        cands = []
        seen = set()
        for vs in alive_polys.values():
            for a in range(len(vs)):
                x, y = vs[a], vs[(a + 1) % len(vs)]
                for u, v in ((x, y), (y, x)):
                    if (u, v) not in seen and sig[u] == sig[v]:
                        seen.add((u, v))
                        q = madd(quad[u], quad[v])
                        el = length(sub(pos[u], pos[v]))
                        cands.append((qerr(q, pos[v]) + 1e-9 * el * el, u, v))
        cands.sort()
        done = False
        for _, u, v in cands:
            r = valid(u, v)
            if r is None:
                continue
            changes, dropped, delta = r
            for k in dropped:
                del alive_polys[k]
            alive_polys.update(changes)
            for i, dl in delta.items():
                usage[i] = usage.get(i, 0) + dl
            quad[v] = madd(quad[v], quad[u])
            parent[u] = v
            for g in sig[u]:
                group_members[g].discard(u)
            usage.pop(u, None)
            for i in [i for i, c in usage.items() if c <= 0]:  # orphaned apex vertices vanish too
                for g in sig[i]:
                    group_members[g].discard(i)
                parent[i] = None
                del usage[i]
            done = True
            break
        if not done:
            snaps[-1] = ({k: list(v) for k, v in alive_polys.items()}, dict(parent))
            return snaps


def resolve(i, parent):
    while i in parent and parent[i] is not None:
        i = parent[i]
    return i


def point_tri_dist(p, a, b, c):
    """Distance from point p to triangle abc (Ericson, Real-Time Collision Detection 5.1.5)."""
    ab, ac, ap = sub(b, a), sub(c, a), sub(p, a)
    d1, d2 = dot(ab, ap), dot(ac, ap)
    if d1 <= 0 and d2 <= 0:
        return length(ap)
    bp = sub(p, b)
    d3, d4 = dot(ab, bp), dot(ac, bp)
    if d3 >= 0 and d4 <= d3:
        return length(bp)
    vc = d1 * d4 - d3 * d2
    if vc <= 0 and d1 >= 0 and d3 <= 0:
        v = d1 / (d1 - d3)
        return length(sub(p, [a[i] + v * ab[i] for i in range(3)]))
    cp = sub(p, c)
    d5, d6 = dot(ab, cp), dot(ac, cp)
    if d6 >= 0 and d5 <= d6:
        return length(cp)
    vb = d5 * d2 - d1 * d6
    if vb <= 0 and d2 >= 0 and d6 <= 0:
        w = d2 / (d2 - d6)
        return length(sub(p, [a[i] + w * ac[i] for i in range(3)]))
    va = d3 * d6 - d5 * d4
    if va <= 0 and (d4 - d3) >= 0 and (d5 - d6) >= 0:
        w = (d4 - d3) / ((d4 - d3) + (d5 - d6))
        return length(sub(p, [b[i] + w * (c[i] - b[i]) for i in range(3)]))
    denom = 1.0 / (va + vb + vc)
    v, w = vb * denom, vc * denom
    q = [a[i] + ab[i] * v + ac[i] * w for i in range(3)]
    return length(sub(p, q))


def surface_deviation(verts, alive):
    """Max distance from an L0 vertex to the surface of the decimated mesh (rest pose)."""
    tris = []
    for vs in alive.values():
        for k in range(1, len(vs) - 1):
            tris.append((verts[vs[0]]["p"], verts[vs[k]]["p"], verts[vs[k + 1]]["p"]))
    devs = sorted((min(point_tri_dist(v["p"], *t) for t in tris), v["id"]) for v in verts)
    return devs[-1][0], devs[int(0.95 * (len(devs) - 1))][0], sum(d for d, _ in devs) / len(devs), devs[-1][1]


def quad_flat_dev(pts):
    """Largest distance of one corner of a quad from the plane of the other three."""
    best = 0.0
    for k in range(4):
        a, b, c, d = pts[k], pts[(k + 1) % 4], pts[(k + 2) % 4], pts[(k + 3) % 4]
        nn = cross(sub(b, a), sub(c, a))
        ln = length(nn)
        if ln > 1e-12:
            best = max(best, abs(dot(nn, sub(d, a))) / ln)
    return best


def quad_convex(pts):
    nn = newell(pts)
    for k in range(4):
        a, b, c = pts[k], pts[(k + 1) % 4], pts[(k + 2) % 4]
        if dot(cross(sub(b, a), sub(c, b)), nn) <= 0:
            return False
    return True


def split_quad(vs, pts):
    """Two triangles from a quad (vertex ids vs, points pts): the diagonal whose triangles both face
    the quad's normal best."""
    nn = unit(newell(pts))
    best = None
    for r in (0, 1):
        t1 = [vs[r], vs[r + 1], vs[r + 2]]
        t2 = [vs[r], vs[r + 2], vs[(r + 3) % 4]]
        d = min(dot(unit(newell([pts[(r + j) % 4] for j in (0, 1, 2)])), nn),
                dot(unit(newell([pts[r], pts[(r + 2) % 4], pts[(r + 3) % 4]])), nn))
        if best is None or d > best[0]:
            best = (d, [t1, t2])
    return best[1]


def make_lod(lod, verts, polys, muts, snap, body_length):
    alive, parent = snap
    used = sorted({i for vs in alive.values() for i in vs})
    remap = {old: new for new, old in enumerate(used)}
    out_polys = []
    for k in sorted(alive):
        pieces = [alive[k]]
        if len(alive[k]) == 4:
            pts = [verts[i]["p"] for i in alive[k]]
            if quad_flat_dev(pts) > QUAD_FLAT_TOL * body_length or not quad_convex(pts):
                pieces = split_quad(alive[k], pts)
        for piece in pieces:
            vs = [remap[i] for i in piece]
            nn = unit(newell([verts[i]["p"] for i in piece]))
            out_polys.append({"v": vs, "n": [round(x, 6) for x in nn], "src": k,
                              "orig_n": polys[k]["orig_n"] and [round(x, 6) for x in polys[k]["orig_n"]],
                              "part": polys[k]["part"]})
    groups = []
    for key in sorted(muts):
        ids = sorted(remap[i] for i in muts[key] if i in remap)
        groups.append({"axis": key[0], "term": key[1], "mult": key[2], "vertices": ids})
    mutset = {i for g in groups for i in g["vertices"]}
    maxd, sumd, cnt = 0.0, 0.0, 0
    for i, v in enumerate(verts):
        r = resolve(i, parent)
        if r not in remap:  # vertex removed with an orphaned polygon: nearest survivor via polygon use
            continue
        d = length(sub(v["p"], verts[r]["p"]))
        maxd, sumd, cnt = max(maxd, d), sumd + d, cnt + 1
    sdev, sdev95, sdevmean, sdevworst = surface_deviation(verts, alive)
    return {
        "lod": lod,
        "vertex_count": len(used),
        "vertices": [{"id": verts[i]["id"], "p": [round(x, 3) for x in verts[i]["p"]]} for i in used],
        "polygons": out_polys,
        "triangles": sum(len(p["v"]) - 2 for p in out_polys),
        "quads": sum(1 for p in out_polys if len(p["v"]) == 4),
        "mutable_vertices": len(mutset),
        "groups": groups,
        "quality": {"max_displacement": round(maxd, 3),
                    "max_displacement_frac": round(maxd / body_length, 6),
                    "max_surface_dev": round(sdev, 3),
                    "max_surface_dev_frac": round(sdev / body_length, 6),
                    "p95_surface_dev_frac": round(sdev95 / body_length, 6),
                    "mean_surface_dev_frac": round(sdevmean / body_length, 6),
                    "worst_vertex": sdevworst,
                    "mean_displacement_frac": round(sumd / max(cnt, 1) / body_length, 6)},
    }


def build_creature(name, src_dir, fn, prefix, drawfn):
    info, verts, polys, muts = build_l0(name, src_dir, fn, prefix, drawfn)
    if info["draw_transforms"] != BAKE_SRC[name]:
        raise SystemExit("mkmesh: %s: the Draw function's transforms changed: %r" % (name, info["draw_transforms"]))
    info["bake"] = {"d": list(BAKE[name][0]), "o": list(BAKE[name][1])}
    sig = {i: frozenset(k for k, ids in muts.items() if i in ids) for i in range(len(verts))}
    n0 = len(polys)
    targets = {}
    for lod, f in enumerate(LOD_TARGETS):
        if lod > 0:
            targets[int(round(n0 * f)) if f < 1 else int(f)] = lod
    snaps = decimate(verts, polys, sig, info["body_length"], list(targets))
    lods = [make_lod(0, verts, polys, muts, ({k: list(p["v"]) for k, p in enumerate(polys)}, {}), info["body_length"])]
    for t, lod in sorted(targets.items(), key=lambda kv: kv[1]):
        if t not in snaps:
            snap = snaps[-1]  # could not reach the target: take what the rules allow
        else:
            snap = snaps[t]
        lods.append(make_lod(lod, verts, polys, muts, snap, info["body_length"]))
    # L0 winding statistics against the normals the original supplied
    agree = tot = 0
    for p in lods[0]["polygons"]:
        if p["orig_n"] is None:
            continue
        g = newell([lods[0]["vertices"][i]["p"] for i in p["v"]])
        tot += 1
        agree += dot(g, p["orig_n"]) > 0
    info["winding_vs_original_normals"] = {"with_normals": tot, "ccw_agrees": agree}
    info["lods"] = lods
    return info


# ----------------------------------------------------------------------------- output
def write_counts(infos, path):
    rows = ["%-8s %-4s %9s %9s %8s %8s %10s %9s" %
            ("creature", "LOD", "polygons", "triangles", "vertices", "mutable", "max disp", "disp/len")]
    rows[0] += " %10s %9s %9s %9s" % ("surf dev", "dev/len", "p95/len", "mean/len")
    for m in infos:
        for l in m["lods"]:
            q = l["quality"]
            rows.append("%-8s L%-3d %9d %9d %8d %8d %10.1f %9.4f %10.1f %9.4f %9.4f %9.4f" % (
                m["name"], l["lod"], len(l["polygons"]), l["triangles"], l["vertex_count"],
                l["mutable_vertices"], q["max_displacement"], q["max_displacement_frac"],
                q["max_surface_dev"], q["max_surface_dev_frac"], q["p95_surface_dev_frac"],
                q["mean_surface_dev_frac"]))
    text = "\n".join(rows) + "\n"
    with open(path, "w", newline="\n") as f:
        f.write(text)
    return text


TERMS = ["seg0", "seg1", "seg2", "seg3", "seg4", "seg5", "seg6", "seg7", "segup", "chomp"]


def write_c(infos, notices, path):
    L = []
    L.append(notices)
    L.append("")
    L.append("/* generated by tools/mkmesh.py from the original atlantis sources - do not edit.")
    L.append("   Derived from the original vertex tables and polygon lists, so the notices above apply. */")
    L.append("")
    L.append("typedef struct { short x, y, z; } MeshVert;")
    L.append("/* n: 3 or 4 vertex indices (v[3] unused for triangles); normal 2.14 fixed point */")
    L.append("typedef struct { unsigned char n; unsigned char pad; unsigned short v[4]; short nx, ny, nz; } MeshPoly;")
    L.append("/* Vertices are the original's rest pose after the static part of its Draw transform (scale, 180 degree")
    L.append("   turn about y, z offset: tools/mkmesh.py BAKE); normals are 2.14 and computed from these vertices.")
    L.append("   bodylen: longest side of the L0 bounding box, radius: largest distance of an L0 vertex from the")
    L.append("   origin (the pitch rotation centre), both in world units. */")
    L.append("/* axis 0/1/2 = x/y/z, term index into mesh_term_names, mult in 1/1000 (scale of the axis baked in),")
    L.append("   vertices at gv[first..first+count) */")
    L.append("typedef struct { unsigned char axis, term; short mult1000; unsigned short first, count; } MeshGroup;")
    L.append("typedef struct {")
    L.append("    unsigned short nverts, npolys, ngroups; short bodylen, radius;")
    L.append("    const MeshVert *verts; const MeshPoly *polys; const MeshGroup *groups; const unsigned short *gv;")
    L.append("} MeshLod;")
    L.append("")
    L.append("const char *const mesh_term_names[%d] = {%s};" % (len(TERMS), ", ".join('"%s"' % t for t in TERMS)))
    L.append("")
    for m in infos:
        d, o = m["bake"]["d"], m["bake"]["o"]
        bake = lambda pt: [d[a] * pt[a] + o[a] for a in range(3)]
        b0 = [bake(v["p"]) for v in m["lods"][0]["vertices"]]
        m["baked_bodylen"] = max(max(q[a] for q in b0) - min(q[a] for q in b0) for a in range(3))
        m["baked_radius"] = max(length(q) for q in b0)
        for l in m["lods"]:
            tag = "%s_l%d" % (m["name"], l["lod"])
            vs = [bake(v["p"]) for v in l["vertices"]]
            for v in vs:
                for c in v:
                    if abs(round(c)) > 32767:
                        raise SystemExit("mkmesh: coordinate out of 16-bit range in " + tag)
            L.append("static const MeshVert %s_v[%d] = {" % (tag, len(vs)))
            L.append(",\n".join("    {%d, %d, %d}" % tuple(int(round(c)) for c in v) for v in vs))
            L.append("};")
            L.append("static const MeshPoly %s_p[%d] = {" % (tag, len(l["polygons"])))
            rows = []
            for p in l["polygons"]:
                v = p["v"] + [0] * (4 - len(p["v"]))
                nn = unit(newell([vs[i] for i in p["v"]]))
                rows.append("    {%d, 0, {%d, %d, %d, %d}, %d, %d, %d}" % (
                    len(p["v"]), v[0], v[1], v[2], v[3], *[int(round(c * 16384)) for c in nn]))
            L.append(",\n".join(rows))
            L.append("};")
            gv, grows = [], []
            for g in l["groups"]:
                ax = "xyz".index(g["axis"])
                grows.append("    {%d, %d, %d, %d, %d}" % (ax, TERMS.index(g["term"]),
                                                          int(round(g["mult"] * d[ax] * 1000)), len(gv), len(g["vertices"])))
                gv.extend(g["vertices"])
            L.append("static const MeshGroup %s_g[%d] = {" % (tag, len(grows)))
            L.append(",\n".join(grows))
            L.append("};")
            L.append("static const unsigned short %s_gv[%d] = {%s};" % (tag, len(gv), ", ".join(map(str, gv))))
            L.append("")
    L.append("const MeshLod mesh_lods[3][4] = {")
    for m in infos:
        row = []
        for l in m["lods"]:
            tag = "%s_l%d" % (m["name"], l["lod"])
            row.append("{%d, %d, %d, %d, %d, %s_v, %s_p, %s_g, %s_gv}" % (
                l["vertex_count"], len(l["polygons"]), len(l["groups"]), int(round(m["baked_bodylen"])),
                int(round(m["baked_radius"])) + 1, tag, tag, tag, tag))
        L.append("    {" + ", ".join(row) + "},  /* " + m["name"] + " L0 L1 L2 L3 */")
    L.append("};")
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(L) + "\n")


def main(argv):
    args = [a for a in argv[1:]]
    cpath = None
    if "--c" in args:
        i = args.index("--c")
        cpath = args[i + 1]
        del args[i:i + 2]
    if len(args) != 2:
        raise SystemExit(__doc__.split("\n")[0])
    src_dir, out_dir = args
    os.makedirs(out_dir, exist_ok=True)
    infos = []
    for name, fn, prefix, drawfn in CREATURES:
        m = build_creature(name, src_dir, fn, prefix, drawfn)
        with open(os.path.join(out_dir, name + ".json"), "w", newline="\n") as f:
            json.dump(m, f, separators=(",", ":"))
            f.write("\n")
        infos.append(m)
    print(write_counts(infos, os.path.join(out_dir, "counts.txt")), end="")
    if cpath:
        write_c(infos, read_notices(src_dir), cpath)


if __name__ == "__main__":
    main(sys.argv)
