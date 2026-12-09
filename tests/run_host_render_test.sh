#!/bin/bash
# Host render test: frame checksums of fixed poses (every creature at L0..L3) and seeded scenes, plus
# the cull / light / pen self checks of tests/host_render.c (SPEC 7). The golden lines are in
# tests/golden/render.txt; RECORD=1 rewrites them (look at the PNGs in build/render first). PNGs of every
# view go to build/render/ and a contact sheet to build/render/sheet.png.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host build/render tests/golden
tools/gen-build.sh >/dev/null
CF="-O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DHOSTBUILD -Isrc"
gcc $CF -o build/host/host_render tests/host_render.c src/sim.c src/deform.c src/render.c src/kernels_c.c \
  src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c -lm
rm -f build/render/*.ppm
build/host/host_render --dump build/render > build/render/lines.txt || { cat build/render/lines.txt; exit 1; }
tail -3 build/render/lines.txt
grep -E '^[A-Za-z0-9-]+ fnv=' build/render/lines.txt > build/render/golden.new
python3 tools/ppm2png.py build/render >/dev/null || echo "(no PNGs: PIL missing)"
if [ "${RECORD:-0}" = 1 ]; then
  cp build/render/golden.new tests/golden/render.txt
  echo "recorded tests/golden/render.txt"
fi
[ -f tests/golden/render.txt ] || { echo "FAIL: tests/golden/render.txt is missing (RECORD=1 after looking at build/render/sheet.png)"; exit 1; }
diff tests/golden/render.txt build/render/golden.new > build/render/golden.diff || {
  echo "FAIL: frame checksums differ from tests/golden/render.txt:"; head -20 build/render/golden.diff; exit 1; }
echo "host render test PASS ($(wc -l < tests/golden/render.txt) views)"
