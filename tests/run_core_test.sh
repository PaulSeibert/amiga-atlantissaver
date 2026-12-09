#!/bin/bash
# Host unit tests of the C core that need no Amiga: fixmath (sin/cos/atan2/hypot vs libm) and the
# kernels (k_xform / k_deform / k_fill_tri against independent references, the contract the assembly
# kernels must keep). Build: gcc, -DHOSTBUILD. Needs build/sintab.c, build/atantab.c, build/meshes.c.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
tools/gen-build.sh >/dev/null
CF="-O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DHOSTBUILD -Isrc"
gcc $CF -o build/host/test_fixmath tests/test_fixmath.c src/fixmath.c build/sintab.c build/atantab.c -lm
build/host/test_fixmath
if [ -f tests/test_kernels.c ]; then
  gcc $CF -o build/host/test_kernels tests/test_kernels.c src/kernels_c.c src/fillref.c src/fixmath.c \
    build/sintab.c build/atantab.c build/meshes.c -lm
  build/host/test_kernels
fi
echo "core test PASS"
