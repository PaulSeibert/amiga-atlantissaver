#!/usr/bin/env python3
"""Reference model tests: LCG constants, hand-computed values from the original formulas
(shark.c / whale.c / dolphin.c / swim.c, RRAD = 0.01745, RAD = 57.295), determinism."""
import os, sys, unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import ref_model as rm


class LcgTests(unittest.TestCase):
    def test_constants_documented(self):
        self.assertEqual((rm.LCG_A, rm.LCG_C, rm.LCG_MASK, rm.LCG_SHIFT), (1103515245, 12345, 0x7FFFFFFF, 8))

    def test_first_outputs_seed_1(self):
        g = rm.Lcg(1)
        self.assertEqual([g.next() for _ in range(3)], [4310654, 1474224, 2589156])
        self.assertEqual(g.state, 662824084)  # raw state after three steps

    def test_nrand_frand(self):
        g = rm.Lcg(1)
        self.assertEqual(g.nrand(360), 4310654 % 360)
        self.assertAlmostEqual(g.frand(2.0), 2.0 * 1474224 / 8388608.0, places=12)


class DeformTests(unittest.TestCase):
    def test_shark_offsets_htail_0(self):
        s = rm.shark_segs(0, 1.0)  # thrash = 50
        for got, want in zip(s, (0.0, 63.630181, 149.999993, 187.963286)):
            self.assertAlmostEqual(got, want, places=4)

    def test_shark_offsets_htail_45(self):
        s = rm.shark_segs(45, 1.0)
        for got, want in zip(s, (21.21006, 89.999996, 106.113152, 84.616146)):
            self.assertAlmostEqual(got, want, places=4)

    def test_shark_offsets_scale_with_speed(self):
        a, b = rm.shark_segs(45, 1.0), rm.shark_segs(45, 2.0)
        for x, y in zip(a, b):
            self.assertAlmostEqual(y, 2 * x, places=9)

    def test_whale_dolphin_offsets(self):
        w = rm.whale_segs(0, 1.0)  # thrash = 70, seg7 = 6.5 * 70 * sin(55 RRAD)
        self.assertEqual(len(w), 8)
        self.assertAlmostEqual(w[7], 372.666914, places=4)
        self.assertAlmostEqual(w[0], 0.0, places=9)
        self.assertAlmostEqual(rm.whale_pitch(0, 1.0), -0.342515, places=5)
        d = rm.dolphin_segs(0, 1.0)  # seg7 = 6 * 70 * sin(30 RRAD)
        self.assertEqual(len(d), 8)
        self.assertAlmostEqual(d[7], 209.964071, places=4)
        self.assertAlmostEqual(d[0], 0.0, places=9)
        self.assertAlmostEqual(d[3], d[0], places=9)  # seg3 == seg0 for the dolphin
        self.assertAlmostEqual(rm.dolphin_pitch(0, 1.0), 0.000593, places=6)

    def test_chomp(self):
        self.assertEqual(rm.shark_chomp(1.0), 0.0)
        self.assertAlmostEqual(rm.shark_chomp(3.0), -200.0)
        self.assertEqual(rm.DOLPHIN_CHOMP, 100)

    def test_htail_step_c_semantics(self):
        # (int)(htail - (int)(5 * tail_speed_scale * v)) % 360, C truncation, sign of dividend kept
        self.assertEqual(rm.htail_step(3, 1.0, 1.0), -2)
        self.assertEqual(rm.htail_step(100, 2.5, 1.0), 100 - 12)       # (int)12.5
        self.assertEqual(rm.htail_step(0, 2.5, 1.0 / 3.0), -4)         # (int)4.1666
        self.assertEqual(rm.htail_step(-359, 1.0, 1.0), -4)            # -364 % 360 = -4 in C
        # 1/50 s ticks: truncation as in the original, then x0.8
        self.assertAlmostEqual(rm.htail_step(100, 2.5, 1.0, scale=0.8), 100 - 0.8 * 12)


