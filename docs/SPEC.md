# Atlantissaver: SPEC

Status: **v1.0, 9.12.2026: released as 1.0. M0 to M3 built and measured (68000 kernels, live D1 at real time); M4: the per-line water gradient (section 5.5); M5: runtime hotkeys (section 3), the A1200 measured, live D1 11.3 fps on KS1.3 (section 9); M6 (this version): icons and Workbench tool types, release archive, readme, screenshots (section 10). Adaptive LOD is not built: it is a 1.1 idea (section 11).** Written 8.12.2026. This is the contract. If an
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
- **Hotkeys (M5, `src/keys.c`, the same in both modes):** `1`..`7` (main row or keypad) that many creatures, `+` / `-`
  one more / fewer (1..7; the US and German key positions and the keypad); the scene restarts with them, as
  xscreensaver restarts a hack when its options change. Scenes (`keys_scene`): 1 the shark, 2 + the dolphin, 3 (D1,
  default) + the mother whale, 4 / 5 / 6 with 2 / 3 / 4 sharks (the original's `-num_sharks`), 7 all, the baby
  included. Sharks are always ticked (they share the random numbers); in scenes 1 and 2 the whale and dolphin that
  are not drawn are not ticked either (they use no random numbers after the start, so the shark stays exact: host
  test). `L` level of detail: auto, L0, L1, L2, L3, auto. `P` palette style 1, 2, 0 (section 5.5). `G` water: on
  graphics V39+ style 2 <-> 3; below V39 style 3 (default, `MakeScreen` + `RethinkDisplay`) <-> style 2 with `SCROLL`
  (ScrollVPort; the KS1.3 finding of section 5.5 stands: the full gradient on the old swap costs 1.6 fps, so G never
  selects that). `H`, `Help` or `?` (shift + the US "/" or the German "-" key) help: in full screen eight lines of
  text in pen 15 for 10 s (drawn only while shown, so it costs nothing otherwise), in a window the keys in the title,
  and in the CLI it was started from. After a key that changes a setting, full screen shows a status line for 3 s
  (at most 38 characters: the text has no clipping) and the window title shows it. `G` reopens the full screen (the
  copper list is rebuilt), `P` reloads the pens (`LoadRGB4`, or the dithered Workbench pens in a window).
- Command line: `atlantissaver` window; `atlantissaver FULL` starts full screen; `SCENE 1..7`, `LOD n`, `WATER 2|3`,
  `SCROLL` set the starting values of the hotkeys;
  `REPORT` prints a deterministic self-test; `BENCH` times the renderer headlessly;
  `FLICKER` (full screen) logs raster lines per swap; `NOBLIT` forces the CPU filler; `KEYS` (measurement build)
  presses every hotkey through input.device and logs what each did.
- The scene runs forever. Same random seed option for tests: `SEED n`.
- **Workbench start (M6, `src/wbargs.c`, host test `tests/test_wbargs.c`):** started from an icon there is no command
  line, so the tool types of the icon stand in for it, read with icon.library (V33): `FULL`, `NOBLIT`, `SCROLL`
  (flags; `FULL=NO`, `SCROLL=0`, `NOBLIT=OFF` switch one off), `SCENE=n`, `LOD=n`, `WATER=n`, `SEED=n` (a number is
  required). A name in brackets, `(SCENE=3)`, is switched off (the Workbench convention); anything else, and the test
  commands `REPORT` / `BENCH` / `KEYS`, is ignored, so a note in a tool type cannot start a test or print the
  usage text. The shipped icon has `FULL` on and `(SCENE=3)`, `(LOD=2)`, `(WATER=2)`, `(SCROLL)` as off examples
  (`tools/icon-args.sh`): a double-click on a screensaver opens the full-screen display, and a click, `Esc` or `Q`
  closes it. The stack of the icon is 8192 bytes. The options are parsed by hand (no `ReadArgs`), so on the CLI they
  are `SCENE 5`, not `SCENE=5`.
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
| L2 | decimated, about a quarter (M2 meshes: 24 / 39 / 46 polygons), vertex groups kept so the swim wave survives | **default on a stock A500** (D1); far creatures |
| L3 | about a tenth (10 / 16 / 16 polygons: shark / whale / dolphin; 9 / 16 / 16 vertices), added in M2 | creatures whose body is under 20 px long (`bodylen * 275 < 20 * depth`); `LOD n` forces one |

M2 counts per level (polygons / triangles / vertices / mutable vertices, `build/mesh/counts.txt`):
shark L0 97 / 128 / 74 / 38, L1 48 / 52 / 28 / 17, L2 24 / 26 / 15 / 9, L3 10 / 10 / 9 / 6; whale L0 161 / 184 /
115 / 62, L1 82 / 88 / 49 / 37, L2 39 / 42 / 27 / 21, L3 16 / 16 / 16 / 14; dolphin L0 181 / 211 / 126 / 67, L1 91 /
102 / 56 / 40, L2 46 / 48 / 30 / 23, L3 16 / 16 / 16 / 14. (The M0 numbers above, 48 / 79 / 90 and 24 / 39 / 45,
were from the first decimation; these replace them.)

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
- **Water gradient without redrawing it:** pen 0 is the background; its colour is changed per line
  (M4; M0 to M3 used ten bands) with an OS **user copper list** (`UCopList`: `CINIT`, `CWAIT`, `CMOVE`, `CEND`, graphics V33),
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
- **As built (M3).** Pens: 0 water (= band 0, the colour above the first copper MOVE), 1..8 near (intensity
  **0.5** to 1.0 of the original's material colour; M2 had 0.3), 9..14 the same six steps half way to the middle
  water colour (used beyond 140,000 tank units), 15 text. The bands run as in the original's `do_gradient`:
  **(0, .4, .7) at the top of the screen to (0, .025, .09) at the bottom** (M2 had them upside down, a bug;
  `tests/host_render.c` checks the order now). The original's ambient is only (0, .05, .1) with diffuse from
  above, so its creatures are dark-bellied too; on a 4-bit palette the M2 ladder from 0.3 left them dim against
  the middle and lower bands, so the default ladder starts at 0.5 (`render_palette_style` 1, **deviation, a
  look proposal for Paul**: style 0 = M2's ladder, style 2 = style 1 plus a highlight pen for the original's
  specular; screenshots of all three on both Kickstarts in `tests/emu/results/m3-r2/`).
  Window mode: a 256 x 160 off-screen bitmap (x doubled on a hires Workbench), focal 220, copied with
  `BltBitMapRastPort` after `WaitTOF`, pens dithered to the Workbench palette (`nearest_pens`), the title
  shows the frame rate. Full screen: 320 x 200 x 4, `UCopList` water gradient, blank pointer, any key or mouse
  click ends it; **no on-screen text** (the frame rate is in the window title and in `BENCH`/`FLICKER`).
  **Scenes (M3, option `SCENE`):** 3 (default, D1) = the original run with its own option `-num_sharks 1`: one
  shark, the dolphin and the mother whale drawn and simulated; the baby whale is not ticked (it is never drawn
  in D1 and steers nothing, so this changes nothing that is shown); 5 = `-num_sharks 3`, three sharks, the
  dolphin and the mother whale; 7 = the original's default, all seven drawn and simulated. `REPORT` keeps the
  seven-creature simulation. The model test proves the one-shark scene against `tools/ref_model.py --sharks 1`.
- **Water as built (M4, `render_water`, `render_water_copper`).** Paul found the ten flat bands not good enough. A
  4-bit DAC has only 6 green and 10 blue steps between the original's top (0, .4, .7) and bottom (0, .025, .09), so
  even one colour per line gives at best 16 bands, and quantising green and blue on their own puts cyan bands where
  green steps before blue. Built instead: a path of ten DAC colours along the ideal line that steps green and blue
  together or blue alone (06A 059 048 047 036 035 024 013 012 001), and each line dithered between the two path
  colours around its ideal colour by a **static** 4-line ordered pattern (thresholds 1/8, 5/8, 3/8, 7/8; nothing
  changes from frame to frame, so it cannot shimmer). Neighbouring lines differ by at most one DAC step and never in
  green alone. Measured on the host (`tests/host_render.c`, 8-bit units, per channel, colour averaged over 4 lines
  against the ideal averaged the same way): **M3 bands max 22.5 / mean 9.5; M4 (style 2) max 7.7 / mean 2.9**; 97
  colour changes = 97 copper WAIT + MOVE pairs + CEND = 195 user copper instructions (bound 160 pairs), one UCopList
  buffer (6 bytes per entry). The last line is the darkest colour 001, because it also fills the PAL border below
  the 200-line screen. Pens 1..15 are unchanged (the far pens keep M3's middle water 035), so creature pixels and
  `REPORT` do not change. Real-display look is unproven (WinUAE only; on a CRT the 4-line pattern should blend better
  than on the line-doubled WinUAE window).
- **The swap decides how rich the water can be (M4, measured on WinUAE A500 KS1.3).** `MakeScreen` + `RethinkDisplay`
  merges the user copper list into the hardware list on every swap (MrgCop), and the call waits for the vertical
  blank: with 0 to 25 copper pairs it takes one frame, with 35 one or two, with 50 and more two. The full gradient on
  that path dropped live D1 from 8.6 to 7.0 fps (same build, same run). `ScrollVPort` below V39 does reach the copper
  list on KS1.3 (4 of 4 swaps checked in the running list) but takes about 216 raster lines per call there (76 on
  KS3.1), and live D1 with the full gradient ran at 8.3 fps, below the 8.6 of M3's configuration, with 1 of 150 calls
  running into the next frame in scenes 5 and 7 in one run (0 in the next). **Decision (rule set before the
  measurement: ScrollVPort on KS1.3 only if clean and at least 8.6 fps): not met.** A shorter list on the old path
  costs too: 25 pairs (soft two-line seams) ran live D1 at 8.3 fps, the same as `SCROLL`, so the merge costs about
  0.2 ms per pair per frame. So: **graphics V39+ (ScrollVPort) shows style 2; below V39 (`MakeScreen` +
  `RethinkDisplay`, as before) shows style 3**, the same hue-keeping path with **9 changes, as many as M3's bands**:
  ten bands, each centred on its own colour, chosen by a dynamic program over the 200 lines (4-line average error max
  10.6 / mean 5.3 against M3's 22.5 / 9.5: M3 showed each band's top colour, with blue jumps of two DAC steps and a
  cyan band). Options: `WATER 2` / `WATER 3` force a style; `SCROLL` uses ScrollVPort below V39 too and so shows the
  full gradient (8.3 fps on KS1.3, against 8.6). **Paul to choose for KS1.3:** smooth water at 8.3 fps (`SCROLL`) or
  the centred bands at 8.6 fps (default).
- Double buffering as Rubik: draw into the hidden bitmap, show it with `ScrollVPort` + `WaitTOF` on
  graphics V39+, `MakeScreen` + `RethinkDisplay` below that (option `SCROLL`: ScrollVPort there too); swap only
  between screen top + 8 and line 300 minus the longest call seen; `FLICKER` measures it.

### 5.6 Simulation

Fixed-point port of `SharkPilot`, `SharkMiss`, `WhalePilot` and the `InitFishs` start state
(`sim.c`), with our own 32-bit LCG (same generator in `tools/ref_model.py`) so a seeded run is
reproducible. Because the original is per frame at 40 fps, the Amiga advances the simulation in
**1/50 s ticks** with each per-frame increment scaled by 0.8 (0.020 s / 0.025 s, derived) and,
catches up at most **eight** ticks per drawn frame (M3; Rubik's five cannot reach real time below 10 fps),
so creatures move at the original's real-time speed down to 6.25 fps. M2 measured 29 ms per tick of the
seven creatures in C (the world ran at 47 percent of real time). **M3 kept the 1/50 s tick and its exactness
(D2)** and removed the cost: every libgcc call in the tick (`__mulsi3`, `__udivsi3`, `__muldi3`, `__umodsi3`)
is replaced by exact integer code (`src/imath.h`: `mulu.w` products, 64-bit products from four `mulu.w`,
shift-subtract quotients, one `divu` for the random modulo), so the states are bit for bit those of M2
(`REPORT` unchanged on the host, under vamos and on both Kickstarts); and the D1 scene simulates its three
creatures (above). One tick: **4.0 ms** for the D1 scene, 10.4 ms for five creatures, 14.4 ms for seven (M2:
28.8). No coarser tick was needed. The look is calibrated against the original running on the PC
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
| screenshots | `docs/media/Screenshot.png` (KS3.1), `Screenshot-ks13.png`, `Screenshot-a1200.png`: look at them, do not assume (M6) |
| Workbench start (M6, local only) | `tools/wbdemo.sh ks13` and `ks31`: a double-click on the icon through input.device on a scratch copy of the user's own Workbench disk starts the saver full screen (tool type `FULL`), a click quits it, `memlog` shows the free memory before and after |
| release (M6) | `tests/check-release.sh`: readme header, widths, LF, version against `src/version.h` and the `$VER` of the binary, archive listing, no ROM or disk image or Workbench file, e-mail and name audit of the files and the history |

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
| A500 KS1.3 full screen, default scene (D1: 3 creatures at L2) | about 8 fps | **M5: 11.3 fps live at 100 percent of real time** (KS3.1 12.6; M3 8.6 / 8.9); worst case all three close in view 8.2 fps (KS3.1 9.3; M3 6.8 / 7.7) |
| 68020/A1200 same binary | adaptive LOD fills the ladder up to L0 | **M5 measured, LOD still fixed:** live D1 21.9 fps, scene 7 13.1 fps (blitter filler on the 68020 since M5); the ladder is not built |
| Frame budget | average <= 70 percent, worst <= 100 percent at the chosen rate | rule from the engineering standards; the 70 percent rule is not met at 8 fps on the A500 (note it in the readme) |
| Chip RAM | 64,000 bytes buffers + small | derived |
| Executable | < 80 KB (81,920 bytes) | 77,508 bytes release (M5: cold code at `-Os`; M4 80,716); the measurement build (`ATL_MEASURE=1`, used by `tests/emu/run.sh`) 84,128 |

**M2 measured (9.12.2026, `atlantissaver BENCH` and `FLICKER`, WinUAE cycle-exact A500, results in DEVELOPMENT.md).**
Scene: the shark, the dolphin and the mother whale at fixed poses, all in view (M2 default, D1), 40 frames per timing.

| Case | KS1.3 | KS3.1 |
|---|---|---|
| L2, blitter (109 polygons, 53 drawn, 72 vertices) | **7.1 fps** | **7.9 fps** |
| L2, CPU fill (`NOBLIT`) | 5.4 fps | 5.6 fps |
| L1, blitter (221 / 107 / 133) | 4.2 fps | 4.6 fps |
| L0, blitter (439 / 205 / 315) | 2.2 fps | 2.4 fps |
| L3, blitter (42 / 21 / 41) | 12.5 fps | 14.0 fps |
| auto LOD (picks L2 for these poses) | 7.0 fps | 7.9 fps |

Time split of one L2 frame (us; KS1.3 / KS3.1): transform + deform 36000 / 36000, clear 13500 / 9500, cull + shade +
sort 37500 / 34500, fill 54500 / 46500. The 8 fps target is **missed on KS1.3 (7.1) and met on KS3.1 (7.9, 125 ms)
only just**: the C transform costs more than the M0 model (36 ms for 72 vertices, about 500 us per vertex with
deformation and matrices) and cull + shade + sort costs 340 us per polygon, four times the M0 figure.

**The simulation is the larger problem.** One 1/50 s tick of all seven creatures: **28.8 ms** (both Kickstarts;
47.9 ms before the shark-proximity early-out), of which about 10 ms are `atan2_a` (0.8 ms each, 8 per tick) and
`hyp_l` (0.85 ms, 4 per tick); the other 19 ms are the 7 heading steps (two `sin30` + `cos30` pairs at 0.3 ms and
three 64-bit products each), the random-number modulo and the tail phases. The real loop (simulation + draw, catch-up capped at 5 ticks per frame) runs at **4.9 fps on
KS3.1 and the world advances at 48 percent of real time** (295 of 603 due ticks); KS1.3 4.7 fps and 47 percent. So the
M2 default scene does not reach 8 fps with the SPEC 5.6 tick model. Options for Paul (D1/D2 are not touched
here): 68000 kernels for `atan2_a`, `hyp_l` and the heading step (M3, needs amiga-hw), a coarser tick (25 Hz, steps
x 2: changes the exactness claim of D2 in the small), or fewer simulated creatures (not possible while the RNG draw
order of all four sharks must match the reference).

| Real loop, seed 1 | KS1.3 | KS3.1 |
|---|---|---|
| fps / share of real time | 4.7 fps / 47 percent | 4.9 fps / 48 percent |

`FLICKER` (full screen, 150 frames of the poses, double-buffered): KS1.3 `MakeScreen` + `RethinkDisplay` 6.2 fps,
swap call 0 to 311 lines (average 180), **clean** (the new copper list always spans a vertical blank, 150 of 150);
KS3.1 `RethinkDisplay` 5.0 fps, **clean** (150 of 150), `ScrollVPort` 6.2 fps, call 76 to 80 lines, **0 of 150 ran
into the next frame: clean**. `REPORT` (125 lines: seeded state after 0, 100 and 500 ticks, projected vertices,
frame checksums of nine seeded frames) is **byte-identical to the host on KS1.3, KS3.1, and on the 68000 build
under vamos**; the executable is 69,696 bytes (target < 80 KB).

**M3 measured (8.12.2026, kernels integrated, branch `m3-int`; raw files in `tests/emu/results/m3-r1`, `-r2`,
`-r3`, `-r4`).** The saver as it runs (`FLICKER`, full screen, the scene simulated in real time with catch-up 8,
swap every frame, 150 frames; KS1.3 `MakeScreen` + `RethinkDisplay`, KS3.1 `ScrollVPort`):

| Live scene | KS1.3 | KS3.1 |
|---|---|---|
| **3 (D1: shark, dolphin, whale), L2** | **8.6 fps, 100 percent of real time** | **8.9 fps, 100 percent** |
| 5 (three sharks, dolphin, whale) | 5.1 fps, 80 percent | 5.2 fps, 82 percent |
| 7 (all, the original's default) | 3.6 fps, 57 percent | 3.6 fps, 58 percent |

FLICKER clean in all of them (every `RethinkDisplay` spanned a vertical blank; no `ScrollVPort` call ran into the
next frame). `BENCH` (no display swap): the D1 real loop over 250 frames 11.4 fps (slowest 50 frames 10.3) KS1.3,
12.6 (11.2) KS3.1, both at 100 percent; with the C kernels (`NOKERNEL`) 10.1 / 11.0. Worst case, all three creatures
posed close in view (53 polygons filled) with the D1 simulation ticking behind: **6.8 fps KS1.3, 7.7 fps KS3.1**
(C kernels 6.0 / 6.6), so a frame where all three come close at once falls below 8 fps. Render only, posed:
8.4 / 9.6 fps (C kernels 7.4 / 8.2; M2 7.1 / 7.9). The kernels: transform + project 145 us per vertex (C 169,
68000 cycle profile), cull + shade + key, deformation, triangles on the blitter through `k_blit_tri` with a 64 px
guard band (clipped triangles no longer fall back to the C filler); all bit-identical to the C references
(`REPORT` byte-identical between the C and the assembly kernels on the host, under vamos and on both Kickstarts).
Executable 79,600 bytes (target < 80 KB: close); chip RAM adds the guard-band scratch plane (18,424 bytes).

**M4 water measured (9.12.2026, WinUAE cycle-exact A500, raw files in `tests/emu/results/m4-r2`, `-r4`, `-r5`,
`-final`; `FLICKER` of the measurement build).** Live D1, 150 frames, same build and run unless noted:

| Live D1 | KS1.3 | KS3.1 |
|---|---|---|
| as M3 (ten bands; KS1.3 `MakeScreen` + `RethinkDisplay`) | 8.6 fps | 8.9 fps |
| **M4 default** (KS1.3 style 3, 9 changes; KS3.1 style 2, 97 changes, ScrollVPort) | **8.6 fps** (874 ticks against 872) | 8.9 fps |
| full gradient with `MakeScreen` + `RethinkDisplay` (run m4-r2) | 7.0 fps | - |
| 25 changes with `MakeScreen` + `RethinkDisplay` (run m4-r5) | 8.3 fps | - |
| full gradient with `SCROLL` (ScrollVPort, 216 lines per call on KS1.3) | 8.3 fps | 8.9 fps |

FLICKER clean in all of them on the default swap; one `SCROLL` run on KS1.3 had 1 of 150 calls into the next frame
in scenes 5 and 7. One `MakeScreen` + `RethinkDisplay` on KS1.3 waits for the vertical blank and takes 312 raster lines
with 0 to 25 copper pairs, 394 with 35, 625 from 50. Open, draw, close three times returns all memory (0 bytes, both
swaps, both Kickstarts). The full gradient adds 1,760 bytes per open screen (about 700 of it chip) over M3's bands.
`REPORT` byte-identical to the host on both Kickstarts; `BENCH` unchanged (no display involved).

**M5 measured (9.12.2026, WinUAE cycle-exact; raw files in `tests/emu/results/m5-r1` (KS1.3, M4 renderer and swap with
the hotkeys), `m5-r2` (A1200 and KS3.1 with the exact C speed-ups, M4 swap), `m5-r3` (the M5 build on all three)).**
The saver as it runs (`FLICKER`, full screen, the scene simulated in real time with catch-up 8, swap every frame,
150 frames; KS1.3 `MakeScreen` + `RethinkDisplay` in the swap task, KS3.1 and A1200 `ScrollVPort`; A1200 = 68EC020
14 MHz, AGA, KS3.1, 2 MB chip, no fast RAM):

| Live scene | KS1.3 A500 | KS3.1 A500 (ECS) | A1200 |
|---|---|---|---|
| **3 (D1)** | **11.3 fps** (M4 8.5), 100 percent real time | **12.6 fps** (M4 8.9) | **21.9 fps** (r2, CPU filler: 16.3) |
| 5 | 6.4 fps (M4 5.0), 95 percent | 6.8 fps (M4 5.2) | 18.1 fps (r2 12.8) |
| 7 | 4.2 fps (M4 3.6), 67 percent | 4.4 fps (M4 3.6) | 13.1 fps (r2 8.8) |
| 3 with M4's swap order (same run) | 10.0 fps | 11.0 fps | 17.1 fps |
| 3 with `SCROLL` (full gradient) | 9.8 fps (M4 8.2) | - | - |

`BENCH` (no display swap), KS1.3 / KS3.1 / A1200: D1 real loop 14.6 / 15.7 / 36.7 fps (M4 11.4 / 12.6 / -);
the worst case, all three creatures posed close in view with the D1 sim ticking, **8.2** / 9.3 / 20.1
fps (M4 6.8 / 7.7), so the D1 worst case is now above 8 fps on KS1.3; render only, L2 posed, 10.0 / 11.4 /
21.5 fps (M4 8.4 / 9.6). One D1 tick 3.6 ms (M4 4.0). What made it (DEVELOPMENT.md, section M5; every change
keeps every bit: goldens, REPORT, model test): `atan2_a` / `hyp_l` 28 percent faster, matrices with 6 products per
rotation instead of 27, the swim offsets from one phase base, the frame's clear overlapping the first creature's math
(M4 waited for it), the next frame's sim ticks inside the swap (on KS1.3 in a swap task, worth 1.3 fps in the same run),
and on a 68020 the blitter filler. FLICKER clean on all three (KS1.3: every RethinkDisplay spanned a vertical blank;
KS3.1 and A1200: no ScrollVPort call into the next frame). REPORT byte-identical to the host on all three. The memory
round trip with every hotkey returns all memory after one warm-up cycle (KS1.3 0 bytes also without it; KS3.1 and A1200
lost 6,944 bytes over the first three cycles without it: one-time system allocations, unverified which). Executable:
release 77,508 bytes (M4 80,716), measurement build 84,128.

**A1200 findings (run m5-r2, M4 swap).** (1) The blitter filler was off on a 68020 (Rubik's rule, "the CPU filler wins
there"); forced on, it rendered L2 at 20.0 fps against 15.4 with the CPU filler and the posed loop at 18.6 against 14.4,
so M5 turns it on for 68020+ (`k_blit020`; 68030/040 and fast-RAM machines are not measured). (2) The 68000 kernels are
not slower than C on the 68020: L2 15.5 fps against 15.2 with `NOKERNEL`. (3) More detail fits: render only (m5-r3, blitter) L1 13.5, L0
7.6 fps (KS3.1 A500: 6.2 / 3.1), so the adaptive ladder of section 5.2 (not built) would pick L1 for near creatures
there; `LOD 1` or the `L` key gives it by hand. (4) **AGA 24-bit water (spec item, not built):** AGA can set 8 bits per gun per line
(BPLCON3 LOCT and two COLOR00 moves per line, about 1,000 copper moves for 200 lines, free with ScrollVPort), which would
remove the dither texture of style 2. Not built because section 1 keeps AGA-only features out of 1.0 and the copper
list would have to repeat graphics' own BPLCON3 value for the screen (bank and sprite bits), which the OS does not
hand out below a V39 `VideoControl` tag set; a candidate for after 1.0.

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
- **M3 status of D1: met in the live loop** (8.6 fps KS1.3, 8.9 fps KS3.1, world at 100 percent of real time),
  not in the worst case of all three creatures close in view (6.8 / 7.7 fps). **For Paul to confirm:** the D1 scene
  is the original with `-num_sharks 1` (exact against the reference with that option) rather than one shark out of
  the four the original simulates by default (not exact: the sharks steer around each other and share the random
  numbers), and the default palette ladder starts at 0.5 (section 5.5).

## 10. Production

**Milestones** (no dates; each merges to `main` within 1-2 days after the gates):

| M | Content | Gate |
|---|---|---|
| M0 | **Spike** (measure before deciding): one shark at L0/L1/L2; N creatures; transform + deform + sort + fill cost per polygon on WinUAE; triangle-via-quad filler check; `UCopList` gradient on KS1.3; reference capture from the original (xscreensaver in WSL); fill in section 9 | numbers recorded, section 9 updated, decision on default LOD |
| M1 | `mkmesh.py`, meshes, `ref_model.py`, host model test red then green | model + mesh tests green |
| M2 | Renderer: transform, deform, sort, fill, window mode (built 9.12.2026, shell and full screen included) | host render test, REPORT diff on both KS |
| M3 | Full screen, double buffering, palette, gradient, FLICKER, blitter path | FLICKER clean, BENCH recorded |
| M4 | Simulation and scene polish, adaptive LOD, icons, README, `.readme`, release.sh | all gates, screenshots, Aminet checks |
| M6 | Release 1.0 (branch `m6-release`): shark, drawer and readme icons, Workbench tool types, version 1.0 in `src/version.h` with a `$VER` that survives `--gc-sections`, `release.sh` and `tests/check-release.sh`, README, Aminet readme, screenshots; adaptive LOD is moved to 1.1 | `check-release.sh`, host and emulator suites, the Workbench double-click on KS1.3 and KS3.1 |

**M0 status (8.12.2026): done.** Branches `m0-meshes` (mesh extraction, LOD decimation, float
reference model with a documented LCG, tests) and `m0-cost` (cost spike, triangle fuzz, `UCopList`
check) are merged to `main`. Remaining M0 item: look at an L0/L1/L2 render side by side, and run the
original for a look reference (not installed in WSL; not done).

**Work split:** hardware-critical work (fill, blitter, swap timing, any assembly) is kept apart
from everyday work (the C model, simulation, tools, docs) and from mechanical chores (gates,
goldens, packaging); at most 2 emulator jobs at once (shared emulator lock).

**M6 status (9.12.2026): done, see the version history.** Release layout (`release.sh`): `atlantissaver.lha` holding
`Atlantissaver.info` (drawer), `Atlantissaver/Atlantissaver` (the release executable, 78,640 bytes, not the measurement
build), its `.info` (tool icon with the tool types above), `Atlantissaver.readme` and its `.info` (default tool
`SYS:Utilities/More`) and `Screenshot.png`; beside it `atlantissaver.readme`. `release.sh` refuses to run while the readme
has a `@@` marker or the `DRAFT` line, or while `docs/media/Screenshot.png` is missing. No ADF goes in the archive.
Uploading to Aminet needs Paul's direct approval; the `Uploader:` line stays the placeholder in the repository.

**Aminet:** `util/blank/atlantissaver.lha` (the existing Rubik is `util/blank/rubiksaver.lha`);
`Short:` `Swimming sharks and whales screensaver` (38 characters). Name checked 8.12.2026: no
`atlantissaver` package; the only Atlantis display packages are MorphOS/OS4 GL demos, not m68k.

**M2 status (9.12.2026): done in C, with two findings (section 9): 8 fps is 7.1 (KS1.3) / 7.9 (KS3.1) for the render
alone, and the simulation costs 29 ms per tick, so the live scene runs below 5 fps and below real time.**

**M3 status (8.12.2026, branch `m3-int`): kernels integrated, simulation cost solved without changing D2, D1 met in
the live loop (section 9).**

**Open items:** (1) M5: the D1 worst case is 8.2 fps on KS1.3 (M4 6.8) and live D1 11.3 fps; the stretch goal
12.5 fps (80 ms a frame) is not reached; the largest remaining cost is the blitter triangle set-up (about 590 us of
CPU per triangle, `fill` about 40 ms of a posed frame), then the transform (24 ms with the deformation); (2) the 70
percent frame rule is not met at 8 fps; (3) look check of L1/L2 meshes (thin tips lost) and, seen in the
host pictures of the CPU filler (`tests/run_palette_preview.sh`), creatures that break into slivers with water
showing through at every LOD, also with back-face culling off (the blitter screenshots look solid): to be
explained; (4) interpenetration artefacts; (5) the verbatim licence notices are pasted at release time; (6) no
real-hardware proof; (7) Paul's confirmations of the D1 scene and the palette (section 9); (8) the KS1.3 water: centred bands at 8.6 fps
(default) or the smooth gradient with `SCROLL` at 8.3 fps (section 5.5; M5: 11.3 against 9.8 fps); (9) adaptive LOD (section 5.2)
is not built: the A1200 has room for L1 (render only 9.3 fps with the CPU filler, more with the blitter); (10) AGA
24-bit water (section 9, M5 A1200 findings), after 1.0; (11) the 68020 blitter rule is measured on a stock A1200 only.

## 11. After 1.0: ideas for 1.1 (none of this is built; each needs a measurement and a red test first)

- **Automatic detail selection** (section 5.2's ladder: the automatic mode of the `L` key picks L2, or L3 for far creatures, from the distance alone and does not look at the machine). Pick the
  mesh level per creature from its distance and from the measured frame time, so an A1200 would show L1 on near
  creatures without a key press (render only 13.5 fps at L1 against 21.5 at L2 on the A1200, section 9) and an A500
  stays at L2/L3. The 70 percent frame rule needs a controller that cannot oscillate (hysteresis, a step at most once
  a second); the model test must stay bit-exact because the level never enters the simulation.
- **AGA 24-bit water** (section 9, A1200 findings): 8 bits per gun per line through `BPLCON3` LOCT and two `COLOR00`
  moves per line removes the dither texture of style 2. Needs the screen's own `BPLCON3` value, which the OS hands
  out only through V39 `VideoControl`; a separate code path, so section 1's "no AGA-only features" becomes a choice
  made at run time, with the same picture on OCS and ECS.
- A time-out start by our own input handler (section 3, stretch), the same for Rubiksaver, so that the two are real
  screensavers and not only things to run.
- Look-and-feel fixes found while measuring: the slivers at every LOD of the CPU filler (section 10, open item 3), the
  overlap artefacts of the painter's sort (open item 4), the 68030/040 blitter rule (open item 11).
- Real-hardware proof: the colour bands on a real 1.3 display, `ScrollVPort` timing on a real A1200 and blitter timing
  on a real A500. Someone with the machines has to run `tests/emu/` disk and send the files back.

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
| 0.3 | 9.12.2026 | M1/M2 built and measured: L3 mesh level and exact counts, palette ladder from 0.3, window and full-screen shell, `REPORT` equal on both Kickstarts, `BENCH` and `FLICKER` numbers, finding that the 1/50 s tick simulation (29 ms per tick in C) cannot run in real time on a stock A500, section 5.6 and 9 updated |
| 0.5 | 9.12.2026 | M4 water: per-line copper gradient dithered along a hue-keeping DAC path (style 2) on V39+; on KS1.3 the swap (`MakeScreen` + `RethinkDisplay`) merges the copper list every frame, so below V39 the same path as 9 centred bands (style 3, M3's cost); option `SCROLL` (ScrollVPort below V39, full gradient, 8.3 fps); measurement code behind `ATL_MEASURE` |
| 0.6 | 9.12.2026 | M5: runtime hotkeys (1..7 and +/- creatures, L, P, G, H), scenes of 1..7 creatures, help and status text; A1200 preset and measurements, the blitter filler on 68020+; bit-exact speed-ups and the sim inside the swap: live D1 11.3 fps KS1.3, 12.6 KS3.1, 21.9 A1200; AGA 24-bit water recorded as a spec item |
| 1.0 | 9.12.2026 | M6 release: icons and Workbench tool types (section 3), `src/version.h` and the `$VER` string read from code, `release.sh` / `tests/check-release.sh` (section 7, 10), screenshots, README and Aminet readme; the 1.1 ideas of section 11 (automatic detail selection, AGA 24-bit water) |
| 0.4 | 8.12.2026 | M3 integration: 68000 kernels behind the kernel boundary (`NOKERNEL` keeps the C path), scenes 3 / 5 / 7 (D1 = `-num_sharks 1`, baby not ticked), exact libgcc-free tick (4.0 ms D1), catch-up 8, gradient right way up, palette ladder from 0.5 (proposal), live D1 8.6 fps KS1.3 / 8.9 KS3.1 at 100 percent real time |
