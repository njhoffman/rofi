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
. "$(dirname "$0")/x11-retry.sh"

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
# Wait for rofi to end by itself; its exit code is in $status.
closed() {
  for _ in $(seq 100); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
  kill -0 "$PID" 2>/dev/null && fail "the menu did not close"
  wait "$PID"; status=$?
  PID=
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
wait_lines 5 # another menu's rows: the first one
send 'select 1\n'; wait_lines 6
xdotool key Return; wait_lines 7
# A theme change, then an invalid one: reported, and the menu keeps working.
send 'theme window { background-color: #204020; } textbox-x { content: "a \\"b\\""; }\n'
send 'theme broken {\n'
send 'select 0\n'; wait_lines 8
grep -q 'theme: failed to parse' "$W/err" || fail "invalid theme not reported"
send 'close\n'
wait "$PID"; status=$?

expected=$(printf '%s\n' 'select	0 alpha' 'select	2 gamma' 'accept	2 gamma' \
  'kb-custom-1	2 gamma' 'select	0 new-a' 'select	1 new-b' 'accept	1 new-b' 'select	0 new-a')
[ "$(cat "$W/out")" = "$expected" ] || fail "unexpected events"
[ "$status" -eq 1 ] || fail "close should exit 1, got $status"
[ ! -e "$W/sock" ] || fail "socket not removed"

# rows keeps the highlight on the same row: by info, else by text, else by
# position; a select event only when the highlighted row moved or changed.
: >"$W/out"
printf 'one\0info\037A\ntwo\0info\037B\nthree\0info\037C\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist-events select -control-socket "$W/sock" \
    -format 'i s' >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket (rows follow)"
wait_lines 1
send 'select 1\n'; wait_lines 2
send 'rows 3\nthree\0info\037C\none\0info\037A\ntwo\0info\037B\n'; wait_lines 3
# The same rows again: nothing to report.
send 'rows 3\nthree\0info\037C\none\0info\037A\ntwo\0info\037B\n'
send 'rows 3\nthree\0info\037C\none\0info\037A\nTWO\0info\037B\n'; wait_lines 4
send 'rows 3\nTWO\0info\037B\nx\ny\n'; wait_lines 5
send 'rows 2\ny\nTWO\n'; wait_lines 6
# The highlighted row is gone, another stays (y): the same menu, by position.
send 'rows 3\ny\nberry\ncherry\0info\037C\n'; wait_lines 7
# The filter keeps the highlight's position in the list: cherry.
xdotool type rr; wait_lines 8
# Under a filter: the row with the same info is filtered out, the one with
# the same text is shown (its info changed, so it is reported).
send 'rows 3\napple\0info\037C\nberry\ncherry\n'; wait_lines 9
send 'close\n'
wait "$PID"
PID=
expected=$(printf '%s\n' 'select	0 one' 'select	1 two' 'select	2 two' \
  'select	2 TWO' 'select	0 TWO' 'select	1 TWO' 'select	1 berry' \
  'select	2 cherry' 'select	2 cherry')
[ "$(cat "$W/out")" = "$expected" ] || fail "rows follow: unexpected events"

# keys rebinds on the open menu: a named binding takes its key from another
# (Tab from kb-row-tab); keys with no assignments restores the startup keys;
# a bad spec is reported and changes nothing.
: >"$W/out"
printf 'alpha\nbeta\ngamma\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist -persist-events select -control-socket "$W/sock" \
    -kb-custom-1 Alt+1 -format 'i s' >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket (keys)"
wait_lines 1
send 'keys kb-custom-1=q kb-custom-2=Tab\n'
send 'keys kb-nope=x\n'
xdotool key q; wait_lines 2
xdotool key Tab; wait_lines 3
send 'keys\n'
xdotool key Tab; wait_lines 4
xdotool key alt+1; wait_lines 5
send 'close\n'
wait "$PID"
PID=
expected=$(printf '%s\n' 'select	0 alpha' 'kb-custom-1	0 alpha' \
  'kb-custom-2	0 alpha' 'select	1 beta' 'kb-custom-1	1 beta')
[ "$(cat "$W/out")" = "$expected" ] || fail "keys: unexpected events"
grep -q "keys: unknown binding: 'kb-nope'" "$W/err" || fail "keys: bad spec not reported"

# -persist closes (exit 1, socket removed) when stdout's reader goes away,
# with no key pressed; a file as stdout has no reader to lose.
mkfifo "$W/fifo"
cat "$W/fifo" >/dev/null &
READER=$!
printf 'a\nb\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -persist -control-socket "$W/sock" >"$W/fifo" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket (reader)"
kill -KILL "$READER"; wait "$READER" 2>/dev/null
for _ in $(seq 60); do kill -0 "$PID" 2>/dev/null || break; sleep 0.05; done
kill -0 "$PID" 2>/dev/null && fail "still open after its reader was killed"
wait "$PID"; status=$?
PID=
[ "$status" -eq 1 ] || fail "reader gone: exit $status, expected 1"
[ ! -e "$W/sock" ] || fail "reader gone: socket left behind"
printf 'a\nb\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -persist -control-socket "$W/sock" >"$W/file" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
sleep 1
kill -0 "$PID" 2>/dev/null || fail "stdout to a file: closed by itself"
send 'close\n'
wait "$PID"
PID=

# The socket goes on every way out: a signal (TERM keeps its 143 status,
# INT and HUP too), and a stale socket left by a killed rofi is replaced.
for sig in TERM INT HUP; do
  printf 'a\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
    -dmenu -persist -control-socket "$W/sock" >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
  [ -S "$W/sock" ] || fail "no control socket ($sig)"
  kill -"$sig" "$PID"
  wait "$PID"; status=$?
  PID=
  [ ! -e "$W/sock" ] || fail "SIG$sig: socket left behind"
  [ "$sig" != TERM ] || [ "$status" -eq 143 ] || fail "SIGTERM: status $status"
done
printf 'a\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -persist -control-socket "$W/sock" >/dev/null 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
kill -KILL "$PID"; wait "$PID" 2>/dev/null; PID=
[ -S "$W/sock" ] || fail "SIGKILL: expected a stale socket"
printf 'a\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -persist -control-socket "$W/sock" >/dev/null 2>"$W/err" &
PID=$!
for _ in $(seq 100); do
  # Refused while the stale socket is still there.
  printf 'close\n' | socat - UNIX-CONNECT:"$W/sock" 2>/dev/null && break
  sleep 0.05
done
wait "$PID"; status=$?
PID=
[ "$status" -eq 1 ] || fail "stale socket not replaced (status $status)"
[ ! -e "$W/sock" ] || fail "socket left after close on a replaced socket"

# -persist-events input: the typed text, once typing pauses (one line for a
# word typed at once); with -no-filter the rows a script sends for it stay
# shown though they do not match it. Nothing typed at the start is no event.
: >"$W/out"
printf 'x\n' | XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" \
  -dmenu -persist -persist-events input,select -no-filter \
  -control-socket "$W/sock" >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
[ -S "$W/sock" ] || fail "no control socket (input)"
wait_lines 1 # select 0 x
for _ in $(seq 100); do
  xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
  sleep 0.05
done
xdotool type --delay 10 '2+2'; wait_lines 2
send 'rows 1\n4\n'; wait_lines 3
xdotool key Return; wait_lines 4
xdotool key BackSpace BackSpace BackSpace; wait_lines 5
sleep 0.3
send 'close\n'
wait "$PID"
PID=
expected=$(printf '%s\n' 'select	x' 'input	2+2' 'select	4' 'accept	4' 'input	')
[ "$(cat "$W/out")" = "$expected" ] || fail "input events: unexpected events"
# -no-filter also leaves -dump's rows alone.
[ "$(printf 'a\nb\n' | "$ROFI" -pid "$W/pid" -dmenu -dump -filter a -no-filter | tr '\n' ' ')" = 'a b ' ] ||
  fail "-dump -no-filter"

# A newline in a row (another -sep) does not end its event.
: >"$W/out"
printf 'one\nkb-custom-3\t0|two' | XDG_CONFIG_HOME="$W/config" "$ROFI" \
  -no-config -pid "$W/pid" -dmenu -persist -persist-events select -sep '|' \
  -control-socket "$W/sock" -format s >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
wait_lines 1
sleep 0.3
xdotool key Return; wait_lines 2
send 'close\n'
wait "$PID"
PID=
expected=$(printf '%s\n' 'select	one kb-custom-3	0' 'accept	one kb-custom-3	0')
[ "$(cat "$W/out")" = "$expected" ] || fail "newline in a row: unexpected events"

# Rows still coming in on stdin after `rows` are dropped, and their writer
# is not stopped.
: >"$W/out"
{ printf 'a\n'; for _ in $(seq 60); do [ -e "$W/go" ] && break; sleep 0.1; done
  seq 1 30000 && touch "$W/written"; } |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -persist -control-socket "$W/sock" -format 'i s' >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
sleep 0.5
send 'rows 1\nnew\n'
touch "$W/go"
for _ in $(seq 100); do [ -e "$W/written" ] && break; sleep 0.05; done
[ -e "$W/written" ] || fail "rows: the writer of stdin is stuck"
sleep 0.6
xdotool key Up Return; wait_lines 1
send 'close\n'
wait "$PID"
PID=
[ "$(cat "$W/out")" = 'accept	0 new' ] || fail "stdin after rows: unexpected events"

# Escape does not close an -only-match menu; `close` and a reader that went
# away do.
: >"$W/out"
printf 'a\nb\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -only-match -persist-events select -control-socket "$W/sock" \
    -format 'i s' >"$W/out" 2>"$W/err" &
PID=$!
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
wait_lines 1
xdotool key Escape; sleep 0.5
kill -0 "$PID" 2>/dev/null || fail "only-match: Escape closed the menu"
send 'close\n'
closed
[ "$status" -eq 1 ] || fail "only-match: close should exit 1, got $status"

[ -p "$W/fifo" ] || mkfifo "$W/fifo"
printf 'a\nb\n' |
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
    -only-match -persist -control-socket "$W/sock" >"$W/fifo" 2>"$W/err" &
PID=$!
exec 8<"$W/fifo"
for _ in $(seq 100); do [ -S "$W/sock" ] && break; sleep 0.05; done
sleep 0.5
exec 8<&-
closed
echo "ok: persist, events and control socket"
