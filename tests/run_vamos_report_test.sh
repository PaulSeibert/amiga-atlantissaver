#!/bin/bash
# The REPORT text produced by the 68000 builds (fill.s, no blitter; C kernels, and the assembly kernels
# of ATL_ASM) under vamos must equal the host REPORT byte for byte: sim, projection and frame checksums. Needs Docker (toolchain image); no emulator.
#   tests/run_vamos_report_test.sh
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
bash tests/run_report_test.sh > build/vamos-host.log 2>&1 || { cat build/vamos-host.log; exit 1; }
tools/gen-build.sh >/dev/null
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/blitfill.o src/blitfill.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DATL_VAMOS -Isrc \
    -o build/host_report_m68k tests/host_report.c src/report.c src/sim.c src/deform.c src/render.c \
    src/kernels_c.c src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c build/fill.o build/blitfill.o
  vamos -C 68000 -m 8192 -H disable -s 64 build/host_report_m68k > build/report-vamos.txt
  A="vasmm68k_mot -quiet -Fhunk -m68000 -x"
  $A -o build/vr_xform.o src/k_xform.s
  $A -o build/vr_deform.o src/k_deform.s
  $A -o build/vr_cull.o src/k_cull.s
  $A -o build/vr_blittri.o src/asm/k_blittri.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DATL_VAMOS -DATL_ASM -Isrc     -o build/host_report_asm tests/host_report.c src/report.c src/sim.c src/deform.c src/render.c     src/kernels_c.c src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c build/fill.o build/blitfill.o     build/vr_xform.o build/vr_deform.o build/vr_cull.o build/vr_blittri.o
  vamos -C 68000 -m 8192 -H disable -s 64 build/host_report_asm > build/report-vamos-asm.txt'
rc=0
for v in vamos vamos-asm; do
  if diff -u build/report-host.txt build/report-$v.txt > build/report-$v.diff; then
    echo "vamos report test, $v build: PASS ($(wc -l < build/report-$v.txt) lines equal the host REPORT)"
  else
    head -30 build/report-$v.diff
    echo "vamos report test, $v build: FAIL"
    rc=1
  fi
done
exit $rc
