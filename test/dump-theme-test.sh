#!/usr/bin/env bash
# -dump-theme writes padding with as few values as give the same sides:
# sides with different calc() expressions are not merged, equal ones are.
# Needs no display.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; echo "--- dump"; cat "$W/dump"; exit 1; }

dump() {
  env -u DISPLAY -u WAYLAND_DISPLAY XDG_CONFIG_HOME="$W" \
    timeout 10 "$ROFI" -no-config -theme-str "window { padding: $1; }" \
    -dump-theme >"$W/dump" 2>&1 || fail "-dump-theme failed for $1"
  # The window block's padding value, spaces removed.
  awk '/^window \{/ { w = 1 } w && /padding:/ { $1 = ""; print; exit }' \
    "$W/dump" | tr -d ' ;'
}

got=$(dump 'calc(10px + 1em) calc(10px + 2em)')
[ "$got" = 'calc((10px+1.0000em))calc((10px+2.0000em))' ] ||
  fail "different calc() sides merged: $got"
got=$(dump 'calc(10px + 1em) calc(10px + 1em)')
[ "$got" = 'calc((10px+1.0000em))' ] || fail "equal calc() sides not merged: $got"
got=$(dump '2px 3px')
[ "$got" = '2px3px' ] || fail "plain sides: $got"
echo "ok: dump-theme padding"
