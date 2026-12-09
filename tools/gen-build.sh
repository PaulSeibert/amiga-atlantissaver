#!/bin/bash
# Generate the data files the C build needs into build/: sintab.c, atantab.c and meshes.c (the last
# needs the original sources: tools/fetch-original.sh caches them, or set ATL_SRC). Idempotent and
# fast; writes each file through a temp name so an interrupted run never leaves a half file.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
gen() {   # gen OUT cmd...
  local out=$1; shift
  "$@" "$out.tmp" && mv "$out.tmp" "$out"
}
[ build/sintab.c -nt tools/mksin.py ] || gen build/sintab.c python3 tools/mksin.py
[ build/atantab.c -nt tools/mkatan.py ] || gen build/atantab.c python3 tools/mkatan.py
if [ ! -f build/meshes.c ] || [ tools/mkmesh.py -nt build/meshes.c ] || [ src/mesh.h -nt build/meshes.c ]; then
  src=$(tools/fetch-original.sh)
  python3 tools/mkmesh.py "$src" build/meshdata --c build/meshes.c.tmp >/dev/null
  mv build/meshes.c.tmp build/meshes.c
fi
echo "build data ready"
