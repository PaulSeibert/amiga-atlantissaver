#!/bin/bash
# REPORT on the host: build/report-host.txt is what atlantissaver REPORT must print on the Amiga (KS1.3
# and KS3.1), byte for byte. Here: it is deterministic (two runs equal), its frame checksums equal the
# recorded host render goldens, and with ATL_REPORT_FILE=file (an Amiga REPORT output) it is diffed.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
tools/gen-build.sh >/dev/null
CF="-O2 -Wall -Wextra -Wno-unused-parameter -fwrapv -DHOSTBUILD -Isrc"
gcc $CF -o build/host/host_report tests/host_report.c src/report.c src/sim.c src/deform.c src/render.c \
  src/kernels_c.c src/fillref.c src/fixmath.c build/sintab.c build/atantab.c build/meshes.c -lm
build/host/host_report > build/report-host.txt
build/host/host_report | cmp - build/report-host.txt
grep -c . build/report-host.txt | sed 's/^/report lines: /'
grep '^scene-' build/report-host.txt | sed 's/ creatures=.*//' | sort > build/report-scenes.txt
grep '^scene-' tests/golden/render.txt | sed 's/ pixels=.*//' | sort > build/golden-scenes.txt
test -s build/report-scenes.txt
diff build/report-scenes.txt build/golden-scenes.txt || { echo "FAIL: REPORT frame checksums differ from tests/golden/render.txt"; exit 1; }
if [ -n "${ATL_REPORT_FILE:-}" ]; then
  tr -d '\r' < "$ATL_REPORT_FILE" | diff - build/report-host.txt > build/report.diff || { echo "FAIL: $ATL_REPORT_FILE differs from the host REPORT:"; head -20 build/report.diff; exit 1; }
  echo "Amiga REPORT equals the host REPORT"
fi
echo "report test PASS"
