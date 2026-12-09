#!/usr/bin/env python3
"""Mesh tests. Usage: test_mesh.py MESHDIR.  Oracles are independent of tools/mkmesh.py
(grep-style counts on the original sources, passed in via ATL_SRC)."""
import json, math, os, re, sys, unittest

MESHDIR = sys.argv.pop(1)
SRC = os.environ["ATL_SRC"]
# polygons per creature (grep -c glBegin), mutable vertices (distinct P### on the left of
# "Pnnn[axis] = iPnnn" in the Draw function), hexagons (6-vertex glBegin blocks)
EXPECT = {"shark": ("shark.c", 91), "whale": ("whale.c", 155), "dolphin": ("dolphin.c", 175)}


def load(name):
    with open(os.path.join(MESHDIR, name + ".json")) as f:
        return json.load(f)


def src_text(fn):
    with open(os.path.join(SRC, fn)) as f:
        return f.read()


def oracle_mutable(fn):
    ids = set(re.findall(r"^\s*(P\d+)\[[012]\]\s*=\s*iP\d+\[", src_text(fn), re.M))
    return len(ids)


def oracle_assign_lines(fn):
    return len(re.findall(r"^\s*P\d+\[[012]\]\s*=\s*iP\d+\[", src_text(fn), re.M))


def oracle_hexagons(fn):
    n = 0
    for blk in re.findall(r"glBegin\(cap\);(.*?)glEnd\(\);", src_text(fn), re.S):
        if blk.count("glVertex3fv") == 6:
            n += 1
    return n


def sub(a, b): return [a[i] - b[i] for i in range(3)]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def dot(a, b): return sum(a[i] * b[i] for i in range(3))
def norm(a): return math.sqrt(dot(a, a))


def newell(pts):
    n = [0.0, 0.0, 0.0]
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        n[0] += (a[1] - b[1]) * (a[2] + b[2])
        n[1] += (a[2] - b[2]) * (a[0] + b[0])
        n[2] += (a[0] - b[0]) * (a[1] + b[1])
    return n


