#!/usr/bin/env bash
# End-to-end check of dmenu -persist, -persist-events and -control-socket in
# a virtual X server. Skipped (exit 77) without xvfb-run, xdotool or socat.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_PERSIST_TEST_INNER:-}" ]; then
  ROFI_PERSIST_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi

W=$(mktemp -d)
trap 'kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }
# Wait until stdout has at least N lines.
wait_lines() {
  for _ in $(seq 100); do
    [ "$(wc -l <"$W/out")" -ge "$1" ] && return 0
    sleep 0.05
  done
  fail "expected $1 output lines"
}
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; }

printf 'alpha\nbeta\ngamma\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist -persist-events select -control-socket "$W/sock" \
    -kb-custom-1 Alt+1 -format 'i s' >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket"
wait_lines 1 # the initial highlight

send 'select 2\n'; wait_lines 2
xdotool key Return; wait_lines 3
xdotool key alt+1; wait_lines 4
send 'rows 2\nnew-a\nnew-b\0icon\x1ffolder\n'
send 'select 1\n'; wait_lines 5
xdotool key Return; wait_lines 6
# A theme change, then an invalid one: reported, and the menu keeps working.
send 'theme window { background-color: #204020; } textbox-x { content: "a \\"b\\""; }\n'
send 'theme broken {\n'
send 'select 0\n'; wait_lines 7
grep -q 'theme: failed to parse' "$W/err" || fail "invalid theme not reported"
send 'close\n'
wait "$PID"; status=$?

expected=$(printf '%s\n' 'select	0 alpha' 'select	2 gamma' 'accept	2 gamma' \
  'kb-custom-1	2 gamma' 'select	1 new-b' 'accept	1 new-b' 'select	0 new-a')
[ "$(cat "$W/out")" = "$expected" ] || fail "unexpected events"
[ "$status" -eq 1 ] || fail "close should exit 1, got $status"
[ ! -e "$W/sock" ] || fail "socket not removed"
echo "ok: persist, events and control socket"
