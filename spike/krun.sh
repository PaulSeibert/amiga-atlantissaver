#!/bin/bash
# Build the M2 kernel disk and run it on WinUAE, one machine at a time, each run under the
# studio's shared emulator lock:  spike/krun.sh RUNNAME [k13] [k31]   (default: both)
# Results: spike/results/m2k-<tag>-<RUNNAME>/atk-{kbench,kscene}-<tag>.txt and shot-*.png.
# The build happens while holding the lock (the ADF in J:\amiga\share must not be open).
# ATK_SEQ="KBENCH" limits what the disk runs. ATL_EMU_LOCK = the shared emulator lock file (named
# in the studio's handoff note; every emulator job takes it with flock).
set -euo pipefail
cd "$(dirname "$0")"
run=${1:?run name}; shift
LOCK=${ATL_EMU_LOCK:?set ATL_EMU_LOCK to the shared emulator lock file}
mkdir -p results build
for t in k13 k31; do
  sed "s|atl-m0.adf|atl-m2k.adf|" presets/atl-m0-$t.uae > build/atl-m2k-$t.uae
done
cp build/atl-m2k-k13.uae build/atl-m2k-k31.uae /mnt/j/amiga/presets/
W='\\wsl.localhost\Ubuntu-24.04'$(pwd -P | tr '/' '\\')
tags=${*:-k13 k31}
for t in $tags; do
  echo "waiting for emu lock $(date +%T) ($t)"
  flock "$LOCK" bash -c "./kbuild.sh >/dev/null && powershell.exe -NoProfile -ExecutionPolicy Bypass -File '$W\\run-kemu.ps1' -Tag $t -Out m2k-$t-$run -Timeout ${ATL_TIMEOUT:-2400} 2>&1 | tr -d '\r'"
  echo "lock released $(date +%T) ($t)"
done
