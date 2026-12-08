#!/bin/bash
# Build the release archive dist/Atlantissaver.lha (runs ./build.sh first):
#   Atlantissaver.info             drawer icon
#   Atlantissaver/Atlantissaver    the program   Atlantissaver/Atlantissaver.info  its icon
#   Atlantissaver/Atlantissaver.readme  Aminet readme   ....readme.info  opens it with More
# Also puts Atlantissaver.readme (Aminet wants it next to the archive) in dist/.
set -euo pipefail
cd "$(dirname "$0")"
if grep -q -e '@@' -e 'DRAFT' Atlantissaver.readme; then
  echo "release.sh: Atlantissaver.readme is still a draft (@@ markers or DRAFT line)." >&2
  exit 1
fi
./build.sh >/dev/null
rm -rf dist
mkdir -p dist/Atlantissaver
cp build/atlantissaver dist/Atlantissaver/Atlantissaver
cp build/atlantissaver.info dist/Atlantissaver/Atlantissaver.info
cp Atlantissaver.readme dist/Atlantissaver/Atlantissaver.readme
python3 tools/mkicon.py --drawer art/drawer.txt dist/Atlantissaver.info
python3 tools/mkicon.py --project SYS:Utilities/More art/readme-icon.txt dist/Atlantissaver/Atlantissaver.readme.info
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -w /dist \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc '
  lha -aq Atlantissaver.lha Atlantissaver.info Atlantissaver/Atlantissaver Atlantissaver/Atlantissaver.info Atlantissaver/Atlantissaver.readme Atlantissaver/Atlantissaver.readme.info
  lha -l Atlantissaver.lha'
rm -rf dist/Atlantissaver dist/Atlantissaver.info
cp Atlantissaver.readme dist/
echo "Short: length $(awk '/^Short:/{sub(/^Short: */,""); print length}' Atlantissaver.readme) (max 40)"
ls -l dist
