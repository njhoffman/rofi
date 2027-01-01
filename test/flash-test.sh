#!/usr/bin/env bash
# End-to-end check of the flash of an accepted row (dmenu -persist) and the
# control socket's flash command in a virtual X server. Skipped (exit 77)
# without xvfb-run, xdotool, socat, maim or convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat maim convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_FLASH_TEST_INNER:-}" ]; then
  ROFI_FLASH_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 800x600x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; cat "$W/out" "$W/err"; exit 1; }
send() { printf '%b' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; }

# Rows of 60 px from y 0, without text: one color each, black unless they
# flash (red, at most half of it).
start() {
  printf 'alpha\nbeta\ngamma\n' |
    XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu "$@" \
      -control-socket "$W/sock" -kb-custom-1 Alt+1 -format 'i s' \
      -theme-str '* { background-color: #000000; text-color: #000000; border: 0; padding: 0; margin: 0; spacing: 0; }
        window { location: north west; anchor: north west; width: 400px; }
        mainbox { children: [ listview ]; }
        listview { columns: 1; lines: 3; scrollbar: false; flash-duration: '"$DURATION"'; }
        element { padding: 20px; background-color: #000000; flash-color: #ff0000; }
        element normal.normal, element alternate.normal, element selected.normal { background-color: #000000; text-color: #000000; }
        element-text { background-color: transparent; text-color: #000000; }' \
      >"$W/out" 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  [ -S "$W/sock" ] || fail "no control socket"
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.4
  H=$(xdotool search --onlyvisible --class rofi getwindowgeometry |
    sed -n 's/.*Geometry: [0-9]*x//p')
}
stop() { send 'close\n'; wait "$PID"; PID=; }
# The red (0-255) in the left padding of rows 0, 1 and 2, as "r0 r1 r2".
reds() {
  timeout -k 1 5 maim -g "400x$H+0+0" "$W/shot.png" || fail "no screenshot"
  local row out=
  for row in 0 1 2; do
    out+="$(convert "$W/shot.png" -format \
      "%[fx:round(255*p{8,$((H * row / 3 + H / 6))}.r)] " info:)"
  done
  echo "${out% }"
}
# reds, where row $1 alone has to be red
flashes() {
  local r
  read -ra r <<<"$(reds)"
  for row in 0 1 2; do
    if [ "$row" = "$1" ]; then
      [ "${r[row]}" -gt 10 ] && [ "${r[row]}" -le 130 ] || fail "$2: row $row: ${r[*]}"
    else
      [ "${r[row]}" -eq 0 ] || fail "$2: row $row is not black: ${r[*]}"
    fi
  done
}
dark() { [ "$(reds)" = "0 0 0" ] || fail "$1: $(reds)"; }

# A long flash, so that a slow machine still catches it.
DURATION=3000
start -persist -no-custom
dark "before"
xdotool key Return; sleep 0.2
flashes 0 "accept"
# Through a relayout, which rebuilds the widgets, and new rows.
send 'layout\n'; sleep 0.2
flashes 0 "layout"
send 'rows 3\none\nalpha\ntwo\n'; sleep 0.2
flashes 1 "the flash follows its row"
xdotool key Down; sleep 0.2
flashes 1 "the highlight leaves it"
# A changed label in as many rows is still that row.
send 'rows 3\none\nALPHA\ntwo\n'; sleep 0.2
flashes 1 "a changed label"
# Other rows are another menu: the flash does not land on one of them.
send 'rows 2\nx\ny\n'; sleep 0.2
dark "another menu"
# With info, only the same info is the same row.
send 'rows 3\na\0info\037A\nb\0info\037B\nc\0info\037C\nflash 1\n'
send 'rows 3\nB2\0info\037B\na\0info\037A\nc\0info\037C\n'; sleep 0.2
flashes 0 "followed by info"
send 'rows 3\nB2\0info\037X\nb\0info\037Y\nc\0info\037Z\n'; sleep 0.2
dark "another menu, by info"
send 'flash 0\n'; sleep 0.2
flashes 0 "flash 0 before fading"
sleep 3
dark "faded out"
# A custom key does not flash the highlighted row; flash N does any row.
xdotool key alt+1; sleep 0.2
dark "kb-custom"
send 'flash 0\n'; sleep 0.2
flashes 0 "flash 0"
send 'flash 2\n'; sleep 0.2
flashes 2 "flash 2 ends flash 0"
send 'flash 9\n'; sleep 0.2
grep -q 'flash 9: there are 3 rows' "$W/err" || fail "flash 9 not reported"
# Closing while a row flashes.
stop

# Without -no-custom as well, and flash-duration 0 turns it off.
start -persist
xdotool key Return; sleep 0.2
flashes 0 "accept, custom input allowed"
stop
DURATION=0
start -persist
xdotool key Return; sleep 0.2
dark "flash-duration 0"
stop
echo "ok: flash"
