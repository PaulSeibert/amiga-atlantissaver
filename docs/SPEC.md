# Atlantissaver: SPEC

Status: **specified; milestone M0 (measuring spike) done 8.12.2026, v0.2; implementation (M1) not started.** Written 8.12.2026. This is the contract. If an
approach has to diverge, stop and ask Paul first and change this file in the same commit (add a
line to the version history). Every number is **measured** (tool, date), **derived** (from a named
source) or **target** (to be measured). Section 9 now holds the M0 measurements (WinUAE cycle-exact A500 KS1.3 and KS3.1; raw results in
`spike/results/`, report `reports/atl-m0-cost.md`). Real hardware is still untested.

## 1. Pitch and scope fence

A self-animating Atlantis for the Amiga: sharks, a dolphin, and a mother and baby whale swim
through a blue sea, lit from above, as in the xscreensaver "atlantis" hack. It is the 3D sibling
of Rubiksaver (same author, same toolchain, same window / full-screen behaviour) and runs on a
stock A500 with Kickstart 1.3, in C and 68000 assembly, with no FPU.

It is a **port**, not a clone of the look: the creatures, their swimming (the body ripples as a
travelling wave) and their steering come from the original, adapted to what a 7 MHz 68000 can
draw. Where the machine cannot afford the original, the spec says so and substitutes.

Pillars: **recognisably Atlantis** (same creatures, same swim and steering behaviour), **honest
frame rate** (measured, never claimed), **no flicker** (true double buffering), **plain OS**
(Intuition screens, graphics.library V33, no custom Copper takeover, no hardware hacks beyond
the blitter, as in Rubik).

Out of scope for 1.0: sound, texture mapping, the surface-light texture of the original,
anti-aliasing, AGA-only features, network or idle-trigger hooks (a stretch goal, section 3).

## 2. Origin, credit and licence

The original is the "atlantis" hack in xscreensaver (`hacks/glx/atlantis.c`, `shark.c`,
`whale.c`, `dolphin.c`, `swim.c`, `atlantis.h`). I read these files on 8.12.2026 from the
`Zygo/xscreensaver` GitHub mirror (saved unmodified in a scratch folder, not in this repo).

- `atlantis.c` carries "Copyright (c) E. Lassauge, 1998" (permission to use, copy, modify and
  distribute for any purpose without fee, notice kept in all copies, AS IS, no liability), notes
  that the original code "was written by Mark J. Kilgard as a demo for openGL programming"
  ("Copyright (c) Mark J. Kilgard, 1994"), and carries the **Silicon Graphics, Inc. permission
  notice** ("(c) Copyright 1993, 1994, Silicon Graphics, Inc.": use, copy, modify, distribute
  without fee provided the notices stay in all copies **and the SGI name is not used in
  advertising or publicity without prior written permission**; AS-IS; US Government restricted
  rights paragraph; "OpenGL(TM) is a trademark of Silicon Graphics, Inc."). Revision history names
  Daniel Brooks (2021), Jamie Zawinski (2001) and David A. Bagley (1998). The other source files
  carry the same Lassauge and SGI notices.
- **Consequences, all required:** the LICENSE and the Aminet readme reproduce those notices in
  full; the Amiga mesh data derived from the original vertex tables carries them in its generated
  file header; SGI's name is **not** used to promote Atlantissaver; the readme says the port is
  independent and unendorsed. The verbatim notice text is copied into `LICENSE` from the source
  files before release (checklist in `docs/DEVELOPMENT.md`). The geometry is derived from the
  original tables, so this is a derivative work and the notices are not optional.

## 3. Behaviour (matches Rubiksaver's shell)

- Opens as a window on the Workbench screen; `F` toggles a full-screen 16-colour custom screen.
- Keys: `F` window / full screen, `Space` pause, `Esc`/`Q` quit, close gadget quits, mouse click
  quits in full screen. Title bar shows the frame rate.
- Command line: `atlantissaver` window; `atlantissaver FULL` starts full screen;
  `REPORT` prints a deterministic self-test; `BENCH` times the renderer headlessly;
  `FLICKER` (full screen) logs raster lines per swap; `NOBLIT` forces the CPU filler.
