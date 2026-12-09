#!/bin/bash
# Run every host test with a per-test timeout; print name, result and seconds; exit non-zero if
# any test fails. Host tests need only gcc, Python 3 and (for the mesh test) the network once
# (tools/fetch-original.sh caches the original sources), or ATL_SRC.
#   tests/run-all-host.sh            all tests
#   tests/run-all-host.sh NAME...    only the named ones (e.g. mesh refmodel)
# TEST_TIMEOUT=seconds per test (default 300). SKIP_DOCKER=1 skips tests that need Docker (vamos).
# Expected total time (WSL, warm cache): see docs/DEVELOPMENT.md ("Host tests").
set -uo pipefail
cd "$(dirname "$0")/.."
TIMEOUT=${TEST_TIMEOUT:-300}
ALL="mesh refmodel core model render report keys wbargs vamosreport fill kasm"
WANT=${*:-$ALL}
declare -A CMD=(
  [mesh]="tests/run_mesh_test.sh"
  [refmodel]="tests/run_refmodel_test.sh"
  [core]="tests/run_core_test.sh"
  [model]="tests/run_model_test.sh"
  [render]="tests/run_host_render_test.sh"
  [report]="tests/run_report_test.sh"
  [keys]="tests/run_keys_test.sh"
  [wbargs]="tests/run_wbargs_test.sh"
  [vamosreport]="tests/run_vamos_report_test.sh"
  [fill]="spike/tests/run_tri_test.sh 3000 top"
  [kasm]="tests/run_kasm_test.sh 1000 1000 300"
)
mkdir -p build
fail=0; total0=$SECONDS
printf '%-10s %-8s %s\n' TEST RESULT SECONDS
for t in $WANT; do
  c=${CMD[$t]:-}
  if [ -z "$c" ]; then printf '%-10s %-8s %s\n' "$t" UNKNOWN 0; fail=1; continue; fi
  if { [ "$t" = fill ] || [ "$t" = vamosreport ] || [ "$t" = kasm ]; } && [ "${SKIP_DOCKER:-0}" = 1 ]; then printf '%-10s %-8s %s\n' "$t" SKIP 0; continue; fi
  s0=$SECONDS
  set -- $c
  timeout "$TIMEOUT" bash "$@" > "build/test-$t.log" 2>&1
  rc=$?
  d=$((SECONDS - s0))
  if [ $rc = 0 ]; then r=PASS; elif [ $rc = 124 ]; then r=TIMEOUT; fail=1; else r="FAIL($rc)"; fail=1; fi
  printf '%-10s %-8s %s\n' "$t" "$r" "$d"
  [ $rc = 0 ] || { echo "  --- tail of build/test-$t.log"; tail -n 15 "build/test-$t.log" | sed 's/^/  /'; }
done
echo "total $((SECONDS - total0)) s"
[ $fail = 0 ] && echo "ALL HOST TESTS PASS" || echo "HOST TESTS FAILED"
exit $fail
