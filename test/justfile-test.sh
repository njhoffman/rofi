#!/usr/bin/env bash
# The justfile's _fresh recipe: a build directory configured before the
# checkout moved is made again with the options it had, one of this checkout
# is left alone, and a missing one is no error. On a project of one line, so
# nothing is compiled. Skipped (exit 77) without just, meson, ninja or python3.
set -u
JUSTFILE=${1:?usage: $0 path/to/justfile}
for tool in just meson ninja python3; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
fresh() { just -f "$JUSTFILE" -d "$1" _fresh build 2>&1; }

mkdir "$W/old"
echo "project('p')" >"$W/old/meson.build"
out=$(fresh "$W/old") || fail "no build directory: $out"
[ -z "$out" ] || fail "no build directory, yet: $out"
meson setup "$W/old/build" "$W/old" -Dwerror=true >/dev/null || fail "meson setup"
touch "$W/old/build/kept"
out=$(fresh "$W/old") || fail "own build directory: $out"
[ -e "$W/old/build/kept" ] || fail "remade a build directory of this checkout"

mv "$W/old" "$W/new"
touch "$W/new/meson.build"
ninja -C "$W/new/build" >/dev/null 2>&1 && fail "a moved build directory still builds: _fresh is not needed"
out=$(fresh "$W/new") || fail "moved checkout: $out"
ninja -C "$W/new/build" >/dev/null 2>&1 || fail "still stale after _fresh"
meson configure "$W/new/build" 2>/dev/null | grep -Eq '^ *werror +true' || fail "the options are lost"
echo "ok: justfile"
