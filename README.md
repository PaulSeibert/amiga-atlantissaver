<p align="center">
  <img src="docs/media/dps_logo_amiga.png" alt="Desert Palms Software" width="288">
</p>

<h1 align="center">Atlantissaver</h1>

<p align="center">
  <b>Swimming sharks, a dolphin and whales for the classic Amiga, Kickstart 1.3 and up.</b><br>
  Freeware by Paul Seibert &middot; &copy; 2026 Desert Palms Software
</p>

> **Status: milestone M5 (work in progress, not released).** The simulation, the renderer and the
> window / full-screen shell run on Kickstart 1.3 and 3.1 and on an A1200 (WinUAE) with the default scene of a
> shark, a dolphin and the mother whale; hotkeys change the scene while it runs. Measured speeds are in [docs/SPEC.md](docs/SPEC.md) section 9. The finished
> README (screenshots, GIF, download links) comes with 1.0.

---

Atlantissaver is an Amiga port of the xscreensaver "atlantis" hack: four sharks, a dolphin and a
mother and baby whale swim through a blue sea, their bodies rippling as they swim. It is the 3D
sibling of [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver): C and 68000
assembly, no FPU, fixed-point maths, a blitter polygon fill and true double buffering on a stock A500.

## Contents

- [Features](#features)
- [Download and install](#download-and-install)
- [Known limits](#known-limits)
- [Building from source](#building-from-source)
- [Testing](#testing)
- [Repository layout](#repository-layout)
- [Credits and license](#credits-and-license)

## Features

- The original's seven creatures with the original swim and steering behaviour (SPEC section 4).
- Several levels of mesh detail chosen at run time from distance and measured frame time, so one
  binary suits an A500 and an A1200.
- Window and full-screen modes, `REPORT`, `BENCH`, `FLICKER` as in Rubiksaver.
- Keys while it runs: `1`-`7` and `+`/`-` set the number of creatures (default 3: a shark, the dolphin and the
  mother whale), `L` the level of detail (auto, L0 to L3), `P` the palette style, `G` the water gradient, `H`,
  `Help` or `?` shows the keys, `F` window / full screen, `Space` pause, `Esc` or `Q` quit (a click quits in
  full screen).

## Download and install

Not released yet. The release will ship `Atlantissaver.lha` (Aminet `util/blank`),
`Atlantissaver.readme` and a boot disk image.

## Known limits

Frame rate unknown until milestone M0; simplified meshes; no texture or surface light; painter's
sort can show errors where two creatures overlap; not tested on real hardware.

## Building from source

`./build.sh` (needs Docker with `amigadev/crosstools:m68k-amigaos`, and Python 3) builds
`build/atlantissaver` and a test boot disk `build/atl-m2.adf`. Run it as `atlantissaver [FULL] [NOBLIT]
[SCENE 1..7] [SEED n] [LOD n] [WATER 2|3] [SCROLL]`; the keys are listed under [Features](#features). `REPORT`,
`BENCH`, `FLICKER` and (measurement build) `KEYS` are the test commands (see [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)).

## Testing

Host model test against a Python reference, mesh and fill tests, boot-disk `REPORT`/`BENCH`/`FLICKER`
on WinUAE KS1.3 and KS3.1 (SPEC section 7).

## Repository layout

```
src/            C sources and the two assembly fillers from Rubik (milestone M2)
tests/          host tests, vamos fill test, boot-disk scripts
tools/          mksin.py, mkatan.py, mkmesh.py, ref_model.py, gen-build.sh, mkicon.py
art/            icon art (placeholders until M4)
docs/           SPEC.md, DEVELOPMENT.md, media/
Atlantissaver.readme  Aminet readme (draft)
```

## Credits and license

Atlantissaver was written by Paul Seibert, &copy; 2026 Desert Palms Software. It is the sibling of [Rubiksaver](https://github.com/PaulSeibert/amiga-rubik-screensaver), the self-scrambling cube, and like it is based on an xscreensaver hack: see [LICENSE](LICENSE) for the original notices, which must stay with every copy.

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
