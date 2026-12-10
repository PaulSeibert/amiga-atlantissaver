#!/bin/bash
# The real-Workbench icon test (LOCAL ONLY: it boots the user's own Workbench disk, which is never copied into the repo
# or the archive). Boots a scratch copy of Workbench 1.3.3 (ks13) or 3.1 (ks31) in WinUAE, with a second floppy that holds
# the release layout (./release.sh --stage), then opens the disk, the Atlantissaver drawer and starts the tool by
# DOUBLE-CLICKING its icon (tool type FULL: the saver opens full screen). The clicks are mouse events fed through
# input.device by tools/wbclick.c inside the emulated machine, so the real Workbench handles them and nothing touches
# the host's mouse. The saver runs for 20 seconds, a mouse click quits it (full screen: a click quits), then it is started
# and quit a second time (40 seconds). tools/memlog.c writes the free memory before the first start and after each quit,
# so a leak shows as a difference. Screenshots every few seconds go to the play folder.
#
#   tools/wbdemo.sh ks13|ks31|a12 [--no-run]     (a12: the A1200 preset with the Workbench 3.1 disk)
#
# Output: /mnt/j/amiga/play/atlantissaver/wbd/<kick>/shot-NNN-SSS.png and the files the guest writes to
# Work:os/out/wbd-*.txt (wbd-mem.txt: chip, fast and total free memory before and after).
# One emulator job at a time, under the shared lock: EMU_LOCK=<lockfile> is required.
set -euo pipefail
cd "$(dirname "$0")/.."
KICK=${1:?ks13 or ks31}; shift || true
RUN=1
for a in "$@"; do [ "$a" = --no-run ] && RUN=0; done
LOCK=${EMU_LOCK:?set EMU_LOCK to the shared emulator lock file}
PLAY=${ATL_PLAY:-/mnt/j/amiga/play/atlantissaver}/wbd
SHARE=${ATL_SHARE:-/mnt/j/amiga/share}
WBDIR="/mnt/j/amiga/adf_cd-roms_games/ROMS - Commodore Amiga - 4of4 - AxelF6/Operating Systems/Workbench"
BASE=/mnt/j/amiga/presets/oasis-$KICK.uae
[ "$KICK" = a12 ] && BASE=/mnt/j/amiga/presets/atl-m2-a12.uae
if [ "$KICK" = ks13 ]; then
  WBADF=${WB_ADF:-"/mnt/j/amiga/disks/Workbench v1.3.3 rev 34.34 (1990)(Commodore)(A500-A2000)(Disk 1 of 2)(Workbench).adf"}
else
  WBADF=${WB_ADF:-"$WBDIR/Workbench v3.1 rev 40.42 (1994)(Commodore)(M10)(Disk 2 of 6)(Workbench)[!].adf"}
fi
[ -f "$WBADF" ] || { echo "no Workbench disk at $WBADF" >&2; exit 2; }
IMG=${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}
mkdir -p "$PLAY/$KICK" build/wbd
./release.sh --stage build/wbd/root >/dev/null
R=build/wbd/root
# window and icon places (Workbench screen pixels): the disk icon top right, the drawer icon in the disk window, the tool
# icon in the drawer window; wbclick aims at the middle of each icon (window left + 4, top + 11 for the title bar)
python3 tools/mkicon.py --disk --pos 560 20 --window 20 30 360 130 art/drawer.txt $R/Disk.info
python3 tools/mkicon.py --drawer --pos 20 10 --window 60 60 480 140 art/drawer.txt $R/Atlantissaver.info
python3 tools/mkicon.py $(bash tools/icon-args.sh) --pos 20 10 art/icon.txt $R/Atlantissaver/Atlantissaver.info 8192
python3 tools/mkicon.py --project SYS:Utilities/More --pos 170 10 art/readme-icon.txt $R/Atlantissaver/Atlantissaver.readme.info
cp build/wbclick $R/wbclick
# the control for the memory check: a tool that does nothing (memlog started from Workbench returns at once), started the
# same way, shows what Workbench itself keeps per launch
cp build/memlog $R/Atlantissaver/ctl
python3 tools/mkicon.py --pos 320 10 art/icon.txt $R/Atlantissaver/ctl.info 4096
cp build/memlog $R/memlog
# click places, as wbclick wants them (see OasisSync tools/wbdemo.sh: the pointer tip lands at (sent x + 64, sent y + 61) in
# the pixels of the WinUAE window capture). Step 1: the disk icon, 2: the drawer in the disk window, 3: the tool in the
# drawer window. Override with WBD_C1..3="x y" while finding the places.
C1=${WBD_C1:-"590 104"}
C2=${WBD_C2:-"76 121"}
C3=${WBD_C3:-"101 179"}
C4=${WBD_C4:-"401 179"}
cat > $R/wbd-seq <<EOF
failat 21
echo >Work:os/out/wbd-start.txt "wbd start"
wait 25
DF1:wbclick MOVE 300 100
wait 2
DF1:wbclick DOUBLE $C1
wait 6
DF1:wbclick DOUBLE $C2
wait 8
DF1:memlog ctl-before Work:os/out/wbd-mem.txt
DF1:wbclick DOUBLE $C4
wait 8
DF1:memlog ctl-after Work:os/out/wbd-mem.txt
DF1:memlog before Work:os/out/wbd-mem.txt
DF1:wbclick DOUBLE $C3
wait 20
DF1:wbclick CLICK 200 100
wait 8
DF1:memlog after-1 Work:os/out/wbd-mem.txt
DF1:wbclick DOUBLE $C3
wait 40
DF1:wbclick CLICK 200 100
wait 8
DF1:memlog after-2 Work:os/out/wbd-mem.txt
wait 3
echo >Work:os/out/wbd-done.txt "done"
EOF
rm -f build/wbd/demo.adf
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "xdftool build/wbd/demo.adf format Atlantissaver ofs + pack build/wbd/root >/dev/null"
cp "$WBADF" build/wbd/wb.adf
chmod u+w build/wbd/wb.adf
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "
  xdftool build/wbd/wb.adf read s/startup-sequence build/wbd/startup-orig"
