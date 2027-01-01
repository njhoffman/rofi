#!/usr/bin/env bash
# End-to-end check of the action-* mouse properties on button and icon
# widgets in a virtual X server, with dmenu -persist reporting each action.
# Skipped (exit 77) without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_MOUSE_TEST_INNER:-}" ]; then
  ROFI_MOUSE_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }
wait_lines() {
  for _ in $(seq 100); do
    [ "$(wc -l <"$W/out")" -ge "$1" ] && return 0
    sleep 0.05
  done
  fail "expected $1 output lines"
}

# A 40px high button row on top (button left, icon right), rows below.
THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 400px; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; children: [ box-top, listview ]; }
box-top { orientation: horizontal; expand: false; children: [ button-vol, icon-cover ]; }
button-vol { content: "vol"; padding: 10px; expand: true;
  action: "kb-custom-1"; action-secondary: "kb-custom-2";
  action-middle: "kb-custom-3"; action-scroll-up: "kb-custom-4";
  action-scroll-down: "kb-custom-5"; }
icon-cover { size: 40px; expand: false; filename: "folder";
  action-scroll-up: "kb-custom-6"; }'

printf 'alpha\nbeta\ngamma\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist -persist-events select -theme-str "$THEME" \
    -kb-custom-1 Alt+1 -kb-custom-2 Alt+2 -kb-custom-3 Alt+3 \
    -kb-custom-4 Alt+4 -kb-custom-5 Alt+5 -kb-custom-6 Alt+6 \
    -format i >"$W/out" 2>"$W/err" &
PID=$!
wait_lines 1 # the initial highlight
xdotool mousemove 100 20
sleep 0.3
xdotool click 1; wait_lines 2
xdotool click 3; wait_lines 3
xdotool click 2; wait_lines 4
xdotool click 4; wait_lines 5
xdotool click 5; wait_lines 6
xdotool mousemove 380 20
sleep 0.3
xdotool click 4; wait_lines 7
# The wheel over the rows still moves the highlight.
xdotool mousemove 100 80
sleep 0.3
xdotool click 5; wait_lines 8
kill "$PID"
PID=

expected=('select	0' 'kb-custom-1	0' 'kb-custom-2	0' 'kb-custom-3	0'
  'kb-custom-4	0' 'kb-custom-5	0' 'kb-custom-6	0' 'select	1')
mapfile -t got <"$W/out"
for i in "${!expected[@]}"; do
  [ "${got[$i]-}" = "${expected[$i]}" ] ||
    fail "line $((i + 1)): expected '${expected[$i]}', got '${got[$i]-}'"
done
echo "ok: mouse actions"

# A button of a menu without rows: the action runs, with no row.
: >"$W/out"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
  -persist -theme-str "$THEME" -kb-custom-1 Alt+1 -format i \
  </dev/null >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do
  xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
  sleep 0.05
done
sleep 0.5
xdotool mousemove 100 20
sleep 0.3
xdotool click 1; wait_lines 1
kill -0 "$PID" 2>/dev/null || fail "button in an empty menu: rofi is gone"
kill "$PID"
PID=
[ "$(cat "$W/out")" = 'kb-custom-1	-1' ] || fail "button in an empty menu: unexpected events"
echo "ok: button in an empty menu"
