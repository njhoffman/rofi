#!/usr/bin/env bash
# End-to-end check of the preview widget in a virtual X server: it shows the
# highlighted row's preview image (dmenu and script modes), hides for a row
# without one, shows a hovered button's preview property, falls back to its
# own preview property, and keeps its room with hide-empty: false. The images are
# plain colors, so a pixel tells which one shows. Skipped (exit 77) without
# xvfb-run, xdotool or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_PREVIEW_TEST_INNER:-}" ]; then
  ROFI_PREVIEW_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }
convert -size 60x60 xc:'#ff0000' "$W/red.png"
convert -size 60x60 xc:'#0000ff' "$W/blue.png"
convert -size 60x60 xc:'#00ff00' "$W/green.png"
convert -size 60x60 xc:'#ffff00' "$W/yellow.png"

# The preview on top, centered: x 110, y 30 is inside the image.
THEME="window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 220px; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; children: [ preview, listview, box-bottom ]; }
preview { size: 60px; }
listview { lines: 3; }
box-bottom { expand: false; orientation: horizontal; children: [ button-g ]; }
button-g { content: \"hover me\"; preview: \"$W/green.png\"; }"

color() {
  sleep 0.5
  import -window root "$W/shot.png"
  convert "$W/shot.png" -format '%[pixel:p{110,30}]' info:
}
expect() {
  local c
  c=$(color)
  case $2 in
  red) case $c in *red* | *'255,0,0'*) return 0 ;; esac ;;
  blue) case $c in *blue* | *'0,0,255'*) return 0 ;; esac ;;
  green) case $c in *lime* | *green* | *'0,255,0'*) return 0 ;; esac ;;
  yellow) case $c in *yellow* | *'255,255,0'*) return 0 ;; esac ;;
  none) case $c in *red* | *blue* | *lime* | *green* | *yellow* | *'255,0,0'* | *'0,0,255'* | *'0,255,0'* | *'255,255,0'*) ;; *) return 0 ;; esac ;;
  esac
  fail "$1: expected $2, got $c"
}
wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.5
}

xdotool mousemove 900 700
printf "one\0preview\037%s\ntwo\nthree\0preview\037%s\n" "$W/red.png" "$W/blue.png" |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" >/dev/null 2>"$W/err" &
PID=$!
wait_window
expect "first row" red
xdotool key Down
expect "row without preview" none
# The window takes the preview's 60px only while it shows: gone with it, and back
# for an image already loaded, which brings no reload of its own.
height() { xdotool search --onlyvisible --class rofi getwindowgeometry --shell | sed -n 's/^HEIGHT=//p'; }
bare=$(height)
xdotool key Up
expect "first row again" red
full=$(height)
[ "$full" = $((bare + 60)) ] || fail "height with a preview: $full, without: $bare"
xdotool key Down
expect "row without preview again" none
[ "$(height)" = "$bare" ] || fail "height stays $(height) when the preview hides, expected $bare"
xdotool key Down
expect "third row" blue
# The button sits below the rows; find it from the window geometry.
eval "$(xdotool search --onlyvisible --class rofi getwindowgeometry --shell | head -5)"
xdotool mousemove 20 $((HEIGHT - 8))
expect "hovered button" green
xdotool mousemove 900 700
expect "pointer left" blue
kill "$PID"
wait "$PID" 2>/dev/null
PID=

cat >"$W/script" <<SCRIPT
#!/bin/sh
[ "\$ROFI_RETV" = 0 ] || exit 0
printf 'one\0preview\037$W/blue.png\ntwo\n'
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -theme-str "$THEME" -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
wait_window
expect "script row" blue
xdotool key Down
expect "script row without preview" none
kill "$PID"
wait "$PID" 2>/dev/null
PID=

height() { xdotool search --onlyvisible --class rofi getwindowgeometry |
  sed -n 's/.*Geometry: [0-9]*x//p'; }
# The widget's own preview property: shown for a row without a preview (and
# with no rows at all), at the same height.
printf "one\0preview\037%s\ntwo\n" "$W/red.png" |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME preview { preview: \"$W/yellow.png\"; }" \
    >/dev/null 2>"$W/err" &
PID=$!
wait_window
expect "fallback: row with a preview" red
h1=$(height)
xdotool key Down
expect "fallback: row without a preview" yellow
h2=$(height)
[ -n "$h1" ] && [ "$h1" = "$h2" ] || fail "fallback: height $h1 then $h2"
xdotool type zzz
expect "fallback: no rows" yellow
kill "$PID"
wait "$PID" 2>/dev/null
PID=

# hide-empty: false keeps the room without any image.
printf "one\0preview\037%s\ntwo\n" "$W/red.png" |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME preview { hide-empty: false; }" >/dev/null 2>"$W/err" &
PID=$!
wait_window
expect "hide-empty: row with a preview" red
h1=$(height)
xdotool key Down
expect "hide-empty: row without a preview" none
h2=$(height)
[ -n "$h1" ] && [ "$h1" = "$h2" ] || fail "hide-empty false: height $h1 then $h2"
echo "ok: preview"
