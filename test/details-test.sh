#!/usr/bin/env bash
# End-to-end check of the details widget in a virtual X server: shown for a
# row with the details option, for a row cut short and for a hovered button
# with a details property, hidden otherwise. The panel is red and on top,
# so a pixel tells whether it shows. Skipped (exit 77) without xvfb-run,
# xdotool or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_DETAILS_TEST_INNER:-}" ]; then
  ROFI_DETAILS_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 220px; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; children: [ details, box-top, listview ]; }
details { background-color: #ff0000; padding: 4px; }
box-top { expand: false; orientation: horizontal; children: [ button-info, button-plain ]; }
button-info { content: "info"; details: "Reloads the presets"; }
button-plain { content: "plain"; }
listview { lines: 3; }'

shown() {
  sleep 0.4
  import -window root "$W/shot.png"
  case $(convert "$W/shot.png" -format '%[pixel:p{2,2}]' info:) in
  *red* | *'255,0,0'*) return 0 ;;
  esac
  return 1
}
wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.5
}

printf '%b\n' 'first\0details\037<b>First</b> preset' 'short' \
  'a row far too long to fit into this narrow window' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" >/dev/null 2>"$W/err" &
PID=$!
xdotool mousemove 900 700
wait_window
shown || fail "row with details: panel hidden"
height() { xdotool search --onlyvisible --class rofi getwindowgeometry --shell | sed -n 's/^HEIGHT=//p'; }
full=$(height)
xdotool key Down
shown && fail "short row without details: panel shown"
# The window takes the panel's room only while it shows.
bare=$(height)
[ "$bare" -lt "$full" ] || fail "height without details: $bare, with: $full"
xdotool key Down
shown || fail "row cut short: panel hidden"
xdotool key Up
shown && fail "back on the short row: panel shown"
xdotool mousemove 10 8
shown || fail "hovered button with details: panel hidden"
xdotool mousemove 900 700
shown && fail "pointer left the window: panel still shown"
# A button without details leaves the highlighted row's details.
xdotool key Up
shown || fail "back on the first row: panel hidden"
[ "$(height)" = "$full" ] || fail "height back on the first row: $(height), expected $full"
xdotool mousemove 200 35
shown || fail "hovered button without details: row details gone"
xdotool mousemove 900 700
kill "$PID"
wait "$PID" 2>/dev/null
PID=

# Script modes take the same row option.
cat >"$W/script" <<'SCRIPT'
#!/bin/sh
[ "$ROFI_RETV" = 0 ] || exit 0
printf 'one\0details\037About one\ntwo\n'
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -theme-str "$THEME" -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
wait_window
shown || fail "script row with details: panel hidden"
xdotool key Down
shown && fail "script row without details: panel shown"
kill "$PID"
wait "$PID" 2>/dev/null
PID=

# hide-empty: false keeps the panel, and the window height, for a row
# without details.
height() { xdotool search --onlyvisible --class rofi getwindowgeometry |
  sed -n 's/.*Geometry: [0-9]*x//p'; }
printf '%b\n' 'first\0details\037About first' 'second' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME details { hide-empty: false; }" >/dev/null 2>"$W/err" &
PID=$!
wait_window
h1=$(height)
xdotool key Down
shown || fail "hide-empty false, row without details: panel hidden"
h2=$(height)
[ -n "$h1" ] && [ "$h1" = "$h2" ] || fail "hide-empty false: height $h1 then $h2"
echo "ok: details"
