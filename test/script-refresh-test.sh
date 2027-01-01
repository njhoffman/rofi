#!/usr/bin/env bash
# End-to-end check of the script mode `refresh` option in a virtual X server.
# Skipped (exit 77) without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_REFRESH_TEST_INNER:-}" ]; then
  ROFI_REFRESH_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
trap 'kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- calls"; cat "$W/log"; echo "--- stderr"; cat "$W/err"; exit 1; }
# Wait until the script was called at least N times.
wait_calls() {
  for _ in $(seq 200); do
    [ "$(wc -l <"$W/log" 2>/dev/null || echo 0)" -ge "$1" ] && return 0
    sleep 0.05
  done
  fail "expected $1 script calls"
}

# Generation N lists rows r0-gN..r2-gN and asks for a refresh until gen 5.
cat >"$W/script" <<'SCRIPT'
#!/bin/sh
W=$(dirname "$0")
printf '%s|%s|%s\n' "$ROFI_RETV" "${ROFI_INPUT-}" "${1-}" >>"$W/log"
[ "$ROFI_RETV" = 1 ] && exit 0
gen=$(( $(cat "$W/gen" 2>/dev/null || echo 0) + 1 ))
echo "$gen" >"$W/gen"
[ "$gen" -lt 5 ] && printf '\0refresh\037300\n'
printf '\0message\037gen %s\n' "$gen"
printf 'r0-g%s\nr1-g%s\nr2-g%s\n' "$gen" "$gen" "$gen"
SCRIPT
chmod +x "$W/script"
: >"$W/log"

XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
wait_calls 1
sleep 0.3
xdotool key Down
xdotool type r
wait_calls 5
# Refreshing stopped once a run left the option out.
sleep 1
[ "$(wc -l <"$W/log")" -eq 5 ] || fail "refresh did not stop"
xdotool key Return
wait_calls 6
wait "$PID"

head -1 "$W/log" | grep -q '^0||$' || fail "first call is not ROFI_RETV=0"
[ "$(grep -c '^4|' "$W/log")" -eq 4 ] || fail "expected 4 refresh calls"
# The filter typed meanwhile reached later refreshes.
tail -2 "$W/log" | head -1 | grep -q '^4|r|$' || fail "filter not passed on"
# Highlight kept on row 1 across refreshes; the latest rows are selected.
tail -1 "$W/log" | grep -q '^1|r|r1-g5$' || fail "selection not kept"
echo "ok: script refresh"
