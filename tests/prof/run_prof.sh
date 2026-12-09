#!/bin/bash
# 68000 cycle profile of the core pieces under vamos (no emulator, no lock): tests/prof/prof.c run with
# REPS and with 0 by tests/prof/vcyc.py; prints cycles and microseconds (7.09 MHz, no wait states) per rep.
#   tests/prof/run_prof.sh [PIECE:REPS ...]        default: every piece
#   PROF_ASM=1 tests/prof/run_prof.sh ...           with the 68000 kernels (ATL_ASM) instead of the C ones
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p build
tools/gen-build.sh >/dev/null
PIECES=${*:-tick:200 atan2:400 hyp:400 sincos:400 project:20 offsets:20 kdeform:20 kxform:20 nofill:10 frame:10}
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e PIECES="$PIECES" -e PROF_ASM="${PROF_ASM:-}" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitfill.o src/blitfill.s
  D=''; O=''
  if [ -n \"\$PROF_ASM\" ]; then
    for k in k_xform k_deform k_cull; do vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/pa_\$k.o src/\$k.s; done
    vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/pa_blittri.o src/asm/k_blittri.s
    D=-DATL_ASM; O='build/pa_k_xform.o build/pa_k_deform.o build/pa_k_cull.o build/pa_blittri.o'
  fi
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DATL_VAMOS \$D -Isrc \
    -o build/prof tests/prof/prof.c src/sim.c src/deform.c src/render.c src/kernels_c.c src/fillref.c src/fixmath.c \
    build/sintab.c build/atantab.c build/meshes.c build/fill.o build/blitfill.o \$O
  run() { python3 tests/prof/vcyc.py -C 68000 -m 8192 -H disable -s 64 build/prof \$1 \$2 2>&1 >/dev/null | sed -n 's/^VCYC //p'; }
  for p in \$PIECES; do
    n=\${p%%:*}; r=\${p##*:}
    a=\$(run \$n \$r); b=\$(run \$n 0)
    awk -v n=\$n -v r=\$r -v a=\$a -v b=\$b 'BEGIN { c = (a - b) / r; printf \"%-9s %6d reps  %10.0f cycles  %9.1f us per rep\n\", n, r, c, c / 7.09379 }'
  done"
