#!/bin/bash
# Host test of the runtime hotkeys (SPEC 3, tests/test_keys.c): each key against its documented effect, the
# creature-count scenes against the original's -num_sharks scenes, and what the settings change in a frame.
# KEYS_STUB=1 builds the pre-M5 shell's behaviour (tests/keys_stub.c) instead of src/keys.c: must FAIL.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
tools/gen-build.sh >/dev/null
CF="-O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DHOSTBUILD -Isrc"
K=src/keys.c
[ "${KEYS_STUB:-0}" = 1 ] && K=tests/keys_stub.c
gcc $CF -o build/host/test_keys tests/test_keys.c $K src/sim.c src/deform.c src/render.c src/kernels_c.c \
  src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c -lm
build/host/test_keys
echo "keys test PASS"
