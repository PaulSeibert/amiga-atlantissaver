#!/bin/bash
# Host test of the Workbench tool-type reader (src/wbargs.c, tests/test_wbargs.c).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/host
gcc -O2 -Wall -Wextra -Isrc -o build/host/test_wbargs tests/test_wbargs.c src/wbargs.c
build/host/test_wbargs
echo "wbargs test PASS"
