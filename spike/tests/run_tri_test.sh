#!/bin/bash
# M0 spike (B): triangle via quad with a repeated vertex vs the plain triangle reference.
#   spike/tests/run_tri_test.sh [N] [RULE]    N triangles per buffer (default 20000), RULE the
#   repeat rule that must be pixel-identical (default top; `first` is the naive rule).
# Runs the host build (C quad filler) and then fill.s on the 68000 under vamos (amitools in the
# toolchain image). Output goes to build/ (ignored). It never touches a tracked file: the
# recorded copies in spike/results/tri-{host,vamos}-RULE.txt are rewritten only with RECORD=1
# (written to a temp name, then moved into place).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build results
N=${1:-20000}; RULE=${2:-top}
OUT=build/tri-out
mkdir -p "$OUT"
gcc -O2 -Wall -Wextra -DHOSTBUILD -o build/tri_test_host tests/tri_test.c src/fillref.c
set +e
build/tri_test_host "$N" "$RULE" | tee "$OUT/tri-host-$RULE.txt.tmp"; hrc=${PIPESTATUS[0]}
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Isrc -o build/tri_test tests/tri_test.c src/fillref.c build/fill.o
  vamos -C 68000 -m 8192 -H disable -s 64 build/tri_test $N $RULE" | tee "$OUT/tri-vamos-$RULE.txt.tmp"
vrc=${PIPESTATUS[0]}
set -e
mv "$OUT/tri-host-$RULE.txt.tmp" "$OUT/tri-host-$RULE.txt"
mv "$OUT/tri-vamos-$RULE.txt.tmp" "$OUT/tri-vamos-$RULE.txt"
if [ "${RECORD:-0}" = 1 ]; then
  for k in host vamos; do
    cp "$OUT/tri-$k-$RULE.txt" "results/.tri-$k-$RULE.txt.tmp"
    mv "results/.tri-$k-$RULE.txt.tmp" "results/tri-$k-$RULE.txt"
  done
  echo "recorded into spike/results/"
fi
echo "host rc=$hrc vamos rc=$vrc"
[ "$hrc" = 0 ] && [ "$vrc" = 0 ]
