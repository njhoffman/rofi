#!/usr/bin/env bash
# End-to-end check of -on-entry-accepted in a virtual X server: {entry} is
# the accepted row, or the typed text when it is accepted as custom input;
# {input} is the typed text; custom input with nothing typed runs nothing.
# Skipped (exit 77) without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_ENTRY_ACCEPTED_TEST_INNER:-}" ]; then
  ROFI_ENTRY_ACCEPTED_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }
printf '#!/bin/sh\necho "$1|$2" >>"%s"\n' "$W/log" >"$W/hook"
chmod +x "$W/hook"

# accept KEYS...: open rofi -dmenu on two rows, send the keys (or
# "type:TEXT"), wait for it to exit.
accept() {
  printf 'alpha\nbeta\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -on-entry-accepted "$W/hook {entry} {input}" \
    >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.3
  for k in "$@"; do
    case $k in
    type:*) xdotool type "${k#type:}" ;;
    *) xdotool key "$k" ;;
    esac
    sleep 0.1
  done
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  wait "$PID" 2>/dev/null
  PID=
}
lines() { [ -f "$W/log" ] && wc -l <"$W/log" || echo 0; }
wait_lines() {
  for _ in $(seq 60); do [ "$(lines)" -ge "$1" ] && return 0; sleep 0.05; done
  fail "expected $1 hook runs"
}

accept Return; wait_lines 1
accept type:be Return; wait_lines 2
accept type:zzz Return; wait_lines 3
accept type:al ctrl+Return; wait_lines 4
# Custom input with nothing typed: no run (checked once the next one lands).
accept ctrl+Return
accept type:x ctrl+Return; wait_lines 5
expected=$(printf '%s\n' 'alpha|' 'beta|be' 'zzz|zzz' 'al|al' 'x|x')
[ "$(cat "$W/log")" = "$expected" ] || fail "unexpected hook arguments"
echo "ok: on-entry-accepted"

# A row with quotes, double spaces and $( ) reaches the hook whole, as one
# argument, and nothing in it runs. -on-menu-canceled is spawned directly,
# not through run-command.
: >"$W/log"
printf '#!/bin/sh\necho "$#|$1" >>"%s"\n' "$W/log" >"$W/count"
printf '#!/bin/sh\necho wrapped >>"%s"\n' "$W/log" >"$W/wrap"
chmod +x "$W/count" "$W/wrap"
row="it's \"two  words\" \$(touch $W/ran) end"
odd() {
  printf '%s\n' "$row" | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -run-command "$W/wrap {cmd}" \
    -on-entry-accepted "$W/count {entry}" \
    -on-menu-canceled "$W/count canceled" >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.3
  xdotool key "$1"
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  wait "$PID" 2>/dev/null
  PID=
}
odd Return; wait_lines 1
odd Escape; wait_lines 2
sleep 0.2
expected=$(printf '%s\n' "1|$row" '1|canceled')
[ "$(cat "$W/log")" = "$expected" ] || fail "row text split or parsed"
[ ! -e "$W/ran" ] || fail "\$( ) in a row was run"
echo "ok: row text kept whole"
