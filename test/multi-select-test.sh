#!/usr/bin/env bash
# End-to-end check of whole-list selection under dmenu -multi-select in a
# virtual X server: the `selected` row option checks a row from the start;
# kb-select-all (Alt+a) and kb-select-invert (Alt+i) act on the rows the
# filter shows, skipping nonselectable rows; kb-select-none (Alt+d) unchecks
# every row; without -multi-select the keys do nothing. The keys have no
# default (the test binds Alt+a/d/i), so -kb-custom-1 Alt+a works. Skipped (exit 77)
# without xvfb-run or xdotool. Also: kb-select-N, the `accepted` event of
# -persist, and the control socket's `multi on|off`.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_MULTI_SELECT_TEST_INNER:-}" ]; then
  ROFI_MULTI_SELECT_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# pick ROWS ARGS... -- KEYS...: the rows rofi prints, space separated.
pick() {
  local rows=$1
  shift
  local args=()
  while [ "$1" != -- ]; do args+=("$1"); shift; done
  shift
  printf '%b' "$rows" | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu "${args[@]}" >"$W/out" 2>"$W/err" &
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
    sleep 0.15
  done
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  wait "$PID" 2>/dev/null
  echo $? >"$W/rc"
  PID=
  tr '\n' ' ' <"$W/out"
}

KEYS="-kb-select-all Alt+a -kb-select-none Alt+d -kb-select-invert Alt+i"
ROWS='alpha\nbeta\0selected\037true\ngamma\ndelta\n'
check() {
  local want=$1
  shift
  local got
  got=$(pick "$ROWS" -multi-select $KEYS "$@")
  [ "$got" = "$want" ] || fail "$*: expected '$want', got '$got'"
}
check 'beta ' -- Return
check 'alpha beta gamma delta ' -- alt+a Return
check 'alpha gamma delta ' -- alt+i Return
check 'alpha ' -- alt+a alt+d Return
# Under a filter: only the rows shown (beta, delta).
check 'beta delta ' -- type:ta alt+a BackSpace BackSpace Return
# A nonselectable row is not checked.
ROWS='alpha\nbeta\0nonselectable\037true\ngamma\n'
check 'alpha gamma ' -- alt+a Return
# Without -multi-select the keys do nothing, and the row option is ignored.
got=$(pick 'alpha\nbeta\0selected\037true\n' $KEYS -- alt+a Return)
[ "$got" = 'alpha ' ] || fail "no -multi-select: got '$got'"
# Unbound by default: a custom key on Alt+a takes it (exit 10, no clash).
pick 'alpha\nbeta\n' -multi-select -kb-custom-1 Alt+a -- alt+a >/dev/null
rc=$(cat "$W/rc")
[ "$rc" = 10 ] || fail "-kb-custom-1 Alt+a: exit $rc, expected 10"
# kb-select-N accepts row N, also with -multi-select (nothing is checked).
got=$(pick 'alpha\nbeta\ngamma\n' -- super+2)
[ "$got" = 'beta ' ] || fail "kb-select-2: got '$got'"
got=$(pick 'alpha\nbeta\ngamma\n' -multi-select -- super+3)
[ "$got" = 'gamma ' ] || fail "kb-select-3 -multi-select: got '$got'"
echo "ok: multi-select whole-list keys"

# Rows sent with the control socket's rows take the selected option too.
if command -v socat >/dev/null; then
  rm -f "$W/sock"
  printf 'x\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
    -dmenu -multi-select -control-socket "$W/sock" >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  sleep 0.3
  printf 'rows 3\nalpha\nbeta\0selected\037true\ngamma\0selected\037true\n' |
    socat - UNIX-CONNECT:"$W/sock" || fail "socat"
  sleep 0.4
  xdotool key Return
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  wait "$PID" 2>/dev/null
  PID=
  got=$(tr '\n' ' ' <"$W/out")
  [ "$got" = 'beta gamma ' ] || fail "control rows: got '$got'"
  echo "ok: selected rows over the control socket"
fi

# -persist: an `accepted` line with the number of rows ends an accept, not a
# kb-custom key; `multi off` and `multi on` switch an open menu.
if command -v socat >/dev/null; then
  wait_lines() {
    for _ in $(seq 100); do
      [ "$(wc -l <"$W/out")" -ge "$1" ] && return 0
      sleep 0.05
    done
    fail "expected $1 output lines, got: $(cat "$W/out")"
  }
  send() { printf '%b' "$1" | timeout 5 socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; sleep 0.3; }
  rm -f "$W/sock"
  printf 'a\nb\nc\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -persist -multi-select -control-socket "$W/sock" \
    $KEYS -kb-custom-1 Alt+1 -format 'i s' >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  sleep 0.5
  xdotool key Return; wait_lines 2
  xdotool key alt+i; sleep 0.2
  xdotool key alt+1; wait_lines 5
  xdotool key Return; wait_lines 9
  # Off: one accept, the checks gone.
  send 'multi off\n'
  xdotool key Return; wait_lines 10
  xdotool key alt+a; sleep 0.2
  xdotool key Return; wait_lines 11
  send 'multi maybe\n'
  # On again: no checks left over; rows can check some.
  send 'multi on\nrows 3\nx\ny\0selected\037true\nz\0selected\037true\n'
  xdotool key Return; wait_lines 14
  # Typed text that matches no row.
  send 'rows 1\nx\n'
  xdotool type qq; sleep 0.2
  xdotool key ctrl+Return; wait_lines 16
  send 'close\n'
  wait "$PID"
  PID=
  expected=$(printf '%s\n' 'accept	0 a' 'accepted	1' 'kb-custom-1	0 a' \
    'kb-custom-1	1 b' 'kb-custom-1	2 c' 'accept	0 a' 'accept	1 b' \
    'accept	2 c' 'accepted	3' 'accept	0 a' 'accept	0 a' 'accept	1 y' \
    'accept	2 z' 'accepted	2' 'custom	-1 qq' 'accepted	1')
  [ "$(cat "$W/out")" = "$expected" ] || fail "persist: got $(cat "$W/out")"
  grep -q "multi needs on or off, got: 'maybe'" "$W/err" || fail "bad multi not reported"
  echo "ok: accepted event and multi on|off"
fi

# `rows` with selected rows shows their count in the overlay.
if command -v socat >/dev/null && command -v import >/dev/null &&
  command -v convert >/dev/null; then
  rm -f "$W/sock"
  printf 'a\nb\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config \
    -pid "$W/pid" -dmenu -persist -multi-select -control-socket "$W/sock" \
    -theme-str 'overlay { background-color: #ff0000; }' >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  sleep 0.5
  red() {
    import -window root "$W/shot.png"
    convert "$W/shot.png" -fill black +opaque '#ff0000' -fill white \
      -opaque '#ff0000' -format '%[fx:mean>0]' info:
  }
  [ "$(red)" = 0 ] || fail "overlay shown with nothing checked"
  send 'rows 2\nx\0selected\037true\ny\n'
  sleep 0.3
  [ "$(red)" = 1 ] || fail "rows with a selected row: no overlay"
  send 'rows 2\nx\ny\n'
  sleep 0.3
  [ "$(red)" = 0 ] || fail "rows without selected rows: overlay left"
  send 'close\n'
  wait "$PID"
  PID=
  echo "ok: checked count after rows"
fi
