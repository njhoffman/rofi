#!/usr/bin/env bash
# End-to-end check of -script-async in a virtual X server:
# - the window shows while the script's first run is still writing rows,
#   and rows written later are added;
# - without it, the window waits for the script to exit;
# - a refresh run does not block the menu, and its rows replace the old
#   ones once it ends.
# The highlight is read through -on-selection-changed. Skipped (exit 77)
# without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_SCRIPT_ASYNC_TEST_INNER:-}" ]; then
  ROFI_SCRIPT_ASYNC_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }
printf '#!/bin/sh\necho "$1" >>"%s"\n' "$W/log" >"$W/hook"
chmod +x "$W/hook"

# slow: a row, a pause, another row, then a mark that it ended.
cat >"$W/slow" <<SH
#!/bin/sh
printf '\000prompt\037slow\n'
echo a
sleep 1.5
echo b
: >"$W/done"
SH
# refresh: x and y, and a refresh run 300 ms later that takes 1.5 s to
# write r1 and r2 (and asks for no further refresh).
cat >"$W/refresh" <<SH
#!/bin/sh
if [ "\${ROFI_RETV:-0}" = 4 ]; then
  : >"$W/refreshing"
  sleep 1.5
  echo r1
  echo r2
  exit 0
fi
printf '\000refresh\037300\n'
echo x
echo y
SH
# themed: a theme line after the window is shown rebuilds it.
cat >"$W/themed" <<SH
#!/bin/sh
echo a
sleep 0.8
printf '\000theme\037window { width: 300px; }\n'
echo b
: >"$W/done"
SH
chmod +x "$W/slow" "$W/refresh" "$W/themed"

# start SCRIPT ARGS...: rofi -show on it; echoes nothing.
start() {
  local script=$1
  shift
  rm -f "$W/done" "$W/refreshing"
  : >"$W/log"
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
    -modes "s:$W/$script" -show s -on-selection-changed "$W/hook {entry}" \
    "$@" >/dev/null 2>"$W/err" &
  PID=$!
}
# shown: wait for the window; prints whether the script had ended then.
shown() {
  for _ in $(seq 200); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.02
  done
  [ -e "$W/done" ] && echo ended || echo running
}
last() { tail -n 1 "$W/log" 2>/dev/null; }
wait_for() {
  for _ in $(seq 100); do [ -e "$1" ] && return 0; sleep 0.05; done
  fail "$1 never appeared"
}
close() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; }

start slow -script-async
[ "$(shown)" = running ] || fail "-script-async: the window waited for the script"
wait_for "$W/done"
sleep 0.4
xdotool key End
sleep 0.4
[ "$(last)" = b ] || fail "-script-async: row b not added, got '$(last)'"
close
echo "ok: first run read asynchronously"

start slow
[ "$(shown)" = ended ] || fail "default: the window did not wait for the script"
close
echo "ok: synchronous by default"

start refresh -script-async
shown >/dev/null
wait_for "$W/refreshing"
xdotool key Down
sleep 0.4
[ "$(last)" = y ] || fail "refresh blocked the menu: got '$(last)'"
[ "$(wc -l <"$W/log")" -ge 1 ] || fail "no highlight logged"
sleep 1.6
# The highlight stays on the second row; the one above it is the new r1.
xdotool key Up
sleep 0.4
[ "$(last)" = r1 ] || fail "refresh rows not shown: got '$(last)'"
close
echo "ok: refresh run read asynchronously"

start themed -script-async
shown >/dev/null
wait_for "$W/done"
sleep 0.4
width=$(xdotool search --onlyvisible --class rofi getwindowgeometry |
  sed -n 's/.*Geometry: \([0-9]*\)x.*/\1/p' | head -n 1)
[ "$width" = 300 ] || fail "theme line read late: width $width, expected 300"
close
echo "ok: a theme line read late rebuilds the window"