- The scene runs forever. Same random seed option for tests: `SEED n`.
- **Stretch (not 1.0):** start after N minutes idle using our own input handler (priority 51+,
  `IND_ADDHANDLER`, signal a task from the handler; **no commodities.library** on 1.3). Rubik has
  no idle trigger either, so parity first.

## 4. The original scene (facts from the source)

**Creatures** (`atlantis.c`, `InitFishs`): 4 sharks (`NUM_SHARKS 4`), 1 dolphin, 1 mother whale,
1 baby whale (same mesh as the mother, `glScalef(0.45, 0.45, 0.3)`). Total 7.

**Geometry** (immediate-mode GL polygons, counted from the saved files with `grep -c glBegin`):
shark **91** polygons, whale **155**, dolphin **175**. Full scene per frame:
4x91 + 2x155 + 175 = **849 polygons** before back-face culling (**measured** by grep,
8.12.2026). Mostly triangles, some quads, two hexagons each in shark and whale. Each polygon has
a normal; one directional light from above (`{0,1,0,0}`, diffuse 1.0, ambient 0.1), one material
(`{0.46, 0.66, 0.795}`, blue-grey) for every creature, so shading is the only variation.

**M0 measured with `tools/mkmesh.py` (8.12.2026):** after triangulating the two hexagons per shark
and whale, L0 is 97 / 161 / 181 polygons (128 / 184 / 211 triangles) for shark / whale / dolphin, with
74 / 115 / 126 vertices and 38 / 62 / 67 mutable vertices (the whale source assigns 64, but P061 and
P064 are used by no polygon). So the full scene is **891 polygons and 652 vertices** per frame (not
849 and 664). Decimated: L1 48 / 79 / 90 polygons, L2 24 / 39 / 45; every swim group survives at
every level; mean surface deviation 1-2 percent of body length, worst single vertex 13-25 percent
(thin tips are lost: look at a render before accepting a level).

**Swimming = per-vertex sine offsets, not a skeleton.** Each frame the mutable vertices are
rewritten from their rest-pose copies (`iP###`) plus an offset from a travelling sine wave
(`htail` is the phase, decreased by `5 * tail_speed_scale * v` degrees per frame):

- Shark: lateral (X) offsets in four groups with amplitudes `0.6, 1.8, 3, 4` times
  `thrash = 50*v` at phase offsets `0, 45, 90, 110` degrees; vertical (Y) offsets in the same groups
  scaled by `segup` times `1, 5, 12, 17` (tail flick, from a smoothed turn rate); a jaw "chomp"
  when `v > 2`. 38 mutable vertices.
- Whale: eight vertical (Y) groups at phases `0, 10, 15, 23, 28, 35, 40, 55` degrees with
  amplitudes 1.5 to 6.5 times `thrash = 70*v`; body pitch `v*sin(htail-160)`; jaw chomp. 64 mutable
  vertices.
- Dolphin: eight vertical (Y) groups, `seg0..seg7` with multipliers `1, 2, 3, 1, 4, 4.5, 5, 6` of
  `thrash = 70*v` at phases `0, 4, 6, 0, 10, 15, 20, 30`; pitch `v*sin(htail+180)`; `chomp = 100`.
  `tail_speed_scale` is 0.5 (dolphin), 1/3 (mother), 1 (baby), set in `InitFishs`. (The shark's
  `htail` does not use `tail_speed_scale`: M0 reference model.)

**Motion** (`swim.c`): positions are floats in "tank units". Sharks start near 70,000, but the M0 reference
  model shows the dolphin and whales travelling out to about 250,000-560,000, so positions are
  32-bit and the world-to-camera scaling must cover that range.
