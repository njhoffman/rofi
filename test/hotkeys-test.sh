#!/usr/bin/env bash
# End-to-end check of row hotkeys (-hotkeys-when-empty, hotkey row option)
# in a virtual X server. Skipped (exit 77) without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_HOTKEYS_TEST_INNER:-}" ]; then
  ROFI_HOTKEYS_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# Wait for the rofi window, then send each argument: a key name for
# xdotool key, or "type:TEXT".
keys() {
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
    sleep 0.15
  done
}

# Run dmenu over three rows (o and t bound, three not), send keys, and
# check the -format i output.
dmenu_case() {
  local name=$1 mode=$2 want=$3
  shift 3
  printf 'one\0hotkey\037o\ntwo\0hotkey\037t\nthree\n' |
    XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
      -hotkeys-when-empty "$mode" -format i ${THEME:+-theme-str "$THEME"} \
      >"$W/out" 2>"$W/err" &
  PID=$!
  keys "$@"
  timeout 5 tail --pid="$PID" -f /dev/null || fail "$name: rofi still open"
  PID=
  [ "$(cat "$W/out")" = "$want" ] ||
    fail "$name: expected '$want', got '$(cat "$W/out")'"
}

dmenu_case "accept" accept 1 t
dmenu_case "select" select 1 t Return
# '/' starts filtering: t is typed, so "th" leaves only three.
dmenu_case "slash" accept 2 slash type:th Return
# A key no row uses types into the filter.
dmenu_case "unbound" accept 2 h Return
# Once the filter is emptied again, the hotkeys are back.
dmenu_case "re-armed" accept 1 slash x BackSpace t
# A layout without an entry: the hotkeys still work; / and unbound keys do
# nothing.
THEME='inputbar { children: [ prompt ]; }'
dmenu_case "no entry" accept 1 t
dmenu_case "no entry, select" select 0 slash h o Return
THEME=

# -keys-when-empty: plain keys act until '/' starts filtering. Rows are one,
# two, three; j and k move, e is kb-custom-1 and Z kb-custom-20.
keys_case() {
  local name=$1 want=$2 code=$3
  shift 3
  printf 'one\ntwo\nthree\n' |
    XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
      -keys-when-empty -kb-row-down j,Down -kb-row-up k,Up -kb-custom-1 e \
      -kb-custom-20 Z -format 'i f' >"$W/out" 2>"$W/err" &
  PID=$!
  keys "$@"
  local status
  timeout 5 tail --pid="$PID" -f /dev/null || fail "$name: rofi still open"
  wait "$PID"
  status=$?
  PID=
  [ "$(cat "$W/out")" = "$want" ] ||
    fail "$name: expected '$want', got '$(cat "$W/out")'"
  [ "$status" = "$code" ] || fail "$name: expected exit $code, got $status"
}
keys_case "keys: move" "2 " 0 j j k j Return
keys_case "keys: custom" "1 " 10 j e
keys_case "keys: custom 20, shifted" "0 " 29 shift+z
keys_case "keys: unbound does nothing" "0 " 0 x t Return
# "ee" is in three only; typed after /, no key acts.
keys_case "keys: filter" "2 ee" 0 slash e e Return
keys_case "keys: emptied" "1 " 0 slash t BackSpace j Return
# Escape clears the filter, then closes.
keys_case "keys: escape, then move" "1 " 0 slash t h Escape j Return
keys_case "keys: escape twice" "" 1 slash t Escape Escape

# Script mode: the option comes from the script; accept runs the row.
cat >"$W/script" <<'SCRIPT'
#!/bin/sh
if [ "$ROFI_RETV" = 1 ]; then
  echo "$1" >"$(dirname "$0")/picked"
  exit 0
fi
printf '\0hotkeys-when-empty\037accept\n'
printf 'one\0hotkey\037o\ntwo\0hotkey\037t\n'
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -modes "s:$W/script" -show s >/dev/null 2>"$W/err" &
PID=$!
keys o
timeout 5 tail --pid="$PID" -f /dev/null || fail "script: rofi still open"
PID=
[ "$(cat "$W/picked" 2>/dev/null)" = one ] || fail "script: hotkey did not accept"
echo "ok: hotkeys"
