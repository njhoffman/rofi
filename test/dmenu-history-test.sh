#!/usr/bin/env bash
# End-to-end check of dmenu -history in a virtual X server: a picked row comes
# first next time (with an empty filter and while filtering), a row with an
# info option keeps its history under a new label, custom input is not
# recorded, and an invalid name is refused. Skipped (exit 77) without
# xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_HISTORY_TEST_INNER:-}" ]; then
  ROFI_HISTORY_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config" "$W/cache"
HIST="$W/cache/rofi-dmenu-history-t"
fail() { echo "FAIL: $*"; echo "--- stdout"; cat "$W/out"; echo "--- stderr"; cat "$W/err"; exit 1; }

# pick INPUT KEYS... : run rofi -dmenu -history t on INPUT, wait for its
# window, send the keys (xdotool key, or "type:TEXT"), wait for it to exit.
pick() {
  local input=$1
  shift
  printf '%b' "$input" | XDG_CONFIG_HOME="$W/config" XDG_CACHE_HOME="$W/cache" \
    "$ROFI" -no-config -pid "$W/pid" -dmenu -history t ${EXTRA:-} >"$W/out" 2>"$W/err" &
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

pick 'alpha\nbeta\ngamma\n' Down Down Return
[ "$(cat "$W/out")" = gamma ] || fail "first pick"
grep -q ' gamma$' "$HIST" || fail "gamma not in the history file"
# Picked before: first with an empty filter, and among the matches of "a".
pick 'alpha\nbeta\ngamma\n' Return
[ "$(cat "$W/out")" = gamma ] || fail "picked row not first"
pick 'alpha\nbeta\ngamma\n' type:a Return
[ "$(cat "$W/out")" = gamma ] || fail "picked row not first among matches"
# Rows never picked keep their input order after it: gamma, beta, alpha.
pick 'beta\nalpha\ngamma\n' Down Return
[ "$(cat "$W/out")" = beta ] || fail "unpicked rows reordered"

# With -sort, the history orders rows that match equally well (xa1 and xa2
# are both one edit from "xa"), not over a better match (xa).
pick 'xa1\nxa2\n' Down Return
[ "$(cat "$W/out")" = xa2 ] || fail "xa2 pick"
EXTRA=-sort pick 'xa1\nxa2\n' type:xa Return
[ "$(cat "$W/out")" = xa2 ] || fail "-sort: history does not break the tie"
EXTRA=-sort pick 'xa1\nxa2\nxa\n' type:xa Return
[ "$(cat "$W/out")" = xa ] || fail "-sort: history beat a better match"

# The info option is the key: a new label keeps the history.
pick 'one\0info\037K1\ntwo\0info\037K2\n' Down Return
[ "$(cat "$W/out")" = two ] || fail "info pick"
pick 'uno\0info\037K1\ndos\0info\037K2\n' Return
[ "$(cat "$W/out")" = dos ] || fail "relabelled row lost its history"

# Custom input is not recorded.
pick 'alpha\n' type:zzz Return
[ "$(cat "$W/out")" = zzz ] || fail "custom input"
grep -q 'zzz' "$HIST" && fail "custom input recorded"

# An invalid name is refused with a warning; the menu still works.
printf 'a\n' | XDG_CONFIG_HOME="$W/config" XDG_CACHE_HOME="$W/cache" \
  timeout 10 "$ROFI" -no-config -pid "$W/pid" -dmenu -history ../x -dump >/dev/null 2>"$W/err"
grep -q "Invalid -history name" "$W/err" || fail "invalid name not refused"
echo "ok: dmenu history"
