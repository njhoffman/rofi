#!/usr/bin/env bash
# End-to-end check of rofi on Wayland in a private headless KWin: the window
# is sized for the monitor again when it is turned or scaled while rofi is
# open, the theme's media queries see its size, and kb-secondary-copy fills
# the clipboard. Skipped (exit 77) without kwin_wayland, dbus-run-session,
# wl-paste or python3, or when rofi has no Wayland backend.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in kwin_wayland dbus-run-session wl-paste python3; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_WAYLAND_TEST_INNER:-}" ]; then
  "$ROFI" -h 2>/dev/null | grep -q '• wayland  *enabled' ||
    { echo "skip: rofi without Wayland"; exit 77; }
  ROFI=$(realpath "$ROFI")
  TEST=$(realpath "$0")
  D=$(mktemp -d)
  trap 'rm -rf "$D"' EXIT
  mkdir -m 700 "$D/run" "$D/home"
  printf '#!/bin/sh\n"%s" "%s" >"%s/log" 2>&1\necho $? >"%s/rc"\n' \
    "$TEST" "$ROFI" "$D" "$D" >"$D/inner"
  chmod +x "$D/inner"
  timeout -k 5 60 env -u DISPLAY -u WAYLAND_DISPLAY HOME="$D/home" \
    XDG_RUNTIME_DIR="$D/run" XDG_CONFIG_HOME="$D/home" \
    XDG_CACHE_HOME="$D/home" XDG_DATA_HOME="$D/home" \
    ROFI_WAYLAND_TEST_INNER=1 ROFI_WAYLAND_TEST_DIR="$D" \
    dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 \
    --socket rofi-test --no-lockscreen --no-global-shortcuts \
    --exit-with-session "$D/inner" >"$D/kwin" 2>&1
  if [ ! -f "$D/rc" ]; then
    echo "skip: KWin did not start"; tail -5 "$D/kwin"; exit 77
  fi
  cat "$D/log"
  exit "$(cat "$D/rc")"
fi

W=$ROFI_WAYLAND_TEST_DIR
unset DISPLAY
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null' EXIT
fail() { echo "FAIL: $*"; echo "--- stderr"; grep -v '^\[' "$W/err"; exit 1; }
output() { python3 "$(dirname "$0")/kwin-output.py" "$@" || fail "kwin-output $*"; }
# The size rofi last asked for its window (set_size 0,0 is a measurement).
size() {
  grep -o 'set_size([0-9]*, [0-9]*)' "$W/err" | grep -v '(0, 0)' | tail -1 |
    tr -dc '0-9,'
}
expect() {
  for _ in $(seq 60); do
    [ "$(size)" = "$2" ] && return 0
    sleep 0.05
  done
  fail "$1: expected $2, got $(size)"
}
# open ARGS...: rofi with a 50% by 200px window.
open() {
  printf 'alpha\nbeta\n' >"$W/rows"
  WAYLAND_DEBUG=1 "$ROFI" -no-config -pid "$W/pid" -dmenu -input "$W/rows" \
    -theme-str 'window { width: 50%; height: 200px; }' "$@" \
    >"$W/out" 2>"$W/err" &
  PID=$!
}
close() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; }

open -no-click-to-exit
expect "at the start" 640,200
output transform 1
expect "turned" 400,200
output scale 1.5
expect "turned, scaled" 266,200
output transform 0
expect "turned back, scaled" 426,200
output scale 1
expect "as at the start" 640,200
kill -0 "$PID" 2>/dev/null || fail "rofi ended"
close
# -click-to-exit: the window is the whole monitor, the menu drawn in it.
open -click-to-exit
expect "click to exit" 1280,800
output transform 1
expect "click to exit, turned" 800,1280
output transform 0
expect "click to exit, turned back" 1280,800
close
echo "ok: the window follows the monitor"

open -no-click-to-exit -theme-str \
  '@media (min-width: 1280) { window { height: 300px; } }
   @media (min-width: 1281) { window { height: 400px; } }'
expect "media query" 640,300
close
echo "ok: media queries see the monitor"

# The clipboard goes with rofi: read it while rofi is open.
open -selected-row 1 -theme-str \
  'configuration { timeout { delay: 1; action: "kb-secondary-copy"; } }'
got=
for _ in $(seq 60); do
  got=$(timeout 2 wl-paste --no-newline 2>/dev/null)
  [ "$got" = beta ] && break
  sleep 0.05
done
[ "$got" = beta ] || fail "kb-secondary-copy: clipboard holds '$got'"
kill -0 "$PID" 2>/dev/null || fail "rofi ended after a copy"
close
echo "ok: kb-secondary-copy"