python3 - "$KICK" <<'EOF'
import sys
k = sys.argv[1]
s = open('build/wbd/startup-orig', encoding='latin-1').read().replace('\r', '')
hook = 'run >NIL: execute DF1:wbd-seq\n'
lines = s.split('\n')
out, done = [], False
for ln in lines:
    low = ln.strip().lower()
    if not done and k == 'ks13' and low.startswith('endcli'):
        out.append(hook); done = True
    out.append(ln)
open('build/wbd/startup-new', 'w', encoding='latin-1', newline='\n').write('\n'.join(out))
print('hook inserted' if done or k != 'ks13' else 'NO HOOK')
EOF
# 1.3: the hook goes into the startup-sequence; 3.1 runs S:User-Startup by itself, so the hook goes there
printf '%s\n' 'run >NIL: execute DF1:wbd-seq' > build/wbd/user-startup
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD:/src" -w /src "$IMG" sh -euc "
  if [ $KICK = ks13 ]; then
    xdftool build/wbd/wb.adf delete s/startup-sequence
    xdftool build/wbd/wb.adf write build/wbd/startup-new s/startup-sequence
  else
    xdftool build/wbd/wb.adf write build/wbd/user-startup s/User-Startup
  fi
  xdftool build/wbd/wb.adf list s | head"
cp build/wbd/wb.adf "$PLAY/wb-$KICK.adf"
cp build/wbd/demo.adf "$PLAY/demo-$KICK.adf"
cp tools/emu-shots.ps1 "$PLAY/emu-shots.ps1"
sed -e "s#^floppy0=.*#floppy0=J:\\\\amiga\\\\play\\\\atlantissaver\\\\wbd\\\\wb-$KICK.adf#" \
    -e 's#^sound_output=.*#sound_output=none#' -e 's#^nr_floppies=.*#nr_floppies=2#' \
    "$BASE" > "$PLAY/wbd-$KICK.uae"
printf '%s\n' "floppy1=J:\\amiga\\play\\atlantissaver\\wbd\\demo-$KICK.adf" 'floppy1type=0' >> "$PLAY/wbd-$KICK.uae"
rm -f "$SHARE/os/out/wbd-"*.txt
mkdir -p "$SHARE/os/out"
[ $RUN = 1 ] || { echo "ready: $PLAY/wbd-$KICK.uae"; exit 0; }
flock "$LOCK" powershell.exe -NoProfile -ExecutionPolicy Bypass -File "J:\\amiga\\play\\atlantissaver\\wbd\\emu-shots.ps1" \
  -Config "J:\\amiga\\play\\atlantissaver\\wbd\\wbd-$KICK.uae" -Done 'J:\amiga\share\os\out\wbd-done.txt' \
  -OutDir "J:\\amiga\\play\\atlantissaver\\wbd\\$KICK" -Timeout "${EMU_TIMEOUT:-420}" -Every 3 -First 15 || echo "emulator run ended with status $?"
ls "$PLAY/$KICK" | wc -l
for f in "$SHARE"/os/out/wbd-*.txt; do [ -f "$f" ] && { echo "--- $f"; cat "$f"; }; done
