#!/usr/bin/env bash
# End-to-end check of -on-mode-changed in a virtual X server: switching modes
# runs it with {mode} (the new mode) and {previous} (the one left); with a
# single mode, kb-mode-next changes nothing and runs nothing. Skipped
# (exit 77) without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_MODE_CHANGED_TEST_INNER:-}" ]; then
  ROFI_MODE_CHANGED_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }

printf '#!/bin/sh\necho row\n' >"$W/script"
chmod +x "$W/script"
printf '#!/bin/sh\necho "$1 $2" >>"%s"\n' "$W/log" >"$W/hook"
chmod +x "$W/hook"

# open MODES: rofi -show on the first of MODES, waiting for its window.
open() {
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -modes "$1" \
    -show "${1%%:*}" -on-mode-changed "$W/hook {mode} {previous}" \
    >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.3
}
lines() { [ -f "$W/log" ] && wc -l <"$W/log" || echo 0; }
wait_lines() {
  for _ in $(seq 60); do [ "$(lines)" -ge "$1" ] && return 0; sleep 0.05; done
  fail "expected $1 hook runs"
}
close() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; }

open "one:$W/script,two:$W/script,three:$W/script"
xdotool key shift+Right; wait_lines 1
xdotool key shift+Right; wait_lines 2
xdotool key shift+Left; wait_lines 3
close
expected=$(printf '%s\n' 'two one' 'three two' 'two three')
[ "$(cat "$W/log")" = "$expected" ] || fail "unexpected hook arguments"

# One mode: next and previous stay on it, so the hook does not run.
rm -f "$W/log"
open "solo:$W/script"
xdotool key shift+Right
xdotool key shift+Left
sleep 0.8
close
[ "$(lines)" -eq 0 ] || fail "hook ran without a mode change"
echo "ok: on-mode-changed"
