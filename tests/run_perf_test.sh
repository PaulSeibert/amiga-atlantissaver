#!/bin/bash
# Perf test (M5): 68000 cycles of the hot pieces under vamos (tests/prof, the assembly kernels, no wait states)
# against the budgets in tests/perf_budget.txt ("piece reps max_us  reason"). A budget is lowered in the same
# commit as the change that earns it, and is set first, so the test is red on the code before the change.
# vamos matched WinUAE within about 10 percent (DEVELOPMENT.md); the emulator BENCH and FLICKER stay the proof.
#   tests/run_perf_test.sh [PIECE...]       default: every piece in the budget file
set -euo pipefail
cd "$(dirname "$0")/.."
B=tests/perf_budget.txt
want=" ${*:-} "
args=""
while read -r piece reps max rest; do
  case "$piece" in ''|\#*) continue ;; esac
  [ "$want" = "  " ] || [[ "$want" == *" $piece "* ]] || continue
  args="$args $piece:$reps"
done < "$B"
out=$(PROF_ASM=1 tests/prof/run_prof.sh $args)
echo "$out"
fail=0
while read -r piece reps max rest; do
  case "$piece" in ''|\#*) continue ;; esac
  us=$(echo "$out" | awk -v p="$piece" '$1 == p { print $6 }')
  [ -n "$us" ] || continue
  if awk -v u="$us" -v m="$max" 'BEGIN { exit !(u > m) }'; then
    echo "FAIL: $piece $us us per rep, budget $max us"; fail=1
  else
    echo "ok:   $piece $us us per rep (budget $max)"
  fi
done < "$B"
[ $fail = 0 ] && echo "perf test PASS" || { echo "perf test FAILED"; exit 1; }