- Sharks (`SharkPilot`): steer toward the fixed point (60000, 0, 0): pitch changes 0.5 deg per
  frame toward the target elevation (dead band 0.25 deg, clamp +-90); if heading error < 10 deg
  the shark is "attacking" and speeds up by 0.2 per frame to 5 then back to 1; if < 45 deg it turns
  0.5 deg per frame; otherwise it wanders +-1 deg per frame, flipping direction with about 2 percent
  chance (M0: with the original's sign handling this flip is effectively a no-op; decision D2);
  random "spurts" (1 in 400) raise speed by 0.05 per frame to 3. Step =
  `sharkspeed(100) * v` along the heading. `SharkMiss`: another shark within `sharksize(6000)`
  makes the pitch change by 1 deg per frame (up if the other is below, down otherwise).
- Whales and dolphin (`WhalePilot`): turn in a circle (`psi += +-0.5 / loop_scale` per frame),
  fixed bank +-20 deg, level pitch, step `whalespeed(250) * v` along the heading. The three start
  at different offsets with random direction and `loop_scale` 1.0 +- 0.5 (dolphin) and others.
- Nothing is ever removed or respawned. The sim is **per frame**, not per second (the original
  delay is 25,000 microseconds, 40 fps).

**Rendering model:** GL depth buffer (no sorting), a vertical blue gradient background
(bottom `(0, .025, .09)` to top `(0, .4, .7)`), a surface-light texture, culling on. No fog, no
sea floor, no bubbles in these files.

## 5. The Amiga design

### 5.1 Math (reuse Rubik's verified formats)

Matrices 2.14 (`ONE = 16384`), angles 1/1024 of a circle, 1024-entry sine table
(`tools/mksin.py`, copied from Rubik), world offsets 8.8 after a scale shift, `muls.w` products,
**one `divs.w` per vertex** for perspective, as in `rubik/src/render.c`. The first draft's plain
8.8-in-16-bit scheme is too coarse for coordinates up to 70,000 and for smooth 0.5-degree turns;
positions are 32-bit (`LONG`) in tank units, scaled down only when entering camera space.
Degrees convert to 1/1024 turns (360 deg = 1024); `RRAD`'s rounding (0.01745) is not carried over.

### 5.2 Meshes and the level-of-detail ladder (the key decision)

849 polygons is far more than a 7 MHz 68000 can transform, sort and fill per frame at an
acceptable rate: Rubik, with one cube, measured 8.8 fps full-screen on WinUAE A500 with blitter
fill (**measured**, Rubik DEVELOPMENT.md). M0 **measured** per-item costs (A500 KS1.3; KS3.1 within 2 percent; full table in section 9): transform
and project **176 us per vertex** in C (about 1250 cycles; the earlier derived estimate of 900 was
low), deformation about 32 us per mutable vertex, cull + shade + depth key 83 us per triangle, and
the fixed cost of a blitter triangle fill about **1.09 ms plus 2.0 us per pixel**. Polygon *count*,
not pixel count, is what hurts: the original 891-polygon scene runs at **1.33 fps** (blitter, measured).

So the original meshes cannot be used as-is on the master machine. `tools/mkmesh.py` (host
tool, not shipped) reads the original C source files and emits `build/meshes.c` at several
**levels of detail**:

| LOD | Source | Use |
|---|---|---|
| L0 | original polygons, hexagons split to triangles | 1 MB / 68020+ machines, reference tests |
| L1 | decimated, about half the polygons (M0: 48 / 79 / 90) | one near creature; 1 MB / 68020 machines |
| L2 | decimated, about a quarter (M0: 24 / 39 / 45), vertex groups kept so the swim wave survives | **default on a stock A500** (D1); far creatures |

Decimation keeps the **same vertex groups** that the swim animation moves, so the waves look the
same at every level. Each creature's LOD is chosen **at run time from its distance and the
measured frame time** (an adaptive ladder: if a frame takes longer than the budget, the farthest
creatures drop a level; if comfortably under, they rise). The same binary therefore runs on an
A500 and an A1200 and fills whatever the machine can afford.

### 5.3 Deformation

Per frame, per creature: compute the phase `htail`; compute the 4 to 8 group offsets with
`sintab` (`muls.w` and `asr.l #14`); add each group's offset to the rest-pose vertices of that
group. Mutable vertices are 38 (shark), 64 (whale) and a similar number for the dolphin (original
counts; fewer at lower LOD). Deformation happens in object space, before the creature's rotation,
exactly as in the original. This is the "sine-wave deformation through integer arithmetic" idea
from the first draft, made concrete from the real animation tables.

### 5.4 Depth ordering

The original needs no sorting (depth buffer); the Amiga must sort. Two levels, both **painter's
algorithm** as in Rubik: (1) sort the seven creatures by the depth of their centre, far to near;
(2) within a creature, back-face cull, then insertion-sort polygons by mean depth (stable). Where two
creatures interpenetrate, errors are possible; the steering keeps sharks apart (`SharkMiss`) and the
scene layout keeps the whales' circles separate, so this is a **documented limit**, checked
visually in M0. (The first draft's "bounding-sphere sorting with intersections" is a stretch.)

### 5.5 Rendering and display

- 320x200x4 (16 colours) custom screen in full-screen mode, window mode as Rubik (2 planes on
  1.3 Workbench, pens dithered to the Workbench palette). Chip RAM, **derived**: one 320x200x4
  buffer is 40 bytes x 200 x 4 = 32,000 bytes; double buffering = **64,000 bytes**.
- Palette (full screen), 14 of 16 pens: about 8 lit/shaded steps of the one blue-grey creature
  colour plus about 6 water steps; far creatures darken toward the water colour (depth cue). Pens
  not used by creatures are free for the gradient.
- **Water gradient without redrawing it:** pen 0 is the background; its colour is changed per band
  with an OS **user copper list** (`UCopList`: `CINIT`, `CWAIT`, `CMOVE`, `CEND`, graphics V33),
  attached to the ViewPort and applied by `MakeScreen`/`RethinkDisplay`. The buffer is cleared to pen
  0 each frame (blitter `BltClear`), so the gradient costs no CPU or blitter time. This is the
  OS-legal route; **Atlantissaver does not take over the Copper or write COP1LC** (Rubik and Saddle
  do not either: they use Intuition screens and the blitter registers only, checked 8.12.2026).
  **Proved in M0** on WinUAE KS1.3 and KS3.1: all 10 bands stay in the running copper list after 150 of
  150 swaps with each swap method and show behind the fish with pen 0 as the `BltClear` colour;
  `AvailMem` is equal after open/close (CloseScreen frees the list). Not tried on a real display.
- Polygon fill: reuse Rubik's `fill.s` (CPU scanline filler, 4 planes) and `blitfill.s` (blitter
  line + area fill + masked copy, 68000 only), including `OwnBlitter`/`DisownBlitter` around a
  frame. Triangles go through the quad filler with the **top vertex (smallest y) repeated** (`tri_quad()`,
  caller-side, about 10 lines; no filler change). M0 proved this pixel-identical to a reference
  triangle fill: 0 of 300k differ on the host and 0 of 50k for `fill.s` under vamos. Repeating the
  *bottom* vertex changes the bottom row (428 of 300k), so the rule is a test. The blitter path is
  identical whichever vertex is repeated (0 of 1466).
  Flat shading: each polygon's pen from the light dot product (Rubik's light model, same constants
  style).
