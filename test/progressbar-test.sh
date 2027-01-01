#!/usr/bin/env bash
# End-to-end check of the progressbar widget in a virtual X server: drawing
# its theme value, a runtime value change, and clicks reported to dmenu
# (-format v) and script modes (ROFI_VALUE). Skipped (exit 77) without
# xvfb-run, xdotool, socat or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_PROGRESSBAR_TEST_INNER:-}" ]; then
  ROFI_PROGRESSBAR_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# A 400px bar in the top left corner of the screen, 40px high.
THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 400px; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; children: [ progressbar-seek, listview ]; }
progressbar-seek { expand: false; handle-width: 40px; padding: 0; margin: 0;
  border: 0; value: 0.5; handle-color: #ff0000; background-color: #0000ff;
  action: "kb-custom-1"; }'

wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.5
}
# Color of the screen pixel at x,y.
pixel() {
  import -window root "$W/shot.png"
  convert "$W/shot.png" -format "%[pixel:p{$1,$2}]" info:
}
is_red() { case $(pixel "$1" "$2") in *red* | *'255,0,0'*) return 0 ;; esac; return 1; }

printf 'alpha\nbeta\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" -control-socket "$W/sock" -kb-custom-1 Alt+1 \
    -format 'v i' >"$W/out" 2>"$W/err" &
PID=$!
wait_window
is_red 100 20 || fail "value 0.5: the left half is not filled ($(pixel 100 20))"
is_red 300 20 && fail "value 0.5: the right half is filled"
printf 'theme progressbar-seek { value: 0.9; }\n' | socat - UNIX-CONNECT:"$W/sock"
sleep 0.5
is_red 300 20 || fail "value 0.9 over the socket did not redraw ($(pixel 300 20))"

xdotool mousemove 100 20 click 1
wait "$PID"
code=$?
PID=
[ "$code" -eq 10 ] || fail "click: expected exit 10 (kb-custom-1), got $code"
[ "$(cat "$W/out")" = "0.2500 0" ] || fail "click: got '$(cat "$W/out")'"

# A key accept afterwards reports no value.
printf 'alpha\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" -format 'v|i' >"$W/out" 2>"$W/err" &
PID=$!
wait_window
xdotool key Return
wait "$PID"
PID=
[ "$(cat "$W/out")" = "|0" ] || fail "key accept: got '$(cat "$W/out")'"

# Script mode gets the fraction in ROFI_VALUE.
cat >"$W/script" <<'SCRIPT'
#!/bin/sh
if [ "$ROFI_RETV" -ge 10 ]; then
  echo "$ROFI_RETV ${ROFI_VALUE-none}" >"$(dirname "$0")/picked"
  exit 0
fi
printf '\0use-hot-keys\037true\n'
echo alpha
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -theme-str "$THEME" -kb-custom-1 Alt+1 -modes "s:$W/script" -show s \
  >/dev/null 2>"$W/err" &
PID=$!
wait_window
xdotool mousemove 300 20 click 1
timeout 5 tail --pid="$PID" -f /dev/null || fail "script: rofi still open"
PID=
[ "$(cat "$W/picked" 2>/dev/null)" = "10 0.7500" ] ||
  fail "script: got '$(cat "$W/picked" 2>/dev/null)'"
echo "ok: progressbar"
