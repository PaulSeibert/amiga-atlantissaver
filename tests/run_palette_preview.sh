#!/bin/bash
# Host pictures of the full-screen scene with the water gradient for each palette style (render_palette_style):
# build/palette/style-N-{poses,sim}.png. Look at them; a dev tool, not a pass/fail test.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/palette
tools/gen-build.sh >/dev/null
gcc -O2 -Wall -fwrapv -DHOSTBUILD -Isrc -o build/palette_preview tests/palette_preview.c src/sim.c src/deform.c src/render.c \
  src/kernels_c.c src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c -lm
build/palette_preview
python3 tools/ppm2png.py build/palette >/dev/null
ls build/palette/*.png
