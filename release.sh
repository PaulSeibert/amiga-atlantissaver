#!/bin/bash
# Build the release archive dist/atlantissaver.lha and its readme dist/atlantissaver.readme (runs ./build.sh first, the
# release build without the measurement code). The Aminet name is lower case and the same for both files; inside the
# archive the product keeps its own name:
#   Atlantissaver.info                   drawer icon
#   Atlantissaver/Atlantissaver          the program         Atlantissaver/Atlantissaver.info   its icon (tool types)
#   Atlantissaver/Atlantissaver.readme   Aminet readme       Atlantissaver/Atlantissaver.readme.info   opens it with More
#   Atlantissaver/Screenshot.png         a WinUAE capture (docs/media/Screenshot.png)
# It refuses to run while Atlantissaver.readme still has a @@ marker or the DRAFT line, while the screenshot is missing,
# and it checks the result (tests/check-release.sh): readme format, version, archive listing, nothing that must not be shipped.
#
#   ./release.sh              the release
#   ./release.sh --stage DIR  only lay the files out in DIR (the tree of the archive; used by the local Workbench icon
#                             test tools/wbdemo.sh, which needs no readme or screenshot checks)
set -euo pipefail
cd "$(dirname "$0")"
NAME=atlantissaver

stage() {                                # $1 = the directory that becomes the root of the archive
  local d=$1
  rm -rf "$d"
  mkdir -p "$d/Atlantissaver"
  cp build/atlantissaver "$d/Atlantissaver/Atlantissaver"
  cp Atlantissaver.readme "$d/Atlantissaver/Atlantissaver.readme"
  [ ! -s docs/media/Screenshot.png ] || cp docs/media/Screenshot.png "$d/Atlantissaver/Screenshot.png"
  python3 tools/mkicon.py --drawer art/drawer.txt "$d/Atlantissaver.info"
  # shellcheck disable=SC2046
  python3 tools/mkicon.py $(bash tools/icon-args.sh) art/icon.txt "$d/Atlantissaver/Atlantissaver.info" 8192
  python3 tools/mkicon.py --project SYS:Utilities/More art/readme-icon.txt "$d/Atlantissaver/Atlantissaver.readme.info"
}

# the release build: no measurement code, and never the shared test disk (ATL_SHARE=none keeps the disk of the emulator runner)
build() { ATL_MEASURE=0 ATL_SHARE=none ATL_SEQ="REPORT" ./build.sh >/dev/null; }

if [ "${1:-}" = "--stage" ]; then
  build
  stage "${2:?--stage needs a directory}"
  echo "staged in $2"
  exit 0
fi
if grep -q -e '@@' -e 'DRAFT' Atlantissaver.readme; then
  echo "release.sh: Atlantissaver.readme is still a draft (@@ markers or DRAFT line)." >&2
  exit 1
fi
if [ ! -s docs/media/Screenshot.png ]; then
  echo "release.sh: docs/media/Screenshot.png is missing (a WinUAE capture; every Aminet release carries one)." >&2
  exit 1
fi
build
rm -rf dist
mkdir -p dist
stage dist/stage
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist/stage:/stage" -v "$PWD/dist:/dist" -w /stage \
  "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" sh -euc "
  lha -aq /dist/$NAME.lha Atlantissaver.info Atlantissaver/Atlantissaver Atlantissaver/Atlantissaver.info \
    Atlantissaver/Atlantissaver.readme Atlantissaver/Atlantissaver.readme.info Atlantissaver/Screenshot.png
  lha -l /dist/$NAME.lha"
rm -rf dist/stage
cp Atlantissaver.readme dist/$NAME.readme
echo "Short: length $(awk '/^Short:/{sub(/^Short: */,""); print length}' Atlantissaver.readme) (max 40)"
ls -l dist
bash tests/check-release.sh
