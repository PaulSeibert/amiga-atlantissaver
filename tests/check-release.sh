#!/bin/bash
# Release checks (SPEC section 12, publishing.md "Aminet submission"). Run by release.sh after the archive is built.
#   tests/check-release.sh              check Atlantissaver.readme, dist/atlantissaver.lha, dist/atlantissaver.readme and the repo audit
#   tests/check-release.sh --selftest   prove the readme checks can fail (planted bad readmes)
# Checks: readme format (Short: first line and at most 40 characters, no line over 78 columns, LF only, mandatory fields,
# Uploader is the placeholder), the version equals src/version.h and the $VER string of the binary, the archive listing has
# every expected file and no ROM, ADF or Workbench file, base names match, the screenshot is a small PNG listed in the readme,
# and the audit: no e-mail address but the noreply and the placeholder, no "claude" or "anthropic" in tracked files or in
# the history, only the noreply identity as author and committer.
set -uo pipefail
cd "$(dirname "$0")/.."
rc=0
fail() { echo "FAIL $*"; rc=1; }
pass() { echo "PASS $*"; }

readme_checks() {                        # $1 = a readme file
  local f=$1 s
  if [ "$(head -n 1 "$f" | cut -c1-6)" = "Short:" ]; then pass "$f: Short: is the first line"; else fail "$f: Short: is not the first line"; fi
  s=$(awk '/^Short:/{sub(/^Short: */,""); print length; exit}' "$f")
  if [ "${s:-99}" -le 40 ]; then pass "$f: Short is $s characters (max 40)"; else fail "$f: Short is ${s:-?} characters (max 40)"; fi
  if awk 'NF==0{exit} !/^[A-Za-z]+: /{bad=1} END{exit bad}' "$f"; then pass "$f: every header line is one Field: value line (no continuation lines)"; else
    fail "$f: a header line is not Field: value (Aminet rejects continuation lines)"; fi
  if awk 'length($0) > 78 { bad = 1 } END { exit bad }' "$f"; then pass "$f: no line over 78 columns"; else
    fail "$f: line over 78 columns: $(awk 'length($0) > 78 { print NR; exit }' "$f")"; fi
  if grep -q $'\r' "$f"; then fail "$f: has CR characters (LF only)"; else pass "$f: LF line endings only"; fi
  for k in Short Uploader Type Architecture; do
    if grep -q "^$k:" "$f"; then pass "$f: has $k:"; else fail "$f: no $k: field"; fi
  done
  if grep -q '^Uploader: .*<your@email.here>' "$f"; then pass "$f: Uploader is the placeholder"; else fail "$f: Uploader is not the placeholder <your@email.here>"; fi
  if grep -q -e '@@' -e 'DRAFT' "$f"; then fail "$f: a @@ marker or the DRAFT line is still there"; else pass "$f: no @@ marker, no DRAFT line"; fi
}

if [ "${1:-}" = "--selftest" ]; then
  t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
  good='Short:        Background one-way folder mirror daemon
Author:       X
Uploader:     X <your@email.here>
Type:         util/dir
Architecture: m68k-amigaos >= 1.3

text'
  printf '%s\n' "$good" > "$t/good"
  printf '%s\n' "$good" | sed 's/^Short:        Background one-way folder mirror daemon/Short:        Background one-way folder mirror daemon for the Amiga/' > "$t/long-short"
  printf '%s\n' "$good" | sed 's/^Type: .*/&\n              continued on a second line/' > "$t/continuation"
  printf '%s\nthis line is long %s\n' "$good" "$(printf 'x%.0s' $(seq 1 70))" > "$t/long-line"
  printf '%s\r\n' "$good" > "$t/crlf"
  printf '%s\n[DRAFT: x]\n' "$good" > "$t/draft"
  printf '%s\n' "$good" | sed "s/<your@email.here>/someone$(printf @)example.org/" > "$t/email"
  printf '%s\n' "$good" | sed '1d' > "$t/short-missing"
  out=$(readme_checks "$t/good" 2>&1); echo "$out" | grep -q FAIL && { echo "FAIL selftest: the good readme was refused"; echo "$out"; exit 1; }
  for bad in long-short continuation long-line crlf draft email short-missing; do
    out=$(readme_checks "$t/$bad" 2>&1)
    if echo "$out" | grep -q '^FAIL'; then echo "PASS selftest: $bad is refused"; else echo "FAIL selftest: $bad was not refused"; exit 1; fi
  done
  exit 0
