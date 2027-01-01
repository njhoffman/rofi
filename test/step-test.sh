#!/usr/bin/env bash
# End-to-end check of row steps in a virtual X server: a row with \0step
# takes Left/Right while the entry is empty and the wheel over it. dmenu
# exits with kb-custom-18 (27, down) or kb-custom-19 (28, up) and the signed
# step in -format v; with -persist it reports "step" events and stays open;
# script mode gets ROFI_RETV 27/28 and ROFI_VALUE. Skipped (exit 77) without
# xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_STEP_TEST_INNER:-}" ]; then
  ROFI_STEP_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# \0375 is \037 (bash printf reads \0 and up to two digits) and 5.
ROWS='volume\0step\0375\nmute\nbalance\0step\037-0.5\n'
THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0; width: 300px; }'

wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  # Under load the keyboard grab can lag the window.
  sleep 0.8
}
# keys ...: send each argument: a key name for xdotool key, "type:TEXT",
# or "wheel:up|down@Y" (the wheel at x 100, y Y).
keys() {
  for k in "$@"; do
    case $k in
    type:*) xdotool type "${k#type:}" ;;
    wheel:*)
      local dir=${k#wheel:}
      xdotool mousemove 100 "${dir#*@}"
      sleep 0.2
      xdotool click "$([ "${dir%@*}" = up ] && echo 4 || echo 5)"
      ;;
    *) xdotool key "$k" ;;
    esac
    sleep 0.2
  done
}
# dmenu_case NAME WANT-EXIT WANT-OUT [ARGS --] KEYS...
dmenu_case() {
  local name=$1 want_rc=$2 want=$3 args=()
  shift 3
  if [ "${1:-}" = "--args" ]; then
    shift
    while [ "$1" != "--" ]; do args+=("$1"); shift; done
    shift
  fi
  printf "$ROWS" | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -format 'i v' -theme-str "$THEME" "${args[@]}" >"$W/out" 2>"$W/err" &
  PID=$!
  wait_window
  keys "$@"
  timeout 5 tail --pid="$PID" -f /dev/null || fail "$name: rofi still open"
  wait "$PID"
  local rc=$?
  PID=
  [ "$rc" = "$want_rc" ] || fail "$name: expected exit $want_rc, got $rc"
  [ "$(cat "$W/out")" = "$want" ] ||
    fail "$name: expected '$want', got '$(cat "$W/out")'"
}

dmenu_case "right" 28 "0 +5" Right
dmenu_case "left" 27 "0 -5" Left
# A negative step flips: Right gives -0.5.
dmenu_case "negative step" 28 "2 -0.5" Down Down Right
# With text in the entry, Left/Right move the cursor.
dmenu_case "entry text" 0 "0 " type:vol Left Left Return
# A row without a step ignores them.
dmenu_case "no step" 0 "1 " Down Right Left Return
# -persist reports steps as events and stays open.
dmenu_case "persist" 1 "$(printf 'step\t0 +5\nstep\t0 -5')" \
  --args -persist -- Right Left Escape
# The wheel over the first row (below the input bar) steps it.
dmenu_case "wheel" 28 "0 +5" wheel:up@40
dmenu_case "wheel down" 27 "0 -5" wheel:down@40

cat >"$W/script" <<SCRIPT
#!/bin/sh
if [ "\$ROFI_RETV" = 0 ]; then
  printf 'volume\0step\037%s\n' 5
else
  echo "\$ROFI_RETV \$ROFI_VALUE \$1" >"$W/script.out"
fi
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -theme-str "$THEME" \
  -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
wait_window
keys Right
# Script mode runs the script again and stays open.
for _ in $(seq 50); do
  [ -s "$W/script.out" ] && break
  sleep 0.1
done
keys Escape
timeout 5 tail --pid="$PID" -f /dev/null || fail "script: rofi still open"
PID=
[ "$(cat "$W/script.out" 2>/dev/null)" = "28 +5 volume" ] ||
  fail "script: expected '28 +5 volume', got '$(cat "$W/script.out" 2>/dev/null)'"
echo "ok: step"
