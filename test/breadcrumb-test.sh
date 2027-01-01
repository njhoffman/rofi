#!/usr/bin/env bash
# End-to-end check of the breadcrumb widget in a virtual X server: -breadcrumb
# and the socket breadcrumb command show and hide it, and a crumb click runs
# the breadcrumb's action with the crumb's index in -format v (dmenu) and
# ROFI_VALUE (script modes, set by \0breadcrumb). Skipped (exit 77) without
# xvfb-run, xdotool, socat or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool socat import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_BREADCRUMB_TEST_INNER:-}" ]; then
  ROFI_BREADCRUMB_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }

# A red breadcrumb on top. Crumbs are ten characters (about 100px), with a
# one space separator: x 40 hits crumb 0, x 160 crumb 1, x 280 crumb 2.
THEME='window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 400px; border: 0; padding: 0; }
mainbox { padding: 0; spacing: 0; children: [ breadcrumb, listview ]; }
breadcrumb { background-color: #ff0000; padding: 0; action: "kb-custom-1"; }
breadcrumb-box { spacing: 0; }
crumb-separator { content: " "; }
listview { lines: 2; }'

shown() {
  sleep 0.4
  import -window root "$W/shot.png"
  case $(convert "$W/shot.png" -format '%[pixel:p{2,2}]' info:) in
  *red* | *'255,0,0'*) return 0 ;;
  esac
  return 1
}
wait_window() {
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.5
}
send() { printf '%s\n' "$1" | socat - UNIX-CONNECT:"$W/sock" || fail "socat: $1"; }

printf 'alpha\nbeta\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" -breadcrumb 'MusicMusic/GenreGenre/JazzJazzJa' \
    -control-socket "$W/sock" -kb-custom-1 Alt+1 -format 'v|i' \
    >"$W/out" 2>"$W/err" &
PID=$!
wait_window
shown || fail "-breadcrumb: not shown"
send 'breadcrumb'
shown && fail "empty breadcrumb command: still shown"
send 'breadcrumb MusicMusic/GenreGenre/JazzJazzJa'
shown || fail "breadcrumb command: not shown"
xdotool mousemove 160 8 click 1
wait "$PID"
code=$?
PID=
[ "$code" -eq 10 ] || fail "crumb click: expected exit 10, got $code"
[ "$(cat "$W/out")" = "1|0" ] || fail "crumb click: got '$(cat "$W/out")'"

# -breadcrumb-delim for names with a /.
printf 'alpha\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" -breadcrumb 'AC/DCAC/DC>AlbumsAlbu>LiveLiveLi' -breadcrumb-delim '>' \
    -kb-custom-1 Alt+1 -format 'v' >"$W/out" 2>"$W/err" &
PID=$!
wait_window
xdotool mousemove 280 8 click 1
wait "$PID"
PID=
[ "$(cat "$W/out")" = "2" ] || fail "delim: got '$(cat "$W/out")'"

# Script mode: \0breadcrumb sets the path, ROFI_VALUE gets the index.
cat >"$W/script" <<'SCRIPT'
#!/bin/sh
if [ "$ROFI_RETV" -ge 10 ]; then
  echo "$ROFI_RETV ${ROFI_VALUE-none}" >"$(dirname "$0")/picked"
  exit 0
fi
printf '\0use-hot-keys\037true\n'
printf '\0breadcrumb\037MusicMusic\037GenreGenre\037JazzJazzJa\n'
echo alpha
SCRIPT
chmod +x "$W/script"
XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -theme-str "$THEME" -kb-custom-1 Alt+1 -modes "s:$W/script" -show s \
  >/dev/null 2>"$W/err" &
PID=$!
wait_window
shown || fail "script: breadcrumb not shown"
xdotool mousemove 40 8 click 1
timeout 5 tail --pid="$PID" -f /dev/null || fail "script: rofi still open"
PID=
[ "$(cat "$W/picked" 2>/dev/null)" = "10 0" ] ||
  fail "script: got '$(cat "$W/picked" 2>/dev/null)'"

# Another path and other rows while the pointer is on a crumb, as a menu that
# was just clicked through gets (a use after free once: run with ASan).
printf 'alpha\nbeta\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" -theme-str 'mainbox { children: [ breadcrumb, listview, preview, details ]; }' \
    -breadcrumb 'MusicMusic/GenreGenre/JazzJazzJa' -persist \
    -control-socket "$W/sock" -kb-custom-1 Alt+1 -format 'v|i' \
    >"$W/out" 2>"$W/err" &
PID=$!
wait_window
xdotool mousemove 150 8 mousemove 160 8 click 1
sleep 0.4
printf 'breadcrumb MusicMusic\nrows 1\nx\n' | socat - UNIX-CONNECT:"$W/sock" ||
  fail "socat"
sleep 0.3
xdotool mousemove 164 9
sleep 0.2
send 'breadcrumb'
send 'close'
for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
wait "$PID"
code=$?
PID=
[ "$code" -eq 1 ] || fail "breadcrumb under the pointer: exit $code"
[ "$(cat "$W/out")" = 'kb-custom-1	1|0' ] ||
  fail "breadcrumb under the pointer: got '$(cat "$W/out")'"
echo "ok: breadcrumb"