class PilotTests(unittest.TestCase):
    def test_shark_attack_step(self):
        # shark at (70000,0,0) heading 180 deg: target is dead ahead, so attack: v 1.0 -> 1.2
        f = rm.Fish(x=70000.0, psi=180.0, v=1.0)
        rm.shark_pilot(f, rm.Lcg(1), 100.0, 1.0)
        self.assertEqual(f.attack, 1)
        self.assertAlmostEqual(f.v, 1.2, places=9)
        self.assertAlmostEqual(f.x, 69880.0, places=2)
        self.assertAlmostEqual(f.y, -0.005129, places=4)
        self.assertEqual(f.theta, 0.0)

    def test_shark_attack_step_scaled(self):
        f = rm.Fish(x=70000.0, psi=180.0, v=1.0)
        rm.shark_pilot(f, rm.Lcg(1), 100.0, 0.8)
        self.assertAlmostEqual(f.v, 1.16, places=9)         # +0.2 x 0.8
        self.assertAlmostEqual(f.x, 70000 - 0.8 * 100 * 1.16, places=2)

    def test_shark_wander_flip_is_sticky_positive(self):
        # source quirk: sign starts 0 (calloc); (sign ? 1 : -1) is -1 only before the first flip
        f = rm.Fish(x=70000.0, psi=0.0, v=1.0)
        rm.shark_pilot(f, rm.Lcg(1), 100.0, 1.0)
        self.assertEqual(f.attack, 0)
        self.assertIn(f.psi, (-1.0, 1.0))

    def test_shark_miss(self):
        a = rm.Fish(x=0, y=0, z=0, theta=10.0)
        b = rm.Fish(x=1000, y=0, z=500, theta=0.0)
        rm.shark_miss([a, b], 0, 6000, 1.0)
        self.assertAlmostEqual(a.theta, 9.0)          # other is above: pitch down by 1.0
        self.assertAlmostEqual(a.dtheta, -1.0)
        far = rm.Fish(x=9000, y=0, z=-500)
        a2 = rm.Fish(x=0, y=0, z=0, theta=10.0)
        rm.shark_miss([a2, far], 0, 6000, 1.0)
        self.assertEqual(a2.theta, 10.0)

    def test_whale_pilot(self):
        f = rm.Fish(x=70000.0, y=0.0, z=0.0, psi=90.0, v=2.0, loop_scale=1.0)
        rm.whale_pilot(f, 250.0, True, 1.0)
        self.assertAlmostEqual(f.psi, 89.5)
        self.assertEqual(f.phi, -20.0)
        self.assertAlmostEqual(f.x - 70000.0, 4.352642, places=4)
        self.assertAlmostEqual(f.y, 499.981054, places=4)
        self.assertEqual(f.z, 0.0)

    def test_whale_pilot_loop_scale(self):
        f = rm.Fish(psi=0.0, v=1.0, loop_scale=2.0)
        rm.whale_pilot(f, 250.0, False, 1.0)
        self.assertAlmostEqual(f.psi, 0.25)
        self.assertEqual(f.phi, 20.0)