class MeshTests(unittest.TestCase):
    def test_polygon_counts_and_triangulation(self):
        for name, (fn, polys) in EXPECT.items():
            m = load(name)
            self.assertEqual(m["source_polygons"], polys, name)
            self.assertEqual(m["source_polygons"], len(re.findall(r"glBegin", src_text(fn))))
            hexa = oracle_hexagons(fn)
            self.assertEqual(hexa, 2 if name != "dolphin" else hexa)
            self.assertEqual(m["source_hexagons"], hexa)
            l0 = m["lods"][0]
            self.assertEqual(l0["lod"], 0)
            self.assertTrue(all(len(p["v"]) in (3, 4) for p in l0["polygons"]),
                            name + ": L0 must have no polygon above 4 vertices")
            # hexagon -> 4 triangles; a non-planar or concave quad -> 2 triangles (a few at most)
            nsplit = len(l0["polygons"]) - (polys + 3 * hexa)
            self.assertTrue(0 <= nsplit <= 3, "%s: %d quads split" % (name, nsplit))
            q_src = sum(1 for blk in re.findall(r"glBegin\(cap\);(.*?)glEnd\(\);", src_text(fn), re.S)
                        if blk.count("glVertex3fv") == 4)
            quads0 = sum(1 for p in l0["polygons"] if len(p["v"]) == 4)
            self.assertEqual(quads0, q_src - nsplit, name + ": quads must stay quads unless split")
            self.assertGreaterEqual(quads0, 20, name)
            self.assertEqual(l0["triangles"], sum(len(p["v"]) - 2 for p in l0["polygons"]))

    def test_mutable_counts_match_source(self):
        for name, (fn, _) in EXPECT.items():
            l0 = load(name)["lods"][0]
            muts = set()
            for g in l0["groups"]:
                muts.update(g["vertices"])
            unref = load(name)["unreferenced_mutable"]  # mutable in the source but used by no polygon
            self.assertEqual(len(muts) + len({u["id"] for u in unref}), oracle_mutable(fn), name)
            self.assertEqual(l0["mutable_vertices"], len(muts))
            assigns = sum(len(g["vertices"]) for g in l0["groups"])
            self.assertEqual(assigns + len(unref), oracle_assign_lines(fn), name)
        self.assertEqual(oracle_mutable("shark.c"), 38)
        self.assertEqual(oracle_mutable("whale.c"), 64)

    def test_group_membership_exact(self):
        # shark: 10 vertices in each of the first three X segments, 4 in the tail group
        m = load("shark")["lods"][0]
        by = {(g["axis"], g["term"], g["mult"]): g for g in m["groups"]}
        ids = lambda g: sorted(m["vertices"][i]["id"] for i in g["vertices"])
        self.assertEqual(ids(by[("x", "seg1", 1.0)]), ["P%03d" % i for i in range(23, 33)])
        self.assertEqual(ids(by[("x", "seg4", 1.0)]), ["P002", "P061", "P069", "P070"])
        self.assertEqual(ids(by[("y", "segup", 17.0)]), ["P002", "P061", "P069", "P070"])
        self.assertEqual(ids(by[("y", "chomp", 1.0)]), ["P004", "P007", "P010", "P011"])
        w = load("whale")["lods"][0]
        wby = {(g["axis"], g["term"], g["mult"]): g for g in w["groups"]}
        self.assertIn(("y", "seg3", 1.1), wby)
        self.assertIn(("y", "seg3", 0.9), wby)

    def test_lod_counts(self):
        for name in EXPECT:
            lods = load(name)["lods"]
            self.assertEqual([l["lod"] for l in lods], [0, 1, 2, 3], name)
            n0 = len(lods[0]["polygons"])
            self.assertTrue(0.40 * n0 <= len(lods[1]["polygons"]) <= 0.60 * n0, name)
            self.assertTrue(0.18 * n0 <= len(lods[2]["polygons"]) <= 0.32 * n0, name)
            self.assertTrue(8 <= len(lods[3]["polygons"]) <= 16, "%s L3 has %d polygons" % (name, len(lods[3]["polygons"])))
            for l in lods[1:]:
                self.assertIn("quality", l)
                self.assertTrue(0 <= l["quality"]["max_displacement_frac"] < 0.5)
                self.assertTrue(0 <= l["quality"]["max_surface_dev_frac"] < 0.30, name)

    def test_quads_are_planar_and_convex(self):
        for name in EXPECT:
            m = load(name)
            for l in m["lods"]:
                for k, p in enumerate(l["polygons"]):
                    if len(p["v"]) != 4:
                        continue
                    pts = [l["vertices"][i]["p"] for i in p["v"]]
                    worst = 0.0
                    for c in range(4):
                        a, b, cc, d = pts[c], pts[(c + 1) % 4], pts[(c + 2) % 4], pts[(c + 3) % 4]
                        nn = cross(sub(b, a), sub(cc, a))
                        if norm(nn) > 1e-12:
                            worst = max(worst, abs(dot(nn, sub(d, a))) / norm(nn))
                    self.assertLessEqual(worst, 0.0121 * m["body_length"], "%s L%d quad %d not planar" % (name, l["lod"], k))
                    nrm = newell(pts)
                    for c in range(4):
                        a, b, cc = pts[c], pts[(c + 1) % 4], pts[(c + 2) % 4]
                        self.assertGreater(dot(cross(sub(b, a), sub(cc, b)), nrm), 0, "%s L%d quad %d concave" % (name, l["lod"], k))

    def test_groups_preserved_at_every_lod(self):
        for name in EXPECT:
            lods = load(name)["lods"]
            keys0 = {(g["axis"], g["term"], g["mult"]) for g in lods[0]["groups"]}
            for l in lods:
                keys = {(g["axis"], g["term"], g["mult"]) for g in l["groups"]}
                self.assertEqual(keys, keys0, "%s L%d lost a group" % (name, l["lod"]))
                used = {i for p in l["polygons"] for i in p["v"]}
                for g in l["groups"]:
                    self.assertTrue(len(g["vertices"]) >= 1)
                    for i in g["vertices"]:
                        self.assertIn(i, used, "%s L%d: group vertex unused" % (name, l["lod"]))
                # a vertex's group signature never changes: same ids set as the L0 vertex
                sig0 = {}
                for g in lods[0]["groups"]:
                    for i in g["vertices"]:
                        sig0.setdefault(lods[0]["vertices"][i]["id"], set()).add((g["axis"], g["term"], g["mult"]))
                sig = {}
                for g in l["groups"]:
                    for i in g["vertices"]:
                        sig.setdefault(l["vertices"][i]["id"], set()).add((g["axis"], g["term"], g["mult"]))
                for vid, s in sig.items():
                    self.assertEqual(s, sig0[vid], "%s L%d %s" % (name, l["lod"], vid))

    def test_no_degenerate_polygons_and_valid_indices(self):
        for name in EXPECT:
            m = load(name)
            for l in m["lods"]:
                vs = l["vertices"]
                used = set()
                for k, p in enumerate(l["polygons"]):
                    idx = p["v"]
                    self.assertTrue(3 <= len(idx) <= 4)
                    self.assertEqual(len(set(idx)), len(idx), "%s L%d poly %d repeats a vertex" % (name, l["lod"], k))
                    self.assertTrue(all(0 <= i < len(vs) for i in idx))
                    pts = [vs[i]["p"] for i in idx]
                    area = norm(newell(pts)) / 2
                    self.assertGreater(area, 1e-9 * m["body_length"] ** 2, "%s L%d poly %d degenerate" % (name, l["lod"], k))
                    self.assertAlmostEqual(norm(p["n"]), 1.0, places=4)
                    used.update(idx)
                self.assertEqual(used, set(range(len(vs))), "%s L%d has unused vertices" % (name, l["lod"]))
                self.assertEqual(l["vertex_count"], len(vs))

    def test_winding_consistent(self):
        for name in EXPECT:
            m = load(name)
            l0 = m["lods"][0]
            # L0: geometric normal (counter-clockwise front, as GL_CCW in the original) agrees with the
            # normals the original supplied wherever it supplied them
            agree = tot = 0
            for p in l0["polygons"]:
                if p["orig_n"] is None:
                    continue
                g = newell([l0["vertices"][i]["p"] for i in p["v"]])
                tot += 1
                if dot(g, p["orig_n"]) > 0:
                    agree += 1
            self.assertGreater(tot, 0)
            self.assertGreaterEqual(agree / tot, 0.85, "%s: %d/%d" % (name, agree, tot))
            # every LOD polygon keeps the facing of the L0 polygon it descends from
            for l in m["lods"]:
                for k, p in enumerate(l["polygons"]):
                    g = newell([l["vertices"][i]["p"] for i in p["v"]])
                    self.assertGreater(dot(g, p["n"]), 0, "%s L%d poly %d: stored normal vs winding" % (name, l["lod"], k))
                    anc = l0["polygons"][p["src"]]
                    self.assertGreater(dot(p["n"], anc["n"]), 0, "%s L%d poly %d flipped" % (name, l["lod"], k))

    def test_generated_c_header_carries_notices(self):
        with open(os.path.join(MESHDIR, "meshes.c")) as f:
            c = f.read()
        head = c[:c.index("generated by tools/mkmesh.py")]
        for needle in ("Copyright (c) E. Lassauge, 1998", "Silicon Graphics, Inc.", "Mark J. Kilgard",
                       "THE MATERIAL EMBODIED ON THIS SOFTWARE IS PROVIDED TO YOU", "OpenGL(TM) is a trademark"):
            self.assertIn(needle, head)
        self.assertIn("generated by tools/mkmesh.py", c)
        self.assertNotIn("\r", c)
        # notice block is verbatim from the original
        orig = src_text("atlantis.c")
        for line in ("Permission to use, copy, modify, and distribute this software for",
                     "the name of Silicon Graphics, Inc. not be used in advertising"):
            self.assertIn(line, orig)
            self.assertIn(line, head)

    def _c_arrays(self, name, lod):
        with open(os.path.join(MESHDIR, "meshes.c")) as f:
            c = f.read()
        tag = "%s_l%d" % (name, lod)
        mv = re.search(r"static const MeshVert %s_v\[\d+\] = \{(.*?)\};" % tag, c, re.S)
        mp = re.search(r"static const MeshPoly %s_p\[\d+\] = \{(.*?)\};" % tag, c, re.S)
        mg = re.search(r"static const MeshGroup %s_g\[\d+\] = \{(.*?)\};" % tag, c, re.S)
        verts = [tuple(int(x) for x in t) for t in re.findall(r"\{(-?\d+), (-?\d+), (-?\d+)\}", mv.group(1))]
        polys = [tuple(int(x) for x in t) for t in re.findall(
            r"\{(\d+), 0, \{(\d+), (\d+), (\d+), (\d+)\}, (-?\d+), (-?\d+), (-?\d+)\}", mp.group(1))]
        groups = [tuple(int(x) for x in t) for t in re.findall(
            r"\{(\d+), (\d+), (-?\d+), (\d+), (\d+)\}", mg.group(1))]
        return verts, polys, groups

    def test_c_vertices_are_baked(self):
        # meshes.c holds the vertices after the static part of each Draw function's transform
        # (shark: translate z -3000, scale x 2; whale: rotate 180 about y, scale 3, translate z 8000;
        # dolphin: rotate 180 about y, translate z 7000); only the pitch rotation stays dynamic
        bake = {"shark": ((2, 1, 1), (0, 0, -3000)), "whale": ((-3, 3, -3), (0, 0, 8000)),
                "dolphin": ((-1, 1, -1), (0, 0, 7000))}
        for name, (d, o) in bake.items():
            raw = load(name)["lods"][0]["vertices"]
            verts, _, _ = self._c_arrays(name, 0)
            self.assertEqual(len(verts), len(raw), name)
            for v, r in zip(verts, raw):
                for a in range(3):
                    self.assertLessEqual(abs(v[a] - (d[a] * r["p"][a] + o[a])), 1, "%s axis %d" % (name, a))

    def test_c_group_multipliers_are_baked(self):
        _, _, g = self._c_arrays("shark", 0)
        axes_mults = {(a, m) for a, t, m, f, n in g}
        self.assertIn((0, 2000), axes_mults)       # x segments: scale x 2 baked into the multiplier
        self.assertIn((1, 17000), axes_mults)      # y segup * 17, scale y 1
        _, _, g = self._c_arrays("whale", 0)
        self.assertTrue({2700, 3000, 3300} <= {m for a, t, m, f, n in g if t == 3})   # seg3 x 0.9 / 1 / 1.1, times 3

    def test_c_normals_match_baked_geometry(self):
        for name in EXPECT:
            for lod in range(4):
                verts, polys, _ = self._c_arrays(name, lod)
                for pi, pl in enumerate(polys):
                    n = pl[0]
                    pts = [verts[i] for i in pl[1:1 + n]]
                    g = newell(pts)
                    ln = norm(g)
                    if ln < 8:                      # sliver: the 2.14 normal is not meaningful
                        continue
                    stored = [pl[5] / 16384.0, pl[6] / 16384.0, pl[7] / 16384.0]
                    self.assertGreater(dot(g, stored) / ln, 0.99, "%s L%d poly %d" % (name, lod, pi))

    def test_c_types_are_src_mesh_h(self):
        # the type block of the generated meshes.c is pasted from src/mesh.h (no drift)
        root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
        with open(os.path.join(root, "src", "mesh.h")) as f:
            h = f.read()
        with open(os.path.join(MESHDIR, "meshes.c")) as f:
            c = f.read()
        block = h[h.index("/* BEGIN mesh types */"):h.index("/* END mesh types */")]
        self.assertIn(block, c)
        self.assertIn("MeshLod mesh_lods[MESH_NKIND][MESH_NLOD]".replace("MESH_NKIND", "3").replace("MESH_NLOD", "4"), c)

    def test_c_has_four_levels(self):
        with open(os.path.join(MESHDIR, "meshes.c")) as f:
            c = f.read()
        self.assertIn("mesh_lods[3][4]", c)
        for name in EXPECT:
            self.assertIn("%s_l3_v" % name, c)

    def test_c_compiles(self):
        import subprocess
        r = subprocess.run(["gcc", "-fsyntax-only", "-Wall", "-x", "c", os.path.join(MESHDIR, "meshes.c")],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=1)
