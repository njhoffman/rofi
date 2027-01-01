#!/usr/bin/env bash
# End-to-end check of -preview-cmd in a virtual X server. Each row's command
# sleeps, logs the row and prints a colored block (ANSI background): a red, b
# blue, c green. Moving on kills a command still running (it never logs),
# returning to a row shows its cached output without running it again, and
# without -preview-cmd the widget stays hidden. Skipped (exit 77) without
# xvfb-run, xdotool or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_PREVIEW_TEXT_TEST_INNER:-}" ]; then
  ROFI_PREVIEW_TEXT_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
: >"$W/log"

THEME="
* { background-color: #000000; }
window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 400px; height: 200px; border: 0; padding: 0; }
mainbox { children: [ inputbar, box-main ]; spacing: 0; padding: 0; }
box-main { orientation: horizontal; spacing: 0; children: [ listview, preview-text ]; }
listview { lines: 3; }
preview-text { expand: false; width: 250px; background-color: #ffffff; }
textbox-preview-text { font: \"Monospace 40\"; background-color: transparent; }"

# The preview of row {s}: wait, log it, then a colored block.
cat >"$W/preview.sh" <<'SH'
#!/bin/sh
sleep 0.6
echo "$1" >>"$2"
case $1 in a) c=41 ;; b) c=44 ;; *) c=42 ;; esac
printf '\033[%sm      \033[0m\n\033[%sm      \033[0m\n' "$c" "$c"
SH
chmod +x "$W/preview.sh"

name() {
  case $1 in
  *'205,0,0'* | *'#CD0000'*) echo red ;;
  *'0,0,238'* | *'#0000EE'*) echo blue ;;
  *'0,205,0'* | *'#00CD00'*) echo green ;;
  *'255,255,255'* | white) echo white ;;
  *'0,0,0'* | black | *'gray(0)'*) echo black ;;
  *) echo "other($1)" ;;
  esac
}
fail() {
  echo "FAIL: $CASE: $1"
  echo "--- log"; cat "$W/log"
  echo "--- stderr"; cat "$W/err"
  exit 1
}
# start ARGS...: open rofi with rows a b c and wait for its window.
start() {
  printf 'a\nb\nc\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -theme-str "$THEME" "$@" >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && return 0
    sleep 0.05
  done
  fail "no window"
}
close() {
  [ -n "$PID" ] && kill "$PID" 2>/dev/null && wait "$PID" 2>/dev/null
  PID=
  sleep 0.2
}
# at X Y COLOR: the pixel at X,Y becomes COLOR within 3 s.
at() {
  local c
  for _ in $(seq 15); do
    import -window root "$W/shot.png"
    c=$(name "$(convert "$W/shot.png" -format "%[pixel:p{$1,$2}]" info:)")
    [ "$c" = "$3" ] && return 0
    sleep 0.2
  done
  fail "at $1,$2 expected $3, got $c"
}
key() {
  xdotool key --window "$(xdotool search --onlyvisible --class rofi | head -1)" "$@"
}
logged() {
  [ "$(tr '\n' ' ' <"$W/log")" = "$1" ] || fail "log '$(tr '\n' ' ' <"$W/log")', expected '$1'"
}

CASE="first row"
start -preview-cmd "$W/preview.sh {s} '$W/log'"
at 300 100 red
logged "a "
CASE="moving on kills the running command"
key Down
sleep 0.3
key Down
at 300 100 green
sleep 0.8
logged "a c "
CASE="back to a row runs it"
key Up
at 300 100 blue
logged "a c b "
CASE="a cached row shows at once"
key Up
at 300 100 red
sleep 1
logged "a c b "
CASE="filtering to nothing hides the widget"
key z
at 300 100 black
close

CASE="-preview-markup"
start -preview-markup -preview-delay 0 \
  -preview-cmd 'printf "<span background=\"#0000ee\">      </span>"'
at 300 60 blue
close

# The filter ({q}): red while empty, green once something is typed; red
# first, then green lines, to scroll.
cat >"$W/query.sh" <<'SH'
#!/bin/sh
if [ -z "$1" ]; then c=41; else c=42; fi
printf '\033[%sm      \033[0m\n' "$c"
for _ in 1 2 3 4 5 6; do printf '\033[42m      \033[0m\n'; done
SH
chmod +x "$W/query.sh"
CASE="{q} empty"
start -preview-cmd "$W/query.sh {q}"
at 300 60 red
CASE="the wheel scrolls the output"
xdotool mousemove 300 100 click 5
at 300 60 green
CASE="scrolled back"
xdotool mousemove 300 100 click 4
at 300 60 red
CASE="{q} typed"
key b
at 300 60 green
close

CASE="no -preview-cmd: hidden"
start
sleep 1
at 300 100 black
close
echo "ok: preview text"
