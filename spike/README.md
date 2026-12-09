# Atlantissaver M0 spike: frame cost, triangle fill, UCopList

**Spike code** (SPEC section 10, M0): measured and documented, not production. Nothing here is
built by the top-level `build.sh`; M1/M2 write the real modules and may copy from here.

## What is here

| Path | What |
|---|---|
| `src/fill.s`, `src/blitfill.s` | copied unchanged from Rubik (`rubik/src`) |
| `src/fillref.c` | C reference fillers: `fr_quad` = Rubik's `fill_quad_c`, `fr_tri` = plain triangle fill with the same edge rules |
| `src/scene.c` | synthetic fish meshes (ring body + fins + padding vertices to reach a target V) and the pipeline pieces: 2.14 transform + `divs.w` projection, swim deformation, cull + shade + key, insertion sort |
| `src/atlcost.c` | `BENCH` (per-item costs), `SCENE` (end-to-end synthetic scenes, the model's validation), `REPORT` (blitter triangle check), `DONE` |
| `src/atlucop.c` | the `UCopList` water gradient check on a double-buffered custom screen |
| `src/common.c` | output to `Work:`, DateStamp ticks, VERTB counter, beam, the screen + Rubik's two swap methods, screenshot requests |
| `tests/tri_test.c`, `tests/run_tri_test.sh` | (B) fuzz: triangle via quad with a repeated vertex vs `fr_tri`, host and fill.s under vamos |
| `tests/scene_host.c` | host check of the synthetic meshes (counts, indices, cull sign) |
| `build.sh`, `run.sh`, `run-emu.ps1`, `presets/` | build the boot disk (only our two programs on it), run it in one WinUAE per Kickstart under the studio's shared emulator lock (`flock "$ATL_EMU_LOCK"`), harvest results |
| `model.py` | per-unit costs, frame model, prediction vs measurement from `results/` |
| `results/` | the raw files of every recorded run (`k13/`, `k31/`, `tri-*.txt`) |

## Running

    spike/tests/run_tri_test.sh 20000 top     # (B) PASS; `first` (the naive rule) FAILS (red)
    spike/run.sh k13 k31                      # WinUAE: cycle-exact A500 KS1.3 and A600-class KS3.1
    python3 spike/model.py                    # tables from results/k13 and results/k31

Presets: `presets/atl-m0-k13.uae` (A500, KS1.3, OCS, 512K chip + 512K slow, 68000 and blitter
cycle-exact) and `presets/atl-m0-k31.uae` (A600-class ECS, KS3.1, 2M chip + 1M fast, cycle-exact),
copied to `J:\amiga\presets` by `run.sh`.

## Recorded runs (8.12.2026, WinUAE 6.0.3)

| Folder | What ran | Note |
|---|---|---|
| `results/k13-run1` | KS1.3: REPORT, BENCH, SCENE, UCOP | BENCH/SCENE numbers used; REPORT used the first edge classifier (2 px window only), UCOP's VB-per-swap includes a screenshot pause |
| `results/k13-run2-aborted` | KS1.3: REPORT only | ended by hand (too slow edge search); not used |
| `results/k13-run3` | KS1.3: REPORT, UCOP | final REPORT and UCOP |
| `results/k31-run1` | KS3.1: REPORT, BENCH, SCENE, UCOP | final |
| `results/tri-*` | (B) fuzz, host and vamos, rules `top` (PASS) and `first` (FAIL: the red run) | |
| `results/model.txt` | `model.py results/k13-run1 results/k31-run1` | |

## Findings (details in `results/model.txt`)

- KS1.3 A500 (cycle-exact): transform + project 176 us per vertex (C, -O2); deformation ~32 us per
  mutable vertex; cull + shade + key 83 us per triangle; insertion sort 7.3 n + 3.0 n^2 us;
  triangle fill (quad filler, top vertex repeated) blitter 1.09 ms + 2.0 us/pixel, CPU (fill.s)
  1.9 ms + 4.6 us/pixel; BltClear of 32000 bytes 12.4 ms of blitter time; swap ~1.2 blanks.
  KS3.1 within 2 % (fast RAM does not help: 4 lores planes leave the CPU its slots).
- Synthetic 5-creature scenes: 300 triangles (L1) 3.6 fps blitter / 2.5 CPU; 152 (L2) 5.7 / 4.2;
  the original 849 (L0, 7 creatures) 1.3 / 1.0. The model predicts these within -11 % .. +5 %.
- (B) Triangles through the quad filler are pixel-identical to the triangle reference **only when
  the top vertex is repeated**; repeating the bottom vertex can change the bottom row.
- (C) The `UCopList` gradient works on KS1.3 and KS3.1 and survives both swap methods (300/300
  swaps each); `CloseScreen` frees it (AvailMem equal).

## M2: 68000 assembly kernels (branch m2-kernels)

The kernels themselves are in `../src/asm/` (`kernels.h` = interface and exact formulas,
`kref.c` = C references, `kglue.c` = table and pen set-up, `k_xform.s`, `k_deform.s`, `k_cull.s`,
`k_blittri.s`). Spike-side:

| Path | What |
|---|---|
| `tests/run_kfuzz.sh`, `tests/k_fuzz.c` | every kernel against its reference on a 68000 under vamos; the blitter kernels on a software blitter (`tests/ksim.c`, hook `tests/ksimhook.s`) against Rubik's `blit_quad`. `KSTUB=1`: stubs (red run), `KNEG=1`: a one-line bug in k_blittri.s (negative control) |
| `src/atlkern.c`, `kbuild.sh`, `krun.sh`, `run-kemu.ps1` | WinUAE benchmark disk `atl-m2k.adf` (KBENCH: per-item C vs assembly, KREPORT checksums on the real blitter; KSCENE: the M0 scenes with the C pipeline and with the kernels), result files `Work:atk-*`, folders `results/m2k-<tag>-<run>/`, all under the emulator lock |
| `tests/decl_host.c` | host: why the blitter path declines triangles in the scenes (they cross the screen edge) |
| `src/kpair_dropped.s`, `src/klist_dropped.s` | levers tried and dropped (pair merging: not pixel-identical; software pipeline: slower), with their runs |
| `model.py --m2 results/k13-run1 results/m2k-k13-r2` | M2 cost table, scene validation, triangle budget |

    spike/tests/run_kfuzz.sh 20000 20000 20000    # PASS (results/kfuzz.txt)
    spike/krun.sh r3 k13 k31                       # WinUAE, one machine at a time, emulator lock
