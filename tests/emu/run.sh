#!/bin/bash
# Build the boot disk and run it on WinUAE, one machine at a time, each under the shared emulator lock:
#   tests/emu/run.sh [k13] [k31]        (default both; ATL_EMU_LOCK must name the shared emulator lock file)
# Results: build/emu/<tag>/atl-{report,bench,flicker}-<tag>.txt and shot-*.png.
# ATL_SEQ="REPORT BENCH" limits what the disk runs (default REPORT BENCH FLICKER SHOTS, then DONE).
set -euo pipefail
cd "$(dirname "$0")/../.."
LOCK=${ATL_EMU_LOCK:?set ATL_EMU_LOCK to the shared emulator lock file}
export ATL_MEASURE=${ATL_MEASURE:-1}   # the measurement build (FLICKER copper sweep and ScrollVPort probe)
# the preset boots J:\amiga\share\atl-m2.adf: build.sh must copy the disk there (do not set ATL_SHARE=none)
[ "${ATL_SHARE:-}" = none ] && { echo "ATL_SHARE=none would boot a stale disk: unset it"; exit 1; }
mkdir -p build/emu "$(dirname "$LOCK")"
cp tests/emu/presets/atl-m2-k13.uae tests/emu/presets/atl-m2-k31.uae /mnt/j/amiga/presets/
W='\\wsl.localhost\Ubuntu-24.04'$(pwd -P | tr '/' '\\')
tags=${*:-k13 k31}
for t in $tags; do
  echo "waiting for emu lock $(date +%T) ($t)"
  flock "$LOCK" bash -c "./build.sh >/dev/null && powershell.exe -NoProfile -ExecutionPolicy Bypass -File '$W\\tests\\emu\\run-emu.ps1' -Tag $t -Timeout ${ATL_TIMEOUT:-1200} 2>&1 | tr -d '\r'"
  echo "lock released $(date +%T) ($t)"
done
