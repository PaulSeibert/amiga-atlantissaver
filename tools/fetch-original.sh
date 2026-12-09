#!/bin/bash
# Download the six original xscreensaver atlantis source files into a gitignored cache so the
# mesh tests run from a clean checkout. The files are read by tools/mkmesh.py and are never
# copied into this repository (only generated data, with their notices, is).
#   tools/fetch-original.sh            prints the cache directory on stdout when it is ready
# ATL_SRC (a folder that already holds the six files) is used instead when set and complete.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DIR="$ROOT/.cache/xss"
BASE=${ATL_FETCH_BASE:-https://raw.githubusercontent.com/Zygo/xscreensaver/master/hacks/glx}
FILES="atlantis.c dolphin.c shark.c whale.c swim.c atlantis.h"
MINSIZE=2000   # every one of the six files is larger than this; a smaller file is an error page

have_all() {
  local d=$1 f
  for f in $FILES; do [ -s "$d/$f" ] && [ "$(wc -c < "$d/$f")" -ge $MINSIZE ] || return 1; done
}

if [ -n "${ATL_SRC:-}" ] && have_all "$ATL_SRC"; then echo "$ATL_SRC"; exit 0; fi
if have_all "$DIR"; then echo "$DIR"; exit 0; fi

mkdir -p "$DIR"
for f in $FILES; do
  if ! { [ -s "$DIR/$f" ] && [ "$(wc -c < "$DIR/$f")" -ge $MINSIZE ]; }; then
    echo "fetch-original: downloading $f" >&2
    if ! curl -fsSL --retry 2 --max-time 60 -o "$DIR/$f.tmp" "$BASE/$f"; then
      rm -f "$DIR/$f.tmp"
      echo "fetch-original: could not download $BASE/$f" >&2
      echo "  Fix the network, or put the six files ($FILES) in a folder and set ATL_SRC to it." >&2
      exit 3
    fi
    size=$(wc -c < "$DIR/$f.tmp")
    if [ "$size" -lt $MINSIZE ]; then
      rm -f "$DIR/$f.tmp"
      echo "fetch-original: $f is only $size bytes (expected at least $MINSIZE): not a source file" >&2
      exit 4
    fi
    mv "$DIR/$f.tmp" "$DIR/$f"
  fi
done
have_all "$DIR" || { echo "fetch-original: cache incomplete in $DIR" >&2; exit 5; }
echo "$DIR"
