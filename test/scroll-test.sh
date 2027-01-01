#!/usr/bin/env bash
# End-to-end check of which rows are in sight, in a virtual X server: after
# the control socket's rows, select and layout, after a mode switch, and in a
# menu taller than max-window-height. The list fills the window from its top
# left corner, so a click there names the first row in sight. Skipped (exit
# 77) without xvfb-run, xdotool or socat.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_SCROLL_TEST_INNER:-}" ]; then
  ROFI_SCROLL_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
: >"$W/out"; : >"$W/err"
failed=0
check() { # name, expected, actual
  if [ "$2" = "$3" ]; then echo "ok: $1"; else echo "FAIL: $1: expected '$2', got '$3'"; failed=1; fi
}
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }
THEME='window { width: 400px; location: north west; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; border: 0; children: [ listview ]; }
listview { lines: 4; columns: 1; spacing: 0; padding: 0; border: 0; scrollbar: false; }
element { padding: 5px; border: 0; }'
# rows PREFIX N [info]: N rows, with an info of their own when asked
rows() {
  local i
  for ((i = 0; i < $2; i++)); do
    if [ -n "${3:-}" ]; then printf '%s\\0info\\x1f%s/%d\\n' "$3" "$1" "$i"
    else printf '%s-%d\\n' "$1" "$i"; fi
  done
}
start() { # input rows, rofi arguments...
  local input=$1; shift
  printf '%b' "$input" | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
    -dmenu -persist -persist-events select -control-socket "$W/sock" -format i \
    -theme-str "$THEME" "$@" >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  [ -S "$W/sock" ] || fail "no control socket"
  settle
}
# Until nothing more is written (the select events) for 0.1 s.
settle() {
  local was= now
  for _ in $(seq 50); do
    sleep 0.1
    now=$(wc -c <"$W/out")
    [ "$now" = "$was" ] && return
    was=$now
  done
}
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; settle; }
stop() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; rm -f "$W/sock"; }
highlight() { tail -n 1 "$W/out" | cut -f2; }
# Click the top row and say which it was (moves the highlight there).
top() { xdotool mousemove 50 5 click 1; settle; highlight; }

for method in 0 1 2; do
  # Another menu's rows, no select: from its first row, not the old position.
  start "$(rows main 12)" -scroll-method $method -selected-row 9
  send "rows 12\n$(rows sub 12)"
  check "method $method: another menu starts at its first row" 0 "$(highlight)"
  check "method $method: and shows it at the top" 0 "$(top)"
  stop
done

# Another menu's rows with a select, as on going back to a menu: the same rows
# in sight as in a menu opened with that row.
start "$(rows main 12)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows sub 12)select 2\n"
check "select after another menu's rows" 2 "$(highlight)"
check "its rows are in sight from the first" 0 "$(top)"
stop
# The same through a layout.
start "$(rows main 12)" -scroll-method 2 -selected-row 9
send "layout listview { lines: 5; }\nrows 12\n$(rows sub 12)select 2\n"
check "select after layout and rows" 2 "$(highlight)"
check "layout: in sight from the first" 0 "$(top)"
stop
# Rows with an info are another menu's by it, whatever their text.
start "$(rows main 12 Same)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows sub 12 Same)"
check "same text, other info: first row" 0 "$(highlight)"
stop
# The same menu again, its labels changed: highlight and view stay.
start "$(rows main 12 Old)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows main 12 New)"
check "same info, other text: highlight stays" 9 "$(highlight)"
check "same info, other text: view stays" 6 "$(top)"
stop
# One row relabelled, without an info: still the same menu.
start "$(rows main 12)" -scroll-method 2 -selected-row 9
all=$(rows main 12)
send "rows 12\n${all/main-9/changed}"
check "a relabelled row keeps the highlight" 9 "$(highlight)"
stop

# A mode switch starts the next mode at its first row.
for m in a b; do
  printf '#!/bin/sh\nif [ "$ROFI_RETV" = 0 ]; then seq -f "%s-%%g" 0 11; else echo "$1" >>"%s"; fi\n' \
    $m "$W/picked" >"$W/$m.sh"
  chmod +x "$W/$m.sh"
done
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -modes "a:$W/a.sh,b:$W/b.sh" \
  -show a -scroll-method 2 -theme-str "$THEME" >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break; sleep 0.05; done
sleep 0.3
xdotool key End; sleep 0.2
xdotool key shift+Right; sleep 0.4
xdotool key Return
for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
check "a mode switch starts at the first row" b-0 "$(cat "$W/picked" 2>/dev/null)"
stop

# A menu taller than the screen: limited to max-window-height (90% unless
# set), in whole rows, and it scrolls.
size() { xdotool search --onlyvisible --class rofi getwindowgeometry | sed -n 's/.*Geometry: [0-9]*x//p'; }
start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 4; }'
row=$(($(size) / 4))
stop
for limit in '' 50 100 250; do
  start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 60; }' \
    ${limit:+-max-window-height $limit}
  percent=${limit:-90}; [ "$percent" -gt 100 ] && percent=100
  fit=$((768 * percent / 100 / row))
  check "height limit ${limit:-default}: whole rows" $((fit * row)) "$(size)"
  xdotool key End; settle
  check "height limit ${limit:-default}: End scrolls" $((60 - fit)) "$(top)"
  stop
done
start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 60; }' -max-window-height 0
check "height limit 0: none" $((60 * row)) "$(size)"
stop
start "$(rows tall 60)" -scroll-method 2 -theme-str 'window { height: 100%; } listview { lines: 60; }'
check "a height the theme sets is kept" 768 "$(size)"
stop

exit $failed
