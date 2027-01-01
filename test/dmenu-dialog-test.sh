#!/usr/bin/env bash
# End-to-end check of control socket commands sent while an error dialog
# (here of an -on-selection-changed command that does not exist) covers a
# dmenu -persist menu, in a virtual X server: they act on the menu, not the
# dialog. Skipped (exit 77) without xvfb-run, xdotool or socat.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_DIALOG_TEST_INNER:-}" ]; then
  ROFI_DIALOG_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }
send() { printf '%b' "$1" | timeout 5 socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; sleep 0.3; }
alive() { kill -0 "$PID" 2>/dev/null || fail "$1: rofi is gone"; }
size() { xdotool search --onlyvisible --class rofi getwindowgeometry | sed -n 's/.*Geometry: //p'; }
wait_lines() {
  for _ in $(seq 100); do
    [ "$(wc -l <"$W/out")" -ge "$1" ] && return 0
    sleep 0.05
  done
  fail "expected $1 output lines"
}
ended() {
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  kill -0 "$PID" 2>/dev/null && fail "$1: still open"
  wait "$PID"
  status=$?
  PID=
}
# A menu of 20 rows.
start() {
  rm -f "$W/sock"
  seq 1 20 | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -persist -control-socket "$W/sock" -format 'i s' \
    -kb-select-all Alt+a "$@" >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  [ -S "$W/sock" ] || fail "no control socket"
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.5
}
hook=$W/hook
dialog() {
  # The hook works for the menu's first highlight and is gone for the next.
  printf '#!/bin/sh\n' >"$hook"
  chmod +x "$hook"
  start -on-selection-changed "$hook" "$@"
  rm "$hook"
  menu_size=$(size)
  xdotool key Down
  sleep 0.5
  dialog_size=$(size)
  [ "$dialog_size" != "$menu_size" ] || fail "no dialog"
}

# Every command, then the dialog dismissed: the menu shows what they set.
dialog
printf '#!/bin/sh\n' >"$hook"
chmod +x "$hook"
for c in 'message hello\n' 'prompt hi\n' 'breadcrumb a/b\n' 'theme window { border: 2px; }\n' \
  'layout window { width: 300px; }\n' 'multi on\n' 'rows 2\nq\nr\n' 'select 1\n' 'flash 0\n' \
  'keys kb-custom-2=x\n' 'keys\n'; do
  send "$c"
  alive "$c under a dialog"
  [ "$(size)" = "$dialog_size" ] || fail "$c: drew over the dialog"
done
xdotool key alt+a
sleep 0.2
alive "kb-select-all under a dialog"
xdotool key Escape
sleep 0.4
alive "dialog dismissed"
case $(size) in 300x*) ;; *) fail "the layout sent under the dialog is not shown: $(size)" ;; esac
xdotool key Return; wait_lines 2
xdotool key Up Return; wait_lines 4
send 'close\n'
ended "close"
expected=$(printf '%s\n' 'accept	1 r' 'accepted	1' 'accept	0 q' 'accepted	1')
[ "$(cat "$W/out")" = "$expected" ] || fail "unexpected events"

# close ends the menu, dialog and all.
dialog
send 'close\n'
ended "close under a dialog"
[ "$status" -eq 1 ] || fail "close under a dialog: exit $status"
[ ! -e "$W/sock" ] || fail "close under a dialog: socket left"

# A dialog of the hook run for the accept that ends the menu (no -persist):
# the dialog is shown, and dismissed ends rofi; -on-menu-closed still says
# accept.
rm -f "$W/sock"
printf 'a\nb\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -on-entry-accepted "$W/gone" \
  -on-menu-closed "touch $W/closed-{result}-{entry}" >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do
  xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
  sleep 0.05
done
sleep 0.5
xdotool key Return
sleep 0.5
xdotool key Escape
ended "dialog of the last accept"
[ "$status" -eq 0 ] || fail "dialog of the last accept: exit $status"
[ "$(cat "$W/out")" = a ] || fail "dialog of the last accept: unexpected output"
for _ in $(seq 60); do ls "$W" | grep -q closed- && break; sleep 0.05; done
[ -e "$W/closed-accept-a" ] || fail "-on-menu-closed: $(ls "$W" | grep closed-)"
echo "ok: control commands under an error dialog"
