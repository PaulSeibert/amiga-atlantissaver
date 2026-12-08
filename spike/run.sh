#!/bin/bash
# Build the spike disk and run it on WinUAE, one machine at a time, each run under the studio's
# shared emulator lock:  ATL_EMU_LOCK=<lock file> spike/run.sh [k13] [k31]   (default: both)
# (the lock file is named in the studio's handoff note; every emulator job takes it with flock)
# Results: spike/results/<tag>/atl-{report,bench,scene,ucop}-<tag>.txt and shot-*.png.
# Builds while holding the lock (the ADF in J:\amiga\share must not be open in a WinUAE).
# ATL_SEQ="REPORT UCOP" limits what the disk runs (default: REPORT BENCH SCENE UCOP).
set -euo pipefail
cd "$(dirname "$0")"
: "${ATL_EMU_LOCK:?set ATL_EMU_LOCK to the shared emulator lock file}"
chmod +x build.sh tests/*.sh
mkdir -p results
cp presets/atl-m0-k13.uae presets/atl-m0-k31.uae /mnt/j/amiga/presets/
W='\\wsl.localhost\Ubuntu-24.04'$(pwd -P | tr '/' '\\')
tags=${*:-k13 k31}
for t in $tags; do
  echo "waiting for emu lock $(date +%T) ($t)"
  flock "$ATL_EMU_LOCK" bash -c "./build.sh >/dev/null && powershell.exe -NoProfile -ExecutionPolicy Bypass -File '$W\\run-emu.ps1' -Tag $t -Timeout ${ATL_TIMEOUT:-1800} 2>&1 | tr -d '\r'"
  echo "lock released $(date +%T) ($t)"
done
