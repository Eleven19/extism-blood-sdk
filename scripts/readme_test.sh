#!/usr/bin/env bash
# Follows README.md, docs/logging.md and docs/http.md as a new user, in an empty folder:
#   1. runs the commands of the README, with this commit in place of the released version, and its program;
#   2. adds the package of docs/logging.md, and compiles the program of that guide;
#   3. adds HTTP, with the grants of docs/http.md, and compiles the program of that guide;
#   4. compiles the program with AWS-LC of docs/http.md, with its package.blood.
# A package that Blood fetches has fewer rights than a member of this workspace, so only this test shows a missing one.
# It needs core/vendor, from scripts/vendor_wasmtime.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export BLOOD_PKG_ALLOW_LOCAL=1

fail() {
  echo "FAIL: $1" >&2
  exit 1
}

# A repository with the files of this folder and with Wasmtime, tagged as the README says.
version=$(sed -n 's/^ *version: "\(.*\)"$/\1/p' core/package.blood)
mkdir "$work/release"
git ls-files -z --cached --others --exclude-standard | tar --null -T - -cf - | tar xf - -C "$work/release"
cp -R core/vendor "$work/release/core/"
cd "$work/release"
git init -q
git add -Af
git -c user.name=test -c user.email=test@example.invalid commit -qm release
git tag "v$version"

# Runs the `blood pkg add` line for the package $1 in the file $2, with the repository above.
add() {
  local line
  line=$(grep -E "^ *blood pkg add github:.* --name $1 " "$2") || fail "$2 has no command for $1"
  line=${line//\{version\}/$version}
  line=${line/github:Eleven19\/extism-blood-sdk@v$version/file:\/\/$work\/release --tag v$version}
  # shellcheck disable=SC2086 # The words of the line are the arguments.
  set -- $line
  "$@"
}

# Prints the first block of code in $1 that has the line $2.
block() {
  awk -v want="$2" '/^```/ { if (on && hit) { printf "%s", text; exit } on = !on; text = ""; hit = 0; next }
    on { text = text $0 "\n"; if (index($0, want)) hit = 1 }' "$1"
}

cd "$work"
blood new hello >/dev/null
cd hello
add extism "$root/README.md"
block "$root/README.md" "namespace hello" >main.blood
curl -fsSL --retry 3 -o count_vowels.wasm https://github.com/extism/plugins/releases/download/v1.1.1/count_vowels.wasm
[ "$(blood run)" = '{"count":3,"total":3,"vowels":"aeiouAEIOU"}' ] || fail "the program of the README"
echo "ok: the program of the README"

read -ra command < <(grep -E '^blood pkg add log ' "$root/docs/logging.md")
"${command[@]}"
{ echo "namespace hello"; sed 1,2d "$root/docs/programs/logs.blood"; } >main.blood
blood check
echo "ok: the program of docs/logging.md"

# The first try prints the grants, and stops.
if add extism.http "$root/docs/http.md" >"$work/grants" 2>&1; then fail "no grants are necessary"; fi
block "$root/docs/http.md" "grants: [" >"$work/block"
while read -r grant; do
  grep -qF "$grant" "$work/grants" || { cat "$work/grants" >&2; fail "Blood does not ask for: $grant"; }
done < <(grep 'Grant {' "$work/block")
[ "$(grep -c 'Grant {' "$work/block")" = "$(grep -o 'Grant {' "$work/grants" | wc -l | tr -d ' ')" ] ||
  { cat "$work/grants" >&2; fail "Blood asks for other grants"; }
awk -v file="$work/block" '/^}/ { while ((getline line < file) > 0) print line } { print }' package.blood >"$work/package"
cp "$work/package" package.blood
add extism.http "$root/docs/http.md"
{ echo "namespace hello"; sed 1,2d "$root/docs/programs/web.blood"; } >main.blood
blood check
echo "ok: the program of docs/http.md"

block "$root/docs/http.md" 'Dep { name: "tls.awslc"' |
  sed "s/{version}/$version/; s|https://github.com/Eleven19/extism-blood-sdk.git|file://$work/release|" >package.blood
block "$root/docs/http.md" "tls.awslc.Live" >main.blood
blood pkg lock
blood check
echo "ok: the program with AWS-LC of docs/http.md"
