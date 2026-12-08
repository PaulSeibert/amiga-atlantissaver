#!/bin/bash
# M0 spike (B): triangle via quad with a repeated vertex vs the plain triangle reference.
#   spike/tests/run_tri_test.sh [N] [RULE]    N triangles per buffer (default 20000), RULE the
#   repeat rule that must be pixel-identical (default top; `first` is the naive rule).
# Runs the host build (C quad filler) and then fill.s on the 68000 under vamos (amitools in the
# toolchain image). Output is also written to spike/results/tri-{host,vamos}-RULE.txt.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build results
N=${1:-20000}; RULE=${2:-top}
gcc -O2 -Wall -Wextra -DHOSTBUILD -o build/tri_test_host tests/tri_test.c src/fillref.c
set +e
build/tri_test_host "$N" "$RULE" | tee "results/tri-host-$RULE.txt"; hrc=${PIPESTATUS[0]}
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  vasmm68k_mot -quiet -Fhunk -m68000 -x -o build/fill.o src/fill.s
  m68k-amigaos-gcc -mcrt=nix13 -m68000 -O2 -Wall -Wextra -Isrc -o build/tri_test tests/tri_test.c src/fillref.c build/fill.o
  vamos -C 68000 -m 8192 -H disable -s 64 build/tri_test $N $RULE" | tee "results/tri-vamos-$RULE.txt"
vrc=${PIPESTATUS[0]}
set -e
echo "host rc=$hrc vamos rc=$vrc"
[ "$hrc" = 0 ] && [ "$vrc" = 0 ]
