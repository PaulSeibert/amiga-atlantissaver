<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="288">
</p>

<h1 align="center">Atlantissaver</h1>

<p align="center">
  <b>Swimming sharks, a dolphin and whales for the classic Amiga, Kickstart 1.3 and up.</b><br>
  Freeware by Paul Seibert &middot; &copy; 2026 Desert Palms Software
</p>

<p align="center">
  <img src="docs/media/Screenshot.png" alt="Atlantissaver full screen on Kickstart 3.1: the dolphin and a whale in a blue sea (WinUAE)" width="640">
</p>

Atlantissaver is an Amiga port of the xscreensaver "atlantis" hack: sharks, a dolphin and a mother and baby whale
swim through a blue sea that fades from light at the surface to deep blue below, and every body ripples as it
swims. It is the 3D sibling of [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver): C and 68000
assembly, no FPU, fixed-point maths, a blitter polygon fill and true double buffering on a stock A500. Version 1.0.

## Contents

- [Screenshots](#screenshots)
- [Requirements](#requirements)
- [Download and install](#download-and-install)
- [Using it](#using-it)
- [Speed](#speed)
- [The water on Kickstart 1.3 and 3.x](#the-water-on-kickstart-13-and-3x)
- [Known limits](#known-limits)
- [Building from source](#building-from-source)
- [Testing](#testing)
- [Repository layout](#repository-layout)
- [Credits and license](#credits-and-license)

## Screenshots

All pictures are WinUAE captures of the real program; nothing is mocked up.

| Kickstart 1.3, OCS A500 (ten water bands) | Kickstart 3.1, ECS (smooth water) | A1200, AGA, Kickstart 3.1 |
|---|---|---|
| ![Kickstart 1.3](docs/media/Screenshot-ks13.png) | ![Kickstart 3.1](docs/media/Screenshot.png) | ![A1200](docs/media/Screenshot-a1200.png) |

The drawer on Workbench 1.3 and 3.1, with the shark icon (a double-click starts the saver full screen, tool type
`FULL`; a click quits it and the Workbench is back as it was):

| Workbench 1.3 | Workbench 3.1 |
|---|---|
| ![Workbench 1.3 drawer](docs/media/wb-ks13.png) | ![Workbench 3.1 drawer](docs/media/wb-ks31.png) |

The icons, shown on the 1.3 palette (tool, drawer, readme):

![The shark tool icon, the drawer icon and the readme icon](docs/media/icons.png)

## Requirements

- Any Amiga with Kickstart 1.3 or later (V33 APIs only; it runs unchanged on 2.x and 3.x), a 68000 or better, no FPU.
- 512 KB. Full screen takes about 101 KB of chip RAM (two 320x200x4 buffers and a scratch plane; 100,704 bytes
  measured on KS1.3 with the default bands, 101,408 with the smooth water). The program file is 78 KB.
- OCS, ECS or AGA: it opens an ordinary 16-colour screen and uses the blitter, nothing chipset-specific.

## Download and install

Release 1.0 is the archive `atlantissaver.lha` (drawer, program, icons, readme and a screenshot) with its
`atlantissaver.readme`; it is meant for Aminet as `util/blank/atlantissaver`. Unpack it anywhere and double-click the
shark. There is nothing to install: no libraries, no assigns, no prefs file.

## Using it

**From Workbench:** double-click the Atlantissaver icon. It starts full screen. Click the mouse or press `Esc` or
`Q` to quit. The icon's tool types (Information on the icon) are:

| Tool type | Meaning |
|---|---|
| `FULL` | full screen (switched on in the icon; remove it for a window on the Workbench screen) |
| `SCENE=n` | start with n creatures, 1 to 7 (in brackets in the icon: off) |
| `LOD=n` | fix the level of detail, 0 (the full original meshes) to 3 (the simplest) |
| `WATER=n` | 2 smooth gradient, 3 ten bands |
| `SCROLL` | the smooth water on Kickstart 1.3 too (slower there) |

An entry in brackets, like `(SCENE=3)`, is switched off, the usual Workbench way; take the brackets away to use it.
`NOBLIT` and `SEED=n` work as tool types too.

**From the CLI:**

```
atlantissaver [FULL] [SCENE n] [LOD n] [WATER 2|3] [SCROLL] [NOBLIT] [SEED n]
```

Without arguments it opens a window on the Workbench screen; `FULL` opens the full-screen display. `NOBLIT` fills the
polygons with the CPU only. `REPORT` (a deterministic self-test) and `BENCH` (renderer timing) write a text file to
`Work:`; they are what the tests use.

**Keys while it runs**

| Key | Action |
|---|---|
| `1` to `7` | that many creatures: 3 is a shark, the dolphin and the mother whale (the default); 5 adds two more sharks; 7 is four sharks, the dolphin and both whales; the scene starts again |
| `+` / `-` | one creature more or fewer |
| `L` | level of detail: automatic, then L0 (the full original) to L3 (the simplest) |
| `P` | palette style (three ways to light the creatures) |
| `G` | water: smooth gradient or ten bands (see below) |
| `H`, `Help` or `?` | show the keys (full screen: 10 seconds; window: in the title bar and in the CLI it was started from) |
| `F` | window / full screen |
| `Space` | pause |
| `Esc` or `Q` | quit (the close gadget works too; in full screen a mouse click quits as well) |

After a key that changes a setting, full screen shows the settings on the bottom line for 3 seconds, and the
window shows them in its title. The window title also shows the frame rate. The animation follows the clock, so
the animals swim at about the same speed whatever the frame rate.

## Speed

The live default scene, full screen, double-buffered, measured under WinUAE (cycle-exact), 150 frames:

| Creatures | A500, KS1.3 | A500, KS3.1 | A1200, KS3.1 |
|---|---|---|---|
| **3 (default)** | **11.3 fps**, 100 % of real time | **12.6 fps**, 100 % | **21.9 fps**, 100 % |
| 5 | 6.4 fps, 95 % | 6.8 fps, 97 % | 18.1 fps, 100 % |
| 7 | 4.2 fps, 67 % | 4.4 fps, 69 % | 13.1 fps, 100 % |

The A500 is a 68000 at 7 MHz with 512 KB chip RAM and 512 KB slow RAM (OCS under KS1.3, ECS under KS3.1); the A1200
is a 68EC020 at 14 MHz, AGA, 2 MB chip RAM. "Real time" is the share of the simulation's 50 Hz ticks that ran in
time. These are emulator numbers: **real hardware has not been tried**, so read them as a guide, not a promise.
The numbers come from `tests/emu/results/m5-r3` and are explained in [docs/SPEC.md](docs/SPEC.md) section 9.

## The water on Kickstart 1.3 and 3.x

Full screen, the sea fades from light to dark. On Kickstart 3.x it is a smooth gradient, one dithered colour per
screen line, swapped with `ScrollVPort`. Kickstart 1.3 has no `ScrollVPort`: every frame swap has to rebuild the
display with `MakeScreen` and `RethinkDisplay`, and a long colour list makes that slower. So on 1.3 the default is
ten soft bands (11.3 fps); the `SCROLL` option, or the `G` key, switches to the smooth water at a lower rate (9.8 fps).

## Known limits

- **Emulator only.** Every number and picture here comes from WinUAE; no real Amiga was available. Blitter timing and
  the colour bands on a real 1.3 display are untested. Kickstart 2.0 was not tried either.
- Simplified meshes: the original's creatures are cut down so a 68000 can draw them. Level of detail is chosen by
  hand (`L`), not automatically; the A1200 has room for more detail than it shows by default.
- No texture, no surface light, no sound. Painter's sort can show errors where two creatures overlap.
- On a 7 MHz machine more than three creatures run below real time (table above).

## Building from source

`./build.sh` (needs Docker with `amigadev/crosstools:m68k-amigaos`, and Python 3) builds `build/atlantissaver` and a
test boot disk `build/atl-m2.adf` (our program only). `./release.sh` builds the release archive `dist/atlantissaver.lha`
and `dist/atlantissaver.readme` and runs `tests/check-release.sh`. The original sources are fetched once by
`tools/fetch-original.sh` for the mesh tables and kept out of the repository. See
[docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Testing

- Host tests, no emulator (`tests/run-all-host.sh`): the simulation against a Python model of the original, the meshes,
  the fixed-point maths, the 68000 kernels under vamos, frame checksums, the hotkeys and the Workbench tool types.
- Boot-disk runs on WinUAE for KS1.3, KS3.1 and an A1200 (`tests/emu/run.sh`): `REPORT` equals the host, `BENCH` and
  `FLICKER` (the swap never runs into the next frame), the scripted hotkeys, memory round trips.
- A real Workbench double-click on KS1.3, KS3.1 and the A1200, on scratch copies of the author's own Workbench disks, with a memory check after each quit (`tools/wbdemo.sh`, local only).
- Release checks: `tests/check-release.sh` (readme format, version, archive contents, nothing that must not ship).

## Repository layout

```
src/            C sources, the 68000 kernels and fillers in assembly
tests/          host tests, boot-disk scripts, recorded emulator results
tools/          mesh, sine and atan table generators, the Python reference model, icon tools, Workbench test
art/            icon art
docs/           SPEC.md, DEVELOPMENT.md, media/
Atlantissaver.readme  the Aminet readme
```

## Credits and license

Atlantissaver was written by Paul Seibert, &copy; 2026 Desert Palms Software. It is based on the "atlantis" hack in
[xscreensaver](https://www.jwz.org/xscreensaver/), Copyright (c) E. Lassauge, 1998, from an original demo by
Mark J. Kilgard (1994) and Silicon Graphics, Inc. (1993, 1994), with later changes by Jamie Zawinski, David A. Bagley
and Daniel Brooks. The original permission notices must stay with every copy of this program; they are reproduced in
[LICENSE](LICENSE) and in the Aminet readme. Silicon Graphics, Inc. is not connected with this program and has not
endorsed it. It is the sibling of [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver), the
self-scrambling cube, and like it is based on an xscreensaver hack.

Atlantissaver is **freeware**. See [LICENSE](LICENSE) for the terms. In short: free to use and to copy
unchanged, including on Aminet, cover disks and collections; no warranty.

Built with [bebbo's amiga-gcc](https://github.com/bebbo/amiga-gcc) and libnix,
[amitools](https://github.com/cnvogelg/amitools) and LHa for UNIX, and tested in
[WinUAE](https://www.winuae.net/). Amiga is a trademark of its respective owner.

### More from Desert Palms Software

- [Oasis](https://github.com/PaulSeibert/amiga-oasis) - two-pane file manager (Aminet `util/dir/oasisfm`)
- [SysMon](https://github.com/PaulSeibert/amiga-sysmon) - live system monitor (Aminet `util/moni/sysmon-dps`)
- [Dowser](https://github.com/PaulSeibert/amiga-dowser) - disk inspector and rescue tool (Aminet `disk/salv/dowser`)
- [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver) - self-scrambling cube screensaver (Aminet `util/blank/rubiksaver`)
- [Saddle](https://github.com/PaulSeibert/amiga-saddle) - rotating wireframe saddle demo (Aminet `demo/misc/saddle`)

Everything above is freeware for the classic Amiga, Kickstart 1.3 and up.

<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="144">
</p>