- Double buffering as Rubik: draw into the hidden bitmap, show it with `ScrollVPort` + `WaitTOF` on
  graphics V39+, `MakeScreen` + `RethinkDisplay` below that; swap only between screen top + 8 and
  line 300 minus the longest call seen; `FLICKER` measures it.

### 5.6 Simulation

Fixed-point port of `SharkPilot`, `SharkMiss`, `WhalePilot` and the `InitFishs` start state
(`sim.c`), with our own 32-bit LCG (same generator in `tools/ref_model.py`) so a seeded run is
reproducible. Because the original is per frame at 40 fps, the Amiga advances the simulation in
**1/50 s ticks** with each per-frame increment scaled by 0.8 (0.020 s / 0.025 s, derived) and,
like Rubik, catches up at most five ticks per drawn frame, so creatures move at about the original
real-time speed at any frame rate. The look is calibrated against the original running on the PC
(`xscreensaver` GL hacks in WSL, M0), not against numbers alone.

## 6. Platform

Kickstart 1.3+, 68000, 512 KB, no FPU, V33 APIs only (`-mcrt=nix13 -m68000`). Window default;
`F` full screen. No ROMs or Commodore files in the repo. Does not require chip RAM beyond the two
screen buffers (64,000 bytes derived) plus the small tables; fast RAM unused (a stock A500 has none).

## 7. Tests (TDD: each red first)

