#!/usr/bin/env bash
# End-to-end check of a requested selection landing on the new rows, in a
# virtual X server:
# - script mode: going back up a nested menu (100 rows, then 5) with
#   new-selection returns to the row it came from, also when that row is
#   past the end of the short list (upstream #2037);
# - dmenu control socket: `select` on a row the filter hides highlights it
#   once the filter shows it, unless the highlight was moved before.
# The highlight is read through -on-selection-changed. Skipped (exit 77)
# without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_NEW_SELECTION_TEST_INNER:-}" ]; then
  ROFI_NEW_SELECTION_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }

# Top menu: r0..r99, each row's info its index. A row opens a submenu whose
# "< Back" row carries that index back as new-selection.
cat >"$W/script" <<'SH'
#!/bin/sh
printf '\000keep-selection\037true\n'
case "$1" in
r*)
  printf '\000new-selection\0370\n'
  printf '< Back\000info\037%s\n' "${1#r}"
  for i in 1 2 3 4; do printf 's%d\n' "$i"; done
  ;;
*)
  [ -n "${ROFI_INFO:-}" ] && printf '\000new-selection\037%s\n' "$ROFI_INFO"
  i=0
  while [ "$i" -lt 100 ]; do printf 'r%d\000info\037%d\n' "$i" "$i"; i=$((i + 1)); done
  ;;
esac
SH
chmod +x "$W/script"
printf '#!/bin/sh\necho "$1" >>"%s"\n' "$W/log" >"$W/hook"
chmod +x "$W/hook"

wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.3
}
keys() { for k in "$@"; do xdotool key "$k"; sleep 0.15; done; sleep 0.4; }
last() { tail -n 1 "$W/log" 2>/dev/null; }
close() { kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=; }

XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -modes "nest:$W/script" -show nest -on-selection-changed "$W/hook {entry}" \
  >/dev/null 2>"$W/err" &
PID=$!
wait_window
# Row 6 is past the end of the 5-row submenu.
keys Down Down Down Down Down Down
[ "$(last)" = r6 ] || fail "did not reach r6"
keys Return
[ "$(last)" = '< Back' ] || fail "submenu not shown"
keys Return
[ "$(last)" = r6 ] || fail "back from the submenu: expected r6, got '$(last)'"
# Row 2 is inside the submenu's length.
keys Up Up Up Up Return Return
[ "$(last)" = r2 ] || fail "back from the submenu: expected r2, got '$(last)'"
close
echo "ok: script new-selection"

# Control socket `select` on a row the filter hides: highlighted once the
# filter shows it (it used to fall back to the first row shown). Needs socat.
if ! command -v socat >/dev/null; then
  echo "skip: socat not found (control socket case)"
  exit 0
fi
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; }
dmenu() {
  : >"$W/log"
  printf 'alpha\nbeta\ngamma\ndelta\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" \
    -no-config -pid "$W/pid" -dmenu -persist -control-socket "$W/sock" \
    -on-selection-changed "$W/hook {entry}" >/dev/null 2>"$W/err" &
  PID=$!
  wait_window
}
dmenu
xdotool type e # beta, delta
sleep 0.4
send 'select 2\n' # gamma, hidden
sleep 0.3
keys BackSpace
[ "$(last)" = gamma ] || fail "select on a hidden row: expected gamma, got '$(last)'"
close
# Moving the highlight drops the request.
dmenu
xdotool type e
sleep 0.4
send 'select 2\n'
sleep 0.3
keys Down
[ "$(last)" = delta ] || fail "Down: expected delta, got '$(last)'"
keys BackSpace
[ "$(last)" != gamma ] || fail "select came back after the highlight was moved"
close
echo "ok: control socket select on a filtered row"
