#!/usr/bin/env bash
# End-to-end check of the control socket's layout command in a virtual X
# server: the widget tree is rebuilt from the theme (listview shape, the
# widget list, enabled, configuration options), the window resizes, and the
# typed text, highlight and rows stay. Skipped (exit 77) without xvfb-run,
# xdotool or socat.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_LAYOUT_TEST_INNER:-}" ]; then
  ROFI_LAYOUT_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; }
height() {
  sleep 0.4
  xdotool search --onlyvisible --class rofi getwindowgeometry |
    sed -n 's/.*Geometry: [0-9]*x//p'
}
wait_lines() {
  for _ in $(seq 100); do
    [ "$(wc -l <"$W/out")" -ge "$1" ] && return 0
    sleep 0.05
  done
  fail "expected $1 output lines"
}

printf 'alpha\nbeta\ngamma\ndelta\nepsilon\nzeta\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist -persist-events select -control-socket "$W/sock" -format 'i s' \
    -theme-str 'window { width: 400px; } listview { lines: 6; columns: 1; }' \
    >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket"
wait_lines 1
h_start=$(height)
# Filter to beta, delta, zeta; highlight delta.
xdotool type ta; wait_lines 2
xdotool key Down; wait_lines 3

# The pointer on a row: the rebuild drops what it pointed at.
eval "$(xdotool search --onlyvisible --class rofi getwindowgeometry --shell | head -5)"
xdotool mousemove $((X + 50)) $((Y + 60)) mousemove $((X + 52)) $((Y + 62))
sleep 0.2
send 'layout listview { lines: 2; columns: 3; }\n'
h_grid=$(height)
[ "$h_grid" -lt "$h_start" ] || fail "grid: height $h_start then $h_grid"
# The filter stayed: Down from delta goes to zeta, not epsilon.
xdotool key Down; wait_lines 4

send 'layout mainbox { children: [ listview ]; }\n'
h_bare=$(height)
[ "$h_bare" -lt "$h_grid" ] || fail "no inputbar: height $h_grid then $h_bare"
send 'layout mainbox { children: [ inputbar, listview ]; } inputbar { enabled: false; }\n'
h_off=$(height)
[ "$h_off" = "$h_bare" ] || fail "disabled inputbar: height $h_bare then $h_off"
# A configuration block: taller elements.
send 'layout configuration { eh: 2; show-icons: true; }\n'
h_eh=$(height)
[ "$h_eh" -gt "$h_off" ] || fail "eh 2: height $h_off then $h_eh"
send 'layout broken {\n'
h_bad=$(height)
[ "$h_bad" = "$h_eh" ] || fail "bad theme: height $h_eh then $h_bad"
grep -q 'layout: failed to parse' "$W/err" || fail "bad theme not reported"

# A widget listed twice, or a box that holds itself: reported and skipped.
send 'layout mainbox { children: [ listview, listview, message, message ]; }\n'
sleep 0.3
grep -q 'Listview widget can only be added once' "$W/err" || fail "second listview not reported"
send 'layout mainbox { children: [ box-x, listview ]; } box-x { children: [ mainbox ]; }\n'
sleep 0.3
grep -q 'mainbox widget cannot hold itself' "$W/err" || fail "mainbox in itself not reported"
kill -0 "$PID" 2>/dev/null || fail "bad layout: rofi is gone"
xdotool mousemove 1000 700
xdotool key Return; wait_lines 5
send 'close\n'
wait "$PID"
PID=
# No select events from the rebuilds: the highlight stayed on zeta.
expected=$(printf '%s\n' 'select	0 alpha' 'select	1 beta' 'select	3 delta' \
  'select	5 zeta' 'accept	5 zeta')
[ "$(cat "$W/out")" = "$expected" ] || fail "unexpected events"
echo "ok: layout"