| Test | Proves |
|---|---|
| `tests/run_model_test.sh` | C pilots and deformation vs `tools/ref_model.py` (float Python port of the original swim and steering), seeded, N frames: each projected vertex within 1 pixel; headings within 1/1024 turn |
| `tests/run_mesh_test.sh` | `mkmesh.py` output: polygon counts per LOD, every vertex group preserved, winding and normals consistent, hexagons triangulated |
| `tests/run_fill_test.sh` | assembly fill pixel-identical to C reference (Rubik's 300k-quad fuzz, plus triangles) under vamos |
| `tests/run_host_render_test.sh` | frame checksums for fixed seeds and frames, per LOD |
| `atlantissaver REPORT` on WinUAE KS1.3 + KS3.1 | state dump after N ticks equals the Python reference |
| `atlantissaver BENCH` | ticks per 20 frames per scene and LOD, recorded in DEVELOPMENT.md |
| `atlantissaver FLICKER` | swap never runs into the next frame's top (full screen) |
| memory | `AvailMem` unchanged after open/close twice; chip RAM matches the derived 64,000-byte budget |
| screenshots | `atlantissaver-ks13.png`, `-ks31.png`: look at them, do not assume |

## 8. Prove It

WinUAE A500 KS1.3 (master) and KS3.1 presets. Real hardware is not available; real-hardware
behaviour (including blitter timing and `UCopList` colour bands on a real 1.3 display) is **open**
and stated as untested in the readme, as Rubik's is.

## 9. Targets and budget (M0 measured; WinUAE cycle-exact A500 KS1.3, KS3.1 within 2 percent)

Per-item costs (measured, `spike/results/`):

| Item | Cost |
|---|---|
| Transform + project (C) | 176 us per vertex (+136 us per creature) |
| Deformation | about 32 us per mutable vertex |
| Cull + shade + depth key | 83 us per triangle (+201 us per creature) |
| Insertion sort | 7.3 n + 3.0 n^2 us (n visible polygons) |
| Triangle fill, blitter | 1.09 ms + 2.0 us per pixel |
| Triangle fill, CPU `fill.s` | 1.92 ms + 4.6 us per pixel |
| `BltClear` of 32000 bytes | 12.4 ms |
| Buffer swap | about 1.2 vertical blanks (24 ms); on 3.1 `RethinkDisplay` 2.4, `ScrollVPort` 1.0 |

Frame model vs measured (3 sharks + dolphin + whale, about 9000 visible pixels, KS1.3): error -11 to
+5 percent.

| Scene | Triangles | Blitter fps measured | CPU fps measured |
|---|---|---|---|
| L2 (23 / 44 / 39) | 152 | **5.69** | 4.24 |
| L1 (45 / 87 / 78) | 300 | 3.61 | 2.53 |
| All 7 creatures at L0 (original) | 849 | 1.33 | 1.01 |

Budget on the A500 (model, five creatures): **8 fps needs about 95 triangles submitted (about 43
drawn) on the blitter path, about 45 under the 70 percent frame rule; 12 fps needs about 40 and is
not reachable under the 70 percent rule.** The CPU path is not a target on the master machine; it
stays as a fallback (`NOBLIT`, and non-68000 CPUs where the blitter path is off).

| Item | Target | Status |
|---|---|---|
| A500 KS1.3 full screen, default scene (D1: 3 creatures at L2) | about 8 fps | 5 creatures at L2: **5.7 fps measured**; 3 creatures (shark, dolphin, whale) at L2: about 8 fps **predicted, to be measured in M2** |
| 68020/A1200 same binary | adaptive LOD fills the ladder up to L0 | **target**, measure when M2 runs |
| Frame budget | average <= 70 percent, worst <= 100 percent at the chosen rate | rule from the engineering standards; the 70 percent rule is not met at 8 fps on the A500 (note it in the readme) |
| Chip RAM | 64,000 bytes buffers + small | derived |
| Executable | < 80 KB | **target** |

**Decisions (Paul, 8.12.2026):**
- **D1, default scene on a stock A500: three creatures (shark, dolphin, whale) at L2, aiming for
  8 fps** (about 8 fps is predicted, not yet measured: M2 measures it). A second shark and more
  detail are added only if M2 speed-ups pay for them, and faster machines add creatures and detail
  through the adaptive ladder. Candidate speed-ups, none measured: draw the original's quads as
  quads (one fill instead of two), a 68000 transform (C costs about 1250 cycles per vertex), a
  triangle fast path in `fill.s`, an L3 of about 12 polygons for far creatures, and a QBlit queue so
  the CPU sets up the next triangle while the blitter fills.
- **D2, original quirks: replicate the original exactly** (including the shark wander flip that is
  effectively a no-op). `tools/ref_model.py` stays the oracle, so tests prove "same as the original".

## 10. Production

**Milestones** (no dates; each merges to `main` within 1-2 days after the gates):

| M | Content | Gate |
|---|---|---|
| M0 | **Spike** (measure before deciding): one shark at L0/L1/L2; N creatures; transform + deform + sort + fill cost per polygon on WinUAE; triangle-via-quad filler check; `UCopList` gradient on KS1.3; reference capture from the original (xscreensaver in WSL); fill in section 9 | numbers recorded, section 9 updated, decision on default LOD |
| M1 | `mkmesh.py`, meshes, `ref_model.py`, host model test red then green | model + mesh tests green |
| M2 | Renderer: transform, deform, sort, fill, window mode | host render test, REPORT diff on both KS |
| M3 | Full screen, double buffering, palette, gradient, FLICKER, blitter path | FLICKER clean, BENCH recorded |
| M4 | Simulation and scene polish, adaptive LOD, icons, README, `.readme`, release.sh | all gates, screenshots, Aminet checks |

**M0 status (8.12.2026): done.** Branches `m0-meshes` (mesh extraction, LOD decimation, float
reference model with a documented LCG, tests) and `m0-cost` (cost spike, triangle fuzz, `UCopList`
check) are merged to `main`. Remaining M0 item: look at an L0/L1/L2 render side by side, and run the
original for a look reference (not installed in WSL; not done).

**Work split:** hardware-critical work (fill, blitter, swap timing, any assembly) is kept apart
from everyday work (the C model, simulation, tools, docs) and from mechanical chores (gates,
goldens, packaging); at most 2 emulator jobs at once (shared emulator lock).

**Aminet:** `util/blank/atlantissaver.lha` (the existing Rubik is `util/blank/rubiksaver.lha`);
`Short:` `Swimming sharks and whales screensaver` (38 characters). Name checked 8.12.2026: no
`atlantissaver` package; the only Atlantis display packages are MorphOS/OS4 GL demos, not m68k.

**Open items:** (1) D1's 8 fps is predicted only: M2 measures it; (2) the 70 percent frame rule is not met at 8 fps; (3) look
check of L1/L2 meshes (thin tips lost); (4) interpenetration artefacts; (5) the verbatim licence notices are pasted at release
time; (6) no real-hardware proof.

## Appendix: corrections to the first draft

- The 8.8 fixed-point-in-16-bit plan, and a rotation routine with an unused `angle_y` and an
  off-by-one loop counter, are replaced by Rubik's verified 2.14 / 1024-angle formats and its
  tested render code.
- Atlantis is not skeletal: the body ripples by per-vertex sine offsets in groups, as above.
- The scene has seven creatures (not "three sharks and a whale") and relies on a z-buffer that the
  Amiga lacks: sorting is new work.
- Rubik and Saddle do not write Copper lists; they use OS screens and the blitter. The first
  draft's Copper module (data in a non-chip section, a `$0120` "BPLCON0" entry that is actually a
  sprite pointer, no restore of the system list) is not used. The gradient uses the OS `UCopList`.
- A priority of -120 is unnecessary; a screensaver at normal priority 0 that sleeps in
  `WaitTOF` behaves like Rubik. The priority is decided in M3 with a measured Workbench-responsiveness check.

## Version history

| Version | Date | Change |
|---|---|---|
| 0.1 | 8.12.2026 | First specification, from the xscreensaver sources as read 8.12.2026 |
| 0.2 | 8.12.2026 | M0 spike merged; D1 (3 creatures at L2) and D2 (replicate the original) decided by Paul: measured costs (section 9), polygon/vertex corrections (891 / 652), position range, triangle top-vertex rule, `UCopList` proved, L2 default, decisions D1 and D2 |