fi

readme_checks Atlantissaver.readme
ver=$(sed -n 's/^#define ATL_VER  *"\(.*\)"/\1/p' src/version.h)
if grep -q "^Version:  *$ver\$" Atlantissaver.readme; then pass "readme Version: $ver equals src/version.h"; else fail "readme Version: is not $ver"; fi
if grep -a -q "\$VER: Atlantissaver $ver " build/atlantissaver; then pass "build/atlantissaver carries \$VER: Atlantissaver $ver"; else fail "no \$VER: Atlantissaver $ver in build/atlantissaver"; fi
n=$(strings -a build/atlantissaver | grep -c "icon.library")
if [ "$n" = 1 ]; then pass "icon.library is named once in the binary (our own OpenLibrary; no libnix auto-open, which fails at start-up where the library is missing)"; else fail "icon.library appears $n times in the binary: libnix auto-open (IconBase must be renamed, see src/main.c)"; fi
sz=$(stat -c %s build/atlantissaver)
if [ "$sz" -lt 80000 ]; then pass "build/atlantissaver is $sz bytes (the release build; the measurement build is about 84,000)"; else fail "build/atlantissaver is $sz bytes: the measurement build?"; fi
if [ -s dist/atlantissaver.lha ] && [ -s dist/atlantissaver.readme ]; then pass "dist has atlantissaver.lha and atlantissaver.readme (same base name, lower case, under 30 characters)"; else fail "dist/atlantissaver.lha or dist/atlantissaver.readme is missing"; fi
if cmp -s Atlantissaver.readme dist/atlantissaver.readme; then pass "dist/atlantissaver.readme is Atlantissaver.readme"; else fail "dist/atlantissaver.readme differs from Atlantissaver.readme"; fi

lst=$(mktemp); trap 'rm -f "$lst"' EXIT
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -w /dist "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" lha -l atlantissaver.lha > "$lst" 2>&1
for f in Atlantissaver.info Atlantissaver/Atlantissaver Atlantissaver/Atlantissaver.info Atlantissaver/Atlantissaver.readme \
         Atlantissaver/Atlantissaver.readme.info Atlantissaver/Screenshot.png; do
  if grep -q -- " $f\$" "$lst"; then pass "archive lists $f"; else fail "archive does not list $f"; fi
done
if grep -i -E '\.(rom|adf|dms|adz)$|kickstart|workbench|\.library|ram-handler' "$lst" | grep -q .; then
  fail "the archive lists a ROM, disk image or Workbench file: $(grep -i -E '\.(rom|adf|dms|adz)$|kickstart|workbench|\.library|ram-handler' "$lst" | head -3)"
