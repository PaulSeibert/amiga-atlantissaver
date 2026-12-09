#!/bin/bash
# M2 kernels (src/asm: k_xform, k_deform, k_cull, k_blit_tri) against their C references, on a 68000 core under vamos (amitools, in
# the toolchain image): spike/tests/k_fuzz.c.
#   spike/tests/run_kfuzz.sh [XFORM_CALLS [DEFORM_CALLS [TRIANGLES]]]
#   KSTUB=1 spike/tests/run_kfuzz.sh    stubs instead of the kernels: must FAIL (the red run)
#   KNEG=1 spike/tests/run_kfuzz.sh     k_blittri.s with a one-line bug (flat-top UPTOP): must FAIL
#   RECORD=1 ...                        also keep the output in spike/results/kfuzz[-stub].txt
# The blitter kernels run on a software blitter (ksim.c): k_blittri.s is assembled with KSIM=1
# and blitfill.s (Rubik's, the reference) is copied with a hook call after each BLTSIZE write.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build results
python3 ../tools/mksin.py build/kf_sintab.c
{ printf '\txref\t_ksim_hook\n'; sed 's/^\(.*,BLTSIZE(a5).*\)$/\1\n\tjsr\t_ksim_hook/' src/blitfill.s; } > build/blitfill_sim.s
grep -c '_ksim_hook' build/blitfill_sim.s >/dev/null
if [ "${KSTUB:-}" = 1 ]; then
  KOBJ="tests/kstub.c"; tag=kfuzz-stub
else
  KOBJ="build/kf_xform.o build/kf_deform.o build/kf_cull.o build/kf_blittri_sim.o"; tag=kfuzz
fi
[ "${KNEG:-}" = 1 ] && tag=kfuzz-neg
tmp=$(mktemp)
set +e
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e KSTUB="${KSTUB:-}" -v "$PWD/..:/src" -w /src/spike \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  A='vasmm68k_mot -quiet -Fhunk -m68000 -x'
  \$A -o build/blitfill_sim.o build/blitfill_sim.s
  \$A -o build/ksimhook.o tests/ksimhook.s
  if [ -z \"\$KSTUB\" ]; then
    \$A -o build/kf_xform.o ../src/asm/k_xform.s
    \$A -o build/kf_deform.o ../src/asm/k_deform.s
    \$A -o build/kf_cull.o ../src/asm/k_cull.s
    \$A -DKSIM=1 $( [ "${KNEG:-}" = 1 ] && echo -DKNEG=1 ) -o build/kf_blittri_sim.o ../src/asm/k_blittri.s
  fi
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Wno-unused-parameter $( [ "${KSTUB:-}" = 1 ] && echo -DKSTUB ) \
    -Isrc -I../src/asm -o build/k_fuzz tests/k_fuzz.c tests/ksim.c ../src/asm/kref.c ../src/asm/kglue.c src/fillref.c \
    build/kf_sintab.c build/blitfill_sim.o build/ksimhook.o $KOBJ
  vamos -C 68000 -m 8192 -H disable -s 64 build/k_fuzz ${1:-20000} ${2:-20000} ${3:-20000}" > "$tmp" 2>&1
rc=$?
set -e
cat "$tmp"
if [ "${RECORD:-}" = 1 ]; then mv "$tmp" "results/$tag.txt"; else rm -f "$tmp"; fi
echo "run_kfuzz rc=$rc"
exit $rc
