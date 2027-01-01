#!/usr/bin/env bash
# The window's height follows its panels in a virtual X server: with each of
# preview, details, preview-text, message and breadcrumb it is taller while
# the panel shows and has its old height back once it is hidden, twice over
# (an image already loaded brings no reload that would size the window). With
# hide-empty: false nothing moves. A panel added to the view belongs here.
# Skipped (exit 77) without xvfb-run, xdotool, socat or ImageMagick's convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_HEIGHT_TEST_INNER:-}" ]; then
  ROFI_HEIGHT_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
: >"$W/err"
FAILED=0
convert -size 60x60 xc:'#ff0000' "$W/red.png"
convert -size 120x60 xc:'#0000ff' "$W/wide.png"
convert -size 120x40 xc:'#00ff00' "$W/wider.png"

height() { xdotool search --onlyvisible --class rofi getwindowgeometry --shell 2>/dev/null | sed -n 's/^HEIGHT=//p'; }
# The height once it holds still: the same in 4 readings, 0.1 s apart.
settled() {
  local last= now same=0
  for _ in $(seq 50); do
    sleep 0.1
    now=$(height)
    if [ -n "$now" ] && [ "$now" = "$last" ]; then same=$((same + 1)); else same=0; fi
    [ "$same" -ge 3 ] && break
    last=$now
  done
  echo "$now"
}
# start CHILDREN THEME ROWS ARGS...: a menu with these in its mainbox.
start() {
  local theme="window { location: north west; anchor: north west; width: 300px; border: 0; padding: 0; }
    mainbox { children: [ $1 ]; spacing: 0; padding: 0; } listview { lines: 2; } $2" rows=$3
  shift 3
  printf '%b' "$rows" | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -control-socket "$W/sock" -theme-str "$theme" "$@" >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && [ -n "$(height)" ] && return 0; sleep 0.05; done
  echo "FAIL: no window"; cat "$W/err"; exit 1
}
close() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; rm -f "$W/sock"; sleep 0.2; }
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock"; }
# follows NAME SHOW HIDE: from hidden, taller after SHOW, as before after HIDE.
follows() {
  local bare full first= now
  bare=$(settled)
  for _ in 1 2; do
    $2; full=$(settled)
    $3; now=$(settled)
    [ "$full" -gt "$bare" ] || { echo "FAIL: $1: $full high when shown, $bare hidden"; FAILED=1; }
    [ "$now" = "$bare" ] || { echo "FAIL: $1: $now high once hidden, $bare before"; FAILED=1; }
    [ "$full" = "${first:=$full}" ] || { echo "FAIL: $1: $full high shown again, $first at first"; FAILED=1; }
  done
}
down() { xdotool key Down; }
up() { xdotool key Up; }

xdotool mousemove 900 700
start 'preview, listview' 'preview { size: 60px; }' "one\ntwo\0preview\037$W/red.png\n"
follows preview down up
close

# squared: false: the image's own shape, the first time as the next ones.
start 'preview, listview' 'preview { size: 60px; squared: false; } listview { lines: 3; }' \
  "one\ntwo\0preview\037$W/wide.png\nthree\0preview\037$W/wider.png\n"
bare=$(settled)
follows 'preview of a wide image' down up
for want in 30 20 30 20; do
  if [ "$want" = 30 ]; then xdotool key Home Down; else xdotool key End; fi
  now=$(settled)
  [ "$now" = $((bare + want)) ] || { echo "FAIL: image $want high: $now, expected $((bare + want))"; FAILED=1; }
done
close
# squared (the default): one height for images of any shape.
start 'preview, listview' 'preview { size: 60px; hide-empty: false; } listview { lines: 3; }' \
  "one\ntwo\0preview\037$W/wide.png\nthree\0preview\037$W/wider.png\n"
before=$(settled)
for k in Down Down Up Up; do
  xdotool key $k
  [ "$(settled)" = "$before" ] || { echo "FAIL: squared: the height changed on $k"; FAILED=1; }
done
close

start 'details, listview' '' 'one\ntwo\0details\037More on two\n'
follows details down up
close

start 'inputbar, preview-text, listview' 'preview-text { expand: false; }' 'one\ntwo\n' \
  -preview-delay 0 -preview-cmd 'echo {s}'
type_miss() { xdotool key z; }
erase() { xdotool key BackSpace; }
type_miss
follows preview-text erase type_miss
close

start 'message, listview' '' 'one\ntwo\n'
message_on() { send 'message Hello\n'; }
message_off() { send 'message\n'; }
follows message message_on message_off
close

start 'breadcrumb, listview' '' 'one\ntwo\n'
path_on() { send 'breadcrumb a/b\n'; }
path_off() { send 'breadcrumb\n'; }
follows breadcrumb path_on path_off
close

start 'preview, details, listview' 'preview { size: 60px; hide-empty: false; } details { hide-empty: false; }' \
  "one\ntwo\0preview\037$W/red.png\037details\037More\n"
before=$(settled)
down
[ "$(settled)" = "$before" ] || { echo "FAIL: hide-empty: false: the height changed"; FAILED=1; }
close

[ "$FAILED" = 0 ] || exit 1
echo "ok: window height"