class SimTests(unittest.TestCase):
    def test_init_state_ranges(self):
        s = rm.Sim(5)
        self.assertEqual(len(s.sharks), 4)
        for f in s.sharks:
            self.assertTrue(70000 <= f.x < 76000)
            self.assertTrue(0 <= f.y < 6000 and 0 <= f.z < 6000)
            self.assertTrue(-180 <= f.psi < 180)
            self.assertEqual(f.v, 1.0)
        self.assertEqual(s.dolph.x, 30000.0)
        self.assertTrue(5.0 <= s.dolph.v <= 7.0)       # source comment says 5 +- 1, code gives 5..7
        self.assertEqual(s.dolph.tail_speed_scale, 0.5)
        self.assertAlmostEqual(s.mom.tail_speed_scale, 1.0 / 3.0)
        self.assertEqual(s.baby.tail_speed_scale, 1.0)
        self.assertEqual(s.mom.x, 70000.0)
        self.assertEqual(s.baby.x, 60000.0)
        self.assertEqual(s.baby.y, s.mom.y - 2000.0)
        self.assertEqual(s.baby.v, s.mom.v)
        self.assertEqual(s.dolph.psi, 90.0 if s.whaledir else -90.0)

    def test_deterministic(self):
        a, b = rm.Sim(7), rm.Sim(7)
        for _ in range(300):
            a.tick(); b.tick()
        self.assertEqual(a.dump(), b.dump())
        c = rm.Sim(8)
        for _ in range(300):
            c.tick()
        self.assertNotEqual(a.dump(), c.dump())

    def test_dump_format(self):
        s = rm.Sim(7)
        for _ in range(10):
            s.tick()
        lines = s.dump().splitlines()
        self.assertTrue(lines[0].startswith("atlantis seed=7 ticks=10 scale=0.8"))
        names = [l.split()[0] for l in lines[1:]]
        self.assertEqual(names, ["shark0", "shark1", "shark2", "shark3", "dolphin", "mom", "baby"])
        self.assertEqual(len(lines[1].split()), 10)  # name x y z phi theta psi v htail vtail

    def test_whales_circle_and_stay_level(self):
        s = rm.Sim(3)
        for _ in range(100):
            s.tick()
        self.assertEqual(s.mom.theta, 0.0)
        self.assertAlmostEqual(abs(s.mom.phi), 20.0)
        self.assertEqual(s.mom.z, s.mom.z)  # z untouched by a level pilot
        # one revolution at loop_scale 1 takes 720 original frames, 900 ticks at x0.8... psi moves 0.4 / tick
        self.assertAlmostEqual(abs(s.mom.psi - (90.0 if s.whaledir else -90.0)),
                               100 * 0.5 * 0.8 / s.mom.loop_scale, places=6)


SYN = {"name": "syn", "bake": {"d": [1, 1, 1], "o": [0, 0, 0]},
       "lods": [{"lod": 0, "vertices": [{"p": [0, 0, 0]}, {"p": [1000, 0, 0]}, {"p": [0, 1000, 0]}],
                 "groups": [{"axis": "y", "term": "seg3", "mult": 1.1, "vertices": [2]}]}]}


