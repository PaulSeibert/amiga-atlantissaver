#!/bin/bash
# Mesh test (TDD, SPEC section 7): counts per creature, groups preserved at every LOD,
# no degenerate polygons, consistent winding, hexagons triangulated, notices in meshes.c.
# The original sources (read-only, never copied into the repo) come from ATL_SRC when that folder
# holds them, else from tools/fetch-original.sh (downloads into the gitignored .cache/xss/).
set -euo pipefail
cd "$(dirname "$0")/.."
ATL_SRC=$(tools/fetch-original.sh) || { echo "mesh test: original sources unavailable (see the message above)" >&2; exit 2; }
export ATL_SRC
rm -rf build/mesh
mkdir -p build/mesh
python3 tools/mkmesh.py "$ATL_SRC" build/mesh --c build/mesh/meshes.c
python3 tests/test_mesh.py build/mesh
echo "mesh test PASS"
