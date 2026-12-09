#!/bin/bash
# C simulation + deformation + projection (src/sim.c, deform.c, render.c) against the float reference
# model tools/ref_model.py: same seed, same ticks, projected vertices within 1 pixel (SPEC 7).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
tools/gen-build.sh >/dev/null
CF="-O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DHOSTBUILD -Isrc"
gcc $CF -o build/host/atlhost tests/host_main.c src/sim.c src/deform.c src/render.c src/kernels_c.c \
  src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c -lm
python3 tests/cmp_model.py build/host/atlhost build/meshdata
echo "model test PASS"
