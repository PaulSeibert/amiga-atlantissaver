#!/bin/bash
# Build the M0 spike programs and their boot disk:
#   build/atlcost   BENCH / SCENE / REPORT / DONE        build/atlucop   UCopList check
#   build/atl-m0.adf  boots, runs ATL_SEQ (default: REPORT BENCH SCENE UCOP), then atlcost DONE
# The disk holds only our two programs (no Workbench files). Copies the ADF to $ATL_SHARE
# (default /mnt/j/amiga/share) unless ATL_SHARE=none. Stop the WinUAE that uses it first.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
python3 ../tools/mksin.py build/sintab.c
SEQ=${ATL_SEQ:-REPORT BENCH SCENE UCOP}
: > build/startup-sequence
for s in $SEQ; do
  if [ "$s" = UCOP ]; then echo "atlucop" >> build/startup-sequence
  else echo "atlcost $s" >> build/startup-sequence; fi
done
echo "atlcost DONE" >> build/startup-sequence
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitfill.o src/blitfill.s
  F="-mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -s -Isrc"
  m68k-amigaos-gcc $F -o build/atlcost src/atlcost.c src/common.c src/scene.c src/fillref.c \
    build/sintab.c build/fill.o build/blitfill.o
  m68k-amigaos-gcc $F -o build/atlucop src/atlucop.c src/common.c src/fillref.c build/sintab.c build/fill.o
  rm -f build/atl-m0.adf
  out=$(xdftool build/atl-m0.adf format ATLM0 ofs + boot install + write build/atlcost atlcost \
    + write build/atlucop atlucop + makedir s + write build/startup-sequence s/startup-sequence 2>&1) \
    || { echo "$out"; exit 1; }'
SHARE=${ATL_SHARE:-/mnt/j/amiga/share}
[ "$SHARE" != none ] && [ -d "$SHARE" ] && cp build/atl-m0.adf "$SHARE/"
ls -l build/atlcost build/atlucop build/atl-m0.adf
cat build/startup-sequence
