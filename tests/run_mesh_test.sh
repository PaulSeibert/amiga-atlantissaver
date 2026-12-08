#!/bin/bash
# Mesh test (TDD, SPEC section 7): counts per creature, groups preserved at every LOD,
# no degenerate polygons, consistent winding, hexagons triangulated, notices in meshes.c.
# Needs the original sources (read-only, never copied into the repo): ATL_SRC=/path/to/xss-src
set -euo pipefail
cd "$(dirname "$0")/.."
ATL_SRC=${ATL_SRC:-}
export ATL_SRC
[ -n "$ATL_SRC" ] && [ -f "$ATL_SRC/shark.c" ] || { echo "set ATL_SRC to the folder with the original atlantis sources" >&2; exit 2; }
rm -rf build/mesh
mkdir -p build/mesh
python3 tools/mkmesh.py "$ATL_SRC" build/mesh --c build/mesh/meshes.c
python3 tests/test_mesh.py build/mesh
echo "mesh test PASS"
