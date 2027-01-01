#!/usr/bin/env bash
# End-to-end check of disabled rows in a virtual X server: a row with
# \0disabled can be highlighted (and themed: element selected.disabled) but
# Return or a custom key on it does nothing, in dmenu and script modes.
# Skipped (exit 77) without xvfb-run, xdotool or ImageMagick.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_DISABLED_TEST_INNER:-}" ]; then
  ROFI_DISABLED_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# The highlighted disabled row is red: the rows start below the input bar.
THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0; width: 300px; }
element selected.disabled { background-color: #ff0000; }'

wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.8
}
keys() {
  for k in "$@"; do
    xdotool key "$k"
    sleep 0.25
  done
}
open_or_fail() {
  kill -0 "$PID" 2>/dev/null || fail "$1: rofi closed"
}

printf 'save\0disabled\037true\nload\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu -format i \
    -theme-str "$THEME" >"$W/out" 2>"$W/err" &
PID=$!
wait_window
import -window root "$W/shot.png"
c=$(convert "$W/shot.png" -format '%[pixel:p{150,40}]' info:)
case $c in *red* | *'255,0,0'*) ;; *) fail "theme: expected red, got $c" ;; esac
keys Return
open_or_fail "Return on a disabled row"
keys alt+1
open_or_fail "kb-custom-1 on a disabled row"
keys Down Return
timeout 5 tail --pid="$PID" -f /dev/null || fail "enabled row: rofi still open"
wait "$PID"
rc=$?
PID=
[ "$rc" = 0 ] || fail "enabled row: expected exit 0, got $rc"
[ "$(cat "$W/out")" = "1" ] || fail "enabled row: expected '1', got '$(cat "$W/out")'"

cat >"$W/script" <<SCRIPT
#!/bin/sh
if [ "\$ROFI_RETV" = 0 ]; then
  printf 'save\0disabled\037true\nload\n'
else
  echo "\$ROFI_RETV \$1" >>"$W/script.out"
fi
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -theme-str "$THEME" \
  -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
wait_window
keys Return
open_or_fail "script: Return on a disabled row"
[ ! -e "$W/script.out" ] || fail "script: ran for a disabled row: $(cat "$W/script.out")"
keys Down Return
timeout 5 tail --pid="$PID" -f /dev/null || fail "script: rofi still open"
PID=
[ "$(cat "$W/script.out" 2>/dev/null)" = "1 load" ] ||
  fail "script: expected '1 load', got '$(cat "$W/script.out" 2>/dev/null)'"
echo "ok: disabled"
