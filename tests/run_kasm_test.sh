#!/bin/bash
# The 68000 kernels (ATL_ASM) against the C references under vamos: tests/test_kasm.c.
#   tests/run_kasm_test.sh [XFORM_CASES [MESH_CASES [TRIANGLES]]]
#   KSTUB=1 tests/run_kasm_test.sh     kernels that do nothing: must FAIL (the red run)
# The blitter part runs on the software blitter of spike/tests/ksim.c (k_blittri.s built with KSIM=1).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
tools/gen-build.sh >/dev/null
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e KSTUB="${KSTUB:-}" -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  A='vasmm68k_mot -quiet -Fhunk -m68000 -x'
  \$A -o build/kt_fill.o src/fill.s
  \$A -o build/kt_blitfill.o src/blitfill.s
  \$A -DKSIM=1 -o build/kt_blittri.o src/asm/k_blittri.s
  \$A -o build/kt_hook.o spike/tests/ksimhook.s
  if [ -n \"\$KSTUB\" ]; then K='tests/kasm_stub.c'; D='-DKSTUB'; else
    \$A -o build/kt_xform.o src/k_xform.s
    \$A -o build/kt_deform.o src/k_deform.s
    \$A -o build/kt_cull.o src/k_cull.s
    K='build/kt_xform.o build/kt_deform.o build/kt_cull.o'; D=''; fi
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DATL_VAMOS -DATL_ASM \$D -Isrc \
    -o build/test_kasm tests/test_kasm.c spike/tests/ksim.c src/kernels_c.c src/fillref.c src/fixmath.c src/deform.c \
    src/render.c src/sim.c build/sintab.c build/atantab.c build/meshes.c build/kt_fill.o build/kt_blitfill.o \
    build/kt_blittri.o build/kt_hook.o \$K
  vamos -C 68000 -m 8192 -H disable -s 64 build/test_kasm ${1:-3000} ${2:-3000} ${3:-1000}"
