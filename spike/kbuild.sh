#!/bin/bash
# Build the M2 kernel benchmark and its boot disk:
#   build/atlkern   KBENCH / KSCENE / DONE (src/atlkern.c + the kernels in ../src/asm)
#   build/atl-m2k.adf  boots, runs ATK_SEQ (default: KBENCH KSCENE), then atlkern DONE
# The disk holds only our program (no Workbench files). Copies the ADF to $ATL_SHARE (default
# /mnt/j/amiga/share) unless ATL_SHARE=none. Run it through krun.sh (emulator lock).
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
python3 ../tools/mksin.py build/sintab.c
SEQ=${ATK_SEQ:-KBENCH KSCENE}
: > build/k-startup-sequence
for s in $SEQ; do echo "atlkern $s" >> build/k-startup-sequence; done
echo "atlkern DONE" >> build/k-startup-sequence
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/..:/src" -w /src/spike \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  A="vasmm68k_mot -quiet -Fhunk -m68000 -x"
  $A -o build/fill.o src/fill.s
  $A -o build/blitfill.o src/blitfill.s
  $A -o build/k_xform.o ../src/asm/k_xform.s
  $A -o build/k_deform.o ../src/asm/k_deform.s
  $A -o build/k_blittri.o ../src/asm/k_blittri.s
  $A -o build/k_cull.o ../src/asm/k_cull.s
  F="-mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -s -Isrc -I../src/asm"
  m68k-amigaos-gcc $F -o build/atlkern src/atlkern.c src/common.c src/scene.c src/fillref.c \
    ../src/asm/kref.c ../src/asm/kglue.c build/sintab.c build/fill.o build/blitfill.o \
    build/k_xform.o build/k_deform.o build/k_blittri.o build/k_cull.o
  rm -f build/atl-m2k.adf
  out=$(xdftool build/atl-m2k.adf format ATLM2K ofs + boot install + write build/atlkern atlkern \
    + makedir s + write build/k-startup-sequence s/startup-sequence 2>&1) || { echo "$out"; exit 1; }'
SHARE=${ATL_SHARE:-/mnt/j/amiga/share}
[ "$SHARE" != none ] && [ -d "$SHARE" ] && cp build/atl-m2k.adf "$SHARE/"
ls -l build/atlkern build/atl-m2k.adf
cat build/k-startup-sequence
