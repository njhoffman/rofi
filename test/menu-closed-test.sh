#!/usr/bin/env bash
# End-to-end check of -on-menu-closed in a virtual X server: it runs once,
# after the window is gone, with {result} (accept, custom, kb-custom-N,
# cancel), {entry} and {input}; a menu closed another way (the control
# socket's close) reports cancel. rofi exits too fast for a hook to tell
# the two orders apart, so the window and lock checks hold for the other
# hooks too in practice; the order itself comes from rofi.c starting the
# hook after cleanup(). Skipped (exit 77) without xvfb-run, xdotool or flock.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool flock; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_MENU_CLOSED_TEST_INNER:-}" ]; then
  ROFI_MENU_CLOSED_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }
# The hook logs its arguments, how many rofi windows are still shown, and
# whether rofi still holds its pid file's lock: rofi lets go of it while
# tearing down the window, before -on-menu-closed is started, so "locked"
# never shows.
cat >"$W/hook" <<SH
#!/bin/sh
n=\$(xdotool search --onlyvisible --class rofi 2>/dev/null | wc -l)
flock -n "$W/pid" true || n="\$n locked"
echo "\$1|\$2|\$3|\$n" >>"$W/log"
SH
chmod +x "$W/hook"

# run KEYS...: rofi -dmenu on two rows, the keys (or "type:TEXT"), exit.
run() {
  printf 'alpha\nbeta\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -on-menu-closed "$W/hook {result} {entry} {input}" \
    "${EXTRA[@]}" >/dev/null 2>"$W/err" &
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

EXTRA=()
run Down Return; wait_lines 1
run type:zz ctrl+Return; wait_lines 2
run alt+1; wait_lines 3
run type:al Escape; wait_lines 4
expected=$(printf '%s\n' 'accept|beta||0' 'custom|zz|zz|0' 'kb-custom-1|alpha||0' \
  'cancel||al|0')
[ "$(cat "$W/log")" = "$expected" ] || fail "unexpected hook runs"
echo "ok: on-menu-closed after the window is gone"

# A -persist menu that took an accept, then ended by a signal: cancel.
: >"$W/log"
EXTRA=(-persist)
( sleep 2.5; kill -TERM "$(cat "$W/pid")" ) &
run Return
wait_lines 1
[ "$(cat "$W/log")" = 'cancel|||0' ] || fail "persist and SIGTERM: unexpected hook run"
echo "ok: on-menu-closed after an accept of a persistent menu"

# Closed by the control socket: cancel. Needs socat.
if command -v socat >/dev/null; then
  : >"$W/log"
  EXTRA=(-persist -control-socket "$W/sock")
  (
    for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
    sleep 0.3
    printf 'close\n' | socat - UNIX-CONNECT:"$W/sock"
  ) &
  run
  wait_lines 1
  [ "$(cat "$W/log")" = 'cancel|||0' ] || fail "control close: unexpected hook run"
  echo "ok: on-menu-closed after the control socket's close"
fi