else pass "no ROM, ADF or Workbench file in the archive"; fi
x=$(mktemp -d "$PWD/build/xl.XXXXXX")
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD/dist:/dist" -v "$x:/x" -w /x "${AGK_TOOLCHAIN_IMAGE:-amigadev/crosstools:m68k-amigaos}" lha -xq /dist/atlantissaver.lha > /dev/null 2>&1
if cmp -s "$x/Atlantissaver/Atlantissaver" build/atlantissaver; then pass "the program in the archive is build/atlantissaver"; else fail "the program in the archive differs from build/atlantissaver"; fi
if cmp -s "$x/Atlantissaver/Atlantissaver.readme" Atlantissaver.readme; then pass "the readme in the archive is Atlantissaver.readme"; else fail "the readme in the archive differs"; fi
if cmp -s "$x/Atlantissaver/Screenshot.png" docs/media/Screenshot.png; then pass "the screenshot in the archive is docs/media/Screenshot.png"; else fail "the screenshot in the archive differs from docs/media/Screenshot.png"; fi
for i in Atlantissaver.info Atlantissaver/Atlantissaver.info Atlantissaver/Atlantissaver.readme.info; do
  if [ -s "$x/$i" ]; then pass "$i is not empty"; else fail "$i is empty or missing in the archive"; fi
done
if grep -a -q FULL "$x/Atlantissaver/Atlantissaver.info" && grep -a -q '(SCENE=3)' "$x/Atlantissaver/Atlantissaver.info"; then pass "the tool icon carries the tool types FULL and (SCENE=3)"; else fail "the tool icon in the archive has no tool types (FULL, (SCENE=3))"; fi
if grep -a -q 'SYS:Utilities/More' "$x/Atlantissaver/Atlantissaver.readme.info"; then pass "the readme icon opens with SYS:Utilities/More"; else fail "the readme icon has no default tool"; fi
rm -rf "$x"
n=$(sed -n 's/^ *Total *\([0-9]*\) files.*/\1/p' "$lst")
pass "archive has $n files (lha -l: $(tail -n 1 "$lst" | sed 's/  */ /g'))"
sz=$(stat -c %s docs/media/Screenshot.png)
if head -c 4 docs/media/Screenshot.png | grep -q PNG; then pass "Screenshot.png is a PNG"; else fail "Screenshot.png is not a PNG"; fi
if [ "$sz" -lt 61440 ]; then pass "Screenshot.png is $sz bytes (under 60 KB)"; else fail "Screenshot.png is $sz bytes (60 KB is the limit)"; fi
if grep -q 'Atlantissaver/Screenshot.png' Atlantissaver.readme; then pass "the readme lists Screenshot.png"; else fail "the readme does not mention Screenshot.png"; fi
if grep -q '^Screenshots' Atlantissaver.readme && grep -q '^  https://github.com/PaulSeibert/amiga-atlantissaver/tree/main/docs/media$' Atlantissaver.readme; then pass "the readme has the Screenshots line and the docs/media URL"; else fail "no Screenshots line with the docs/media URL in the readme"; fi

# audit: tracked files and history
files=$(git ls-files)
if grep -l -i -E 'claude|anthropic' $files 2>/dev/null | grep -v '^tests/check-release.sh$' | grep -q .; then fail "claude or anthropic in a tracked file: $(grep -l -i -E 'claude|anthropic' $files | grep -v '^tests/check-release.sh$' | head -3)"; else pass "no claude or anthropic in the tracked files"; fi
bad=$(grep -h -o -E '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[A-Za-z]+' $files 2>/dev/null | sort -u | grep -v -x -e '52512702+PaulSeibert@users.noreply.github.com' -e 'your@email.here')
if [ -n "$bad" ]; then fail "e-mail address in a tracked file: $bad"; else pass "no e-mail address in the tracked files but the noreply and the placeholder"; fi
if [ "$(git log --all --format=%B | grep -c -i -E 'claude|anthropic|co-authored-by')" = 0 ]; then pass "no claude, anthropic or Co-Authored-By in any commit message"; else fail "claude, anthropic or Co-Authored-By in a commit message"; fi
ids=$(git log --all --format='%ae%n%ce' | sort -u)
if [ "$ids" = "52512702+PaulSeibert@users.noreply.github.com" ]; then pass "every author and committer is the noreply identity"; else fail "other author or committer addresses: $ids"; fi
[ $rc = 0 ] && echo "RELEASE CHECK PASSED" || echo "RELEASE CHECK FAILED"
exit $rc
