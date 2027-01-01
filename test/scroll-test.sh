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
. "$(dirname "$0")/x11-retry.sh"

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
  # Shown, with its first highlight reported: a click before is lost.
  for _ in $(seq 100); do
    [ -s "$W/out" ] && xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  settle
}
# Until nothing more is written (the select events) for 0.2 s.
settle() {
  local was= now
  for _ in $(seq 50); do
    sleep 0.2
    now=$(wc -c <"$W/out")
    [ "$now" = "$was" ] && return
    was=$now
  done
}
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; settle; }
stop() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; rm -f "$W/sock"; }
highlight() { tail -n 1 "$W/out" | cut -f2; }
size() { xdotool search --onlyvisible --class rofi getwindowgeometry | sed -n 's/.*Geometry: [0-9]*x//p'; }
# Until the highlight is on row N, 5 s at most: a slow build (ASan) or a busy
# machine takes its time.
until_highlight() {
  for _ in $(seq 100); do [ "$(highlight)" = "$1" ] && return; sleep 0.05; done
}
# Moved, pressed and released in one instant: one in ten or so was lost while
# the release waited in xcb's queue (source/xcb/event-source.c).
click() { xdotool mousemove "$1" "$2" click 1; }
# Click the top row, expected to be row N, and say which it was (moves the
# highlight there).
top() { click 50 5; until_highlight "$1"; highlight; }

for method in 0 1 2; do
  # Another menu's rows, no select: from its first row, not the old position.
  start "$(rows main 12)" -scroll-method $method -selected-row 9
  send "rows 12\n$(rows sub 12)"
  until_highlight 0; check "method $method: another menu starts at its first row" 0 "$(highlight)"
  check "method $method: and shows it at the top" 0 "$(top 0)"
  stop
done

# Clicks on the scrollbar: the rows at that end of the list, also of one that
# runs from the bottom up.
for method in 0 2; do
  for reverse in false true; do
    start "$(rows main 12)" -scroll-method $method -selected-row 5 -theme-str \
      "listview { scrollbar: true; reverse: $reverse; } scrollbar { handle-width: 20px; }"
    ends="0 11"; [ $reverse = true ] && ends="11 0"
    click 390 1; until_highlight "${ends% *}"; settle; first=$(highlight)
    click 390 $(($(size) - 2)); until_highlight "${ends#* }"
    check "method $method, reverse $reverse: clicks at the bar's ends" "$ends" "$first $(highlight)"
    stop
  done
done

# Another menu's rows with a select, as on going back to a menu: the same rows
# in sight as in a menu opened with that row.
start "$(rows main 12)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows sub 12)select 2\n"
until_highlight 2; check "select after another menu's rows" 2 "$(highlight)"
check "its rows are in sight from the first" 0 "$(top 0)"
stop
# The same through a layout.
start "$(rows main 12)" -scroll-method 2 -selected-row 9
send "layout listview { lines: 5; }\nrows 12\n$(rows sub 12)select 2\n"
until_highlight 2; check "select after layout and rows" 2 "$(highlight)"
check "layout: in sight from the first" 0 "$(top 0)"
stop
# Rows with an info are another menu's by it, whatever their text.
start "$(rows main 12 Same)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows sub 12 Same)"
until_highlight 0; check "same text, other info: first row" 0 "$(highlight)"
stop
# The same menu again, its labels changed: highlight and view stay.
start "$(rows main 12 Old)" -scroll-method 2 -selected-row 9
send "rows 12\n$(rows main 12 New)"
check "same info, other text: highlight stays" 9 "$(highlight)"
check "same info, other text: view stays" 6 "$(top 6)"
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

# A script's submenu with new-selection: in sight from its first row too. The
# row accepted names the one clicked.
cat >"$W/nest.sh" <<'SH'
#!/bin/sh
printf '\000keep-selection\037true\n'
case "$1" in
main*)
  printf '\000new-selection\0372\n'
  seq -f 'sub-%g' 0 11 ;;
sub*) echo "$1" >"$PICKED" ;;
*) seq -f 'main-%g' 0 11 ;;
esac
SH
chmod +x "$W/nest.sh"
PICKED="$W/picked-sub" XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -modes "n:$W/nest.sh" -show n -scroll-method 2 -theme-str "$THEME" >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break; sleep 0.05; done
sleep 0.3
xdotool key End; sleep 0.2
xdotool key Return; sleep 0.6
click 50 5; sleep 0.3
xdotool key Return
for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
check "a script's submenu with new-selection: in sight from the first" sub-0 \
  "$(cat "$W/picked-sub" 2>/dev/null)"
