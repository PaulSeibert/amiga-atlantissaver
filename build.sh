#!/bin/bash
# Build Atlantissaver for the Amiga (68000, Kickstart 1.3+, V33 only) with the toolchain image
# (amigadev/crosstools:m68k-amigaos: bebbo GCC + vasm + xdftool; needs Docker and Python 3), and the
# test boot disk build/atl-m2.adf (our programs only: no Workbench files, no ROM).
#   ./build.sh                          build/atlantissaver, build/atlantissaver.info, build/atl-m2.adf
#   ATL_SEQ="REPORT BENCH" ./build.sh   choose what the disk runs (default REPORT BENCH FLICKER SHOTS KEYS, then DONE)
#   ATL_MEASURE=1 ./build.sh            add the FLICKER measurements (copper cost sweep, ScrollVPort probe); the
#                                       emulator runner sets it; release and demo builds leave it off (size < 80 KB)
# Copies the ADF to $ATL_SHARE (default /mnt/j/amiga/share) unless ATL_SHARE=none.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
tools/gen-build.sh >/dev/null
# shellcheck disable=SC2046
[ -f art/icon.txt ] && python3 tools/mkicon.py $(bash tools/icon-args.sh) art/icon.txt build/atlantissaver.info 8192
SEQ=${ATL_SEQ:-REPORT BENCH FLICKER SHOTS KEYS}
: > build/startup-sequence
for s in $SEQ; do echo "atlantissaver $s" >> build/startup-sequence; done
echo "atlantissaver DONE" >> build/startup-sequence
M=""
[ "${ATL_MEASURE:-0}" = 1 ] && M="-DATL_MEASURE"
docker run --rm -e M="$M" -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitfill.o src/blitfill.s
  for k in k_xform k_deform k_cull; do vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/$k.o src/$k.s; done
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/k_blittri.o src/asm/k_blittri.s
  F="-mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -s -DATL_ASM -Isrc $M"
  for c in main keys common report wbargs; do m68k-amigaos-gcc $F -Os -c -o build/cold_$c.o src/$c.c; done   # cold code: -Os for size
  m68k-amigaos-gcc $F -o build/atlantissaver build/cold_main.o build/cold_keys.o build/cold_common.o build/cold_report.o build/cold_wbargs.o \
    src/sim.c src/deform.c src/render.c src/kernels_c.c src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c \
    build/fill.o build/blitfill.o build/k_xform.o build/k_deform.o build/k_cull.o build/k_blittri.o
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/wbclick tools/wbclick.c      # test helpers, never shipped
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -Os -Wall -s -o build/memlog tools/memlog.c
  rm -f build/atl-m2.adf
  out=$(xdftool build/atl-m2.adf format ATLM2 ofs + boot install + write build/atlantissaver atlantissaver \
    + makedir s + write build/startup-sequence s/startup-sequence 2>&1) || { echo "$out"; exit 1; }'
SHARE=${ATL_SHARE:-/mnt/j/amiga/share}
[ "$SHARE" != none ] && [ -d "$SHARE" ] && cp build/atl-m2.adf "$SHARE/"
ls -l build/atlantissaver build/atl-m2.adf