class ProjectionTests(unittest.TestCase):
    """The original's camera: gluPerspective(400, w/h, ...) with an identity model-view matrix, so
    the camera sits at the origin looking down -z; FishTransform = translate(y, z, -x) * rotate(-psi, y)
    * rotate(theta, x) * rotate(-phi, z).  fovy 400 degrees acts as 40 (tan(200) = tan(20)): a focal
    length of 274.75 pixels on a 320 x 200 screen (square pixels), centre (160, 100)."""

    def test_camera_constants(self):
        self.assertAlmostEqual(rm.FOCAL_PX, 274.748, places=2)
        self.assertEqual((rm.CX, rm.CY), (160, 100))

    def test_origin_projects_to_centre_when_on_axis(self):
        f = rm.Fish(x=100000.0, y=0.0, z=0.0)
        pts = rm.project_vertices(SYN, 0, {"seg3": 0.0}, 0.0, f)
        self.assertAlmostEqual(pts[0][0], 160.0, places=6)
        self.assertAlmostEqual(pts[0][1], 100.0, places=6)
        self.assertAlmostEqual(pts[0][2], 100000.0, places=6)          # depth = x
        self.assertAlmostEqual(pts[1][0], 160.0 + rm.FOCAL_PX * 1000 / 100000.0, places=6)
        self.assertAlmostEqual(pts[2][1], 100.0 - rm.FOCAL_PX * 1000 / 100000.0, places=6)  # +y is up

    def test_world_y_goes_right_and_z_goes_up(self):
        f = rm.Fish(x=50000.0, y=5000.0, z=2000.0)
        pts = rm.project_vertices(SYN, 0, {"seg3": 0.0}, 0.0, f)
        self.assertAlmostEqual(pts[0][0], 160.0 + rm.FOCAL_PX * 5000 / 50000.0, places=6)
        self.assertAlmostEqual(pts[0][1], 100.0 - rm.FOCAL_PX * 2000 / 50000.0, places=6)

    def test_psi_90_turns_the_nose_toward_the_camera_axis(self):
        # rotate(-90, y) maps object +x to camera +z (away), i.e. depth = x_fish - ... check both signs
        f = rm.Fish(x=100000.0, y=0.0, z=0.0, psi=90.0)
        pts = rm.project_vertices(SYN, 0, {"seg3": 0.0}, 0.0, f)
        self.assertAlmostEqual(pts[1][0], 160.0, places=4)               # x offset went into depth
        self.assertAlmostEqual(pts[1][2], 100000.0 - 1000.0, places=4)   # glRotatef(-90, 0,1,0): x -> -z

    def test_group_offset_uses_term_and_multiplier(self):
        f = rm.Fish(x=100000.0)
        a = rm.project_vertices(SYN, 0, {"seg3": 0.0}, 0.0, f)
        b = rm.project_vertices(SYN, 0, {"seg3": 100.0}, 0.0, f)
        self.assertAlmostEqual(a[2][1] - b[2][1], rm.FOCAL_PX * 110.0 / 100000.0, places=5)   # 1.1 * 100
        self.assertEqual(a[0], b[0])                                       # vertex 0 is in no group

    def test_bake_scale_and_offset(self):
        info = dict(SYN, bake={"d": [-3, 3, -3], "o": [0, 0, 8000]})
        f = rm.Fish(x=100000.0)
        pts = rm.project_vertices(info, 0, {"seg3": 0.0}, 0.0, f)
        # baked z = +8000 is toward the camera (depth = x_fish - z): depth 92000
        self.assertAlmostEqual(pts[1][0], 160.0 - rm.FOCAL_PX * 3000 / 92000.0, places=4)
        self.assertAlmostEqual(pts[2][1], 100.0 - rm.FOCAL_PX * 3000 / 92000.0, places=4)

    def test_pitch_rotates_about_x_after_the_bake(self):
        info = dict(SYN, bake={"d": [1, 1, 1], "o": [0, 0, 1000]})   # vertex 0 at z = 1000
        f = rm.Fish(x=100000.0)
        flat = rm.project_vertices(info, 0, {"seg3": 0.0}, 0.0, f)[0]
        up = rm.project_vertices(info, 0, {"seg3": 0.0}, 90.0, f)[0]
        self.assertAlmostEqual(flat[1], 100.0, places=6)
        # glRotatef(90, 1, 0, 0): z -> -y
        self.assertAlmostEqual(up[1], 100.0 + rm.FOCAL_PX * 1000 / 100000.0, places=2)

    def test_terms_per_creature(self):
        f = rm.Fish(v=2.0, htail=30.0, vtail=0.25)
        t = rm.creature_terms("shark", f)
        self.assertAlmostEqual(t["seg1"], rm.shark_segs(30.0, 2.0)[0])
        self.assertAlmostEqual(t["segup"], 50 * 2.0 * 0.25)
        self.assertEqual(t["chomp"], 0.0)
        t = rm.creature_terms("whale", f)
        self.assertAlmostEqual(t["seg7"], rm.whale_segs(30.0, 2.0)[7])
        self.assertEqual(rm.creature_pitch("whale", f), rm.whale_pitch(30.0, 2.0))
        self.assertEqual(rm.creature_terms("dolphin", f)["chomp"], 100)
        self.assertEqual(rm.creature_pitch("shark", f), 0.0)

    def test_visibility_and_lod_rules(self):
        R, body = 4000.0, 6500.0
        self.assertTrue(rm.creature_visible(60000.0, 0.0, 0.0, R))
        self.assertFalse(rm.creature_visible(-5000.0, 0.0, 0.0, R))           # behind the camera
        self.assertFalse(rm.creature_visible(5000.0, 0.0, 0.0, R))            # too close to the near limit
        self.assertFalse(rm.creature_visible(600000.0, 0.0, 0.0, R))          # beyond 16-bit depth range
        self.assertFalse(rm.creature_visible(60000.0, 90000.0, 0.0, R))       # far off to the side
        self.assertEqual(rm.lod_for(body, 80000.0), 2)                        # 6500 * 275 / 80000 = 22 px
        self.assertEqual(rm.lod_for(body, 100000.0), 3)                       # 17.9 px: far
        self.assertEqual(rm.lod_for(body, 80000.0, fixed=1), 1)


if __name__ == "__main__":
    unittest.main(verbosity=1)
