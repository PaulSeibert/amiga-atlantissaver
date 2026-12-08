#!/bin/bash
# Reference model test (TDD): determinism (same seed, same dump twice), LCG constants,
# hand-computed values from the original formulas.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
python3 tests/test_refmodel.py
python3 tools/ref_model.py 7 500 > build/dump1.txt
python3 tools/ref_model.py 7 500 > build/dump2.txt
cmp build/dump1.txt build/dump2.txt
python3 tools/ref_model.py 8 500 > build/dump3.txt
! cmp -s build/dump1.txt build/dump3.txt
echo "refmodel test PASS"