stop

# A horizontal list: both page keys report the row they go to.
start "$(rows main 40)" -theme-str 'listview { layout: horizontal; }'
xdotool key Next; settle; paged=$(highlight)
check "horizontal: page down reports its row" 1 "$((paged > 0))"
xdotool key Prior; settle
check "horizontal: page up reports its row" 1 "$(($(highlight) < paged))"
stop

# scroll-margin: a row past the highlight stays in sight.
start "$(rows main 12)" -scroll-method 2 -theme-str 'listview { scroll-margin: 1; }'
xdotool key Down Down Down; until_highlight 3
check "scroll-margin: scrolls a row early" 1 "$(top 1)"
sleep 0.5
# That click leaves its row under the pointer, for a second one to accept.
click 50 5; settle
check "scroll-margin: a clicked row stays where it is" 1 "$(highlight)"
stop

# -scroll-wheel-lines: the wheel and the scrollbar move the rows, not the
# highlight, and a key brings that back in sight.
wheel() { for _ in $(seq "$2"); do xdotool click "$1"; done; settle; }
for method in 0 1 2; do
  start "$(rows main 20)" -scroll-method $method -scroll-wheel-lines 3 -theme-str \
    'listview { scrollbar: true; } scrollbar { handle-width: 20px; }'
  xdotool mousemove 50 5; wheel 5 2
  check "method $method: the wheel leaves the highlight" 0 "$(highlight)"
  [ $method = 1 ] || check "method $method: two notches show row 6 first" 6 "$(top 6)"
  xdotool key Home; settle; xdotool mousemove 50 5; wheel 5 2; xdotool key Down; until_highlight 1
  check "method $method: a key goes on from the highlight" 1 "$(highlight)"
  xdotool key Home; settle; xdotool mousemove 50 5
  check "method $method: and has it in sight" 0 "$(top 0)"
  sleep 0.5 # not a double click
  click 390 $(($(size) - 2)); settle
  check "method $method: the scrollbar leaves the highlight" 0 "$(highlight)"
  sleep 0.5
  check "method $method: its end shows the last rows" 16 "$(top 16)"
  stop
done
start "$(rows main 20)" -scroll-method 2 -scroll-wheel-lines 3 -theme-str 'listview { reverse: true; }'
xdotool mousemove 50 5; wheel 4 2
check "reverse: wheel up shows further rows" 9 "$(top 9)"
# Fewer rows than the wheel had reached, then a click where one was.
xdotool mousemove 50 5; wheel 4 9
send 'rows 2\na\nb\n'; click 50 5; settle
check "fewer rows after scrolling: still there" 1 "$(kill -0 "$PID" 2>/dev/null && echo 1)"
stop

# The commands of one batch draw once, or twice when the window's new size comes
# back first. Needs a debug build, which logs its draws.
G_MESSAGES_DEBUG=View start "$(rows main 12)" -scroll-method 2
draws() { cat "$W/out" "$W/err" | grep -c 'Redraw view'; }
before=$(draws)
if [ "$before" -gt 0 ]; then
  send "prompt sub\ntheme * { text-color: red; }\nlayout listview { lines: 5; }\nrows 12\n$(rows sub 12)select 2\n"
  sleep 0.3; n=$(($(draws) - before))
  check "a batch of commands draws once or twice ($n)" 1 "$((n >= 1 && n <= 2))"
fi
stop

# A menu taller than the screen: limited to max-window-height (90% unless
# set), in whole rows, and it scrolls.
start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 4; }'
row=$(($(size) / 4))
stop
for limit in '' 50 100 250; do
  start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 60; }' \
    ${limit:+-max-window-height $limit}
  percent=${limit:-90}; [ "$percent" -gt 100 ] && percent=100
  fit=$((768 * percent / 100 / row))
  check "height limit ${limit:-default}: whole rows" $((fit * row)) "$(size)"
  xdotool key End; until_highlight 59; settle
  check "height limit ${limit:-default}: End scrolls" $((60 - fit)) "$(top $((60 - fit)))"
  stop
done
start "$(rows tall 60)" -scroll-method 2 -theme-str 'listview { lines: 60; }' -max-window-height 0
check "height limit 0: none" $((60 * row)) "$(size)"
stop
start "$(rows tall 60)" -scroll-method 2 -theme-str 'window { height: 100%; } listview { lines: 60; }'
check "a height the theme sets is kept" 768 "$(size)"
stop

exit $failed
