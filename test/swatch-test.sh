#!/usr/bin/env bash
# End-to-end check of color swatch icons in a virtual X server: a dmenu row
# with icon color:... draws the color (square by default, a circle with
# swatch-shape: circle), several colors draw a left-to-right gradient, and a
# swatch can end a list of fallback icon names. Skipped (exit 77) without
# xvfb-run, xdotool or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_SWATCH_TEST_INNER:-}" ]; then
  ROFI_SWATCH_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"

# One row whose 20px icon sits in the window's top left corner (x, y 0-19).
THEME="window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 200px; border: 0; padding: 0; background-color: #ffffff; }
mainbox { padding: 0; spacing: 0; children: [ listview ]; }
listview { lines: 1; spacing: 0; scrollbar: false; border: 0; padding: 0; }
element, element selected.normal { padding: 0; spacing: 0; background-color: #ffffff; }
element-icon { size: 20px; }"

# show ICON [THEME-EXTRA]
show() {
  printf 'row\0icon\037%s\n' "$1" |
    XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu -show-icons \
      -theme-str "$THEME ${2:-}" >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.8
  import -window root "$W/shot.png"
  kill "$PID"
  wait "$PID" 2>/dev/null
  PID=
}
# at X Y CHECK: CHECK is red, green, blue (that channel high, the others
# low) or white.
at() {
  local r g b
  read -r r g b < <(convert "$W/shot.png" -format \
    "%[fx:int(255*p{$1,$2}.r)] %[fx:int(255*p{$1,$2}.g)] %[fx:int(255*p{$1,$2}.b)]" info:)
  case $3 in
  red) [ "$r" -gt 180 ] && [ "$g" -lt 80 ] && [ "$b" -lt 80 ] && return 0 ;;
  green) [ "$g" -gt 180 ] && [ "$r" -lt 80 ] && [ "$b" -lt 80 ] && return 0 ;;
  blue) [ "$b" -gt 180 ] && [ "$r" -lt 80 ] && [ "$g" -lt 80 ] && return 0 ;;
  white) [ "$r" -gt 230 ] && [ "$g" -gt 230 ] && [ "$b" -gt 230 ] && return 0 ;;
  esac
  echo "FAIL: $CASE: at $1,$2 expected $3, got $r,$g,$b"
  echo "--- stderr"
  cat "$W/err"
  exit 1
}

CASE="square"; show "color:#ff0000"
at 10 10 red; at 1 1 red; at 18 18 red
CASE="circle"; show "color:#ff0000" "element-icon { swatch-shape: circle; }"
at 10 10 red; at 1 1 white; at 18 18 white
CASE="gradient"; show "color:#ff0000,#0000ff"
at 1 10 red; at 18 10 blue
CASE="named color"; show "color:lime"
at 10 10 green
CASE="fallback"; show "no-such-icon-anywhere,color:#00ff00"
at 10 10 green
CASE="invalid"; show "color:nope"
at 10 10 white
grep -q "Invalid color" "$W/err" || { echo "FAIL: invalid: no warning"; exit 1; }
echo "ok: swatch"
