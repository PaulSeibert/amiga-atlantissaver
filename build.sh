#!/bin/bash
# Build Atlantissaver (AmigaOS 1.3+, 68000) into build/. Not buildable until milestone M1.
# Needs Docker (amigadev/crosstools:m68k-amigaos: bebbo GCC + vasm + xdftool) and Python 3.
set -euo pipefail
cd "$(dirname "$0")"
if [ ! -f src/main.c ]; then
  echo "atlantissaver: no source yet. See docs/SPEC.md section 10 (milestones M0-M4)." >&2
  exit 1
fi
mkdir -p build
python3 tools/mkicon.py art/icon.txt build/atlantissaver.info 8192
python3 tools/mksin.py build/sintab.c
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitfill.o src/blitfill.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -s -Isrc \
    -o build/atlantissaver src/main.c src/sim.c src/deform.c src/render.c build/sintab.c \
    build/meshes.c build/fill.o build/blitfill.o'
ls -l build/atlantissaver
