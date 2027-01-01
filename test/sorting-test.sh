#!/usr/bin/env bash
# End-to-end check of -sorting-method prefix in a virtual X server: rows that
# start with the typed text come first, then the other matches, each group in
# input order (case as matching has it: dmenu is case-sensitive unless -i). The order is read by
# walking the rows with Down through -on-selection-changed. Skipped (exit 77)
# without xvfb-run or xdotool.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_SORTING_TEST_INNER:-}" ]; then
  ROFI_SORTING_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- log"; cat "$W/log" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }
printf '#!/bin/sh\necho "$1" >>"%s"\n' "$W/log" >"$W/hook"
chmod +x "$W/hook"

# order FILTER ARGS...: the rows shown for FILTER, top to bottom.
order() {
  local filter=$1
  shift
  : >"$W/log"
  printf 'xterm\nterminator\nalacritty\nTerminal\nst-term\n' |
    XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu \
      -filter "$filter" -on-selection-changed "$W/hook {entry}" "$@" \
      >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  sleep 0.3
  for _ in 1 2 3 4; do xdotool key Down; sleep 0.1; done
  sleep 0.3
  kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; PID=
  # A Down past the last row moves nothing, so the log holds each row once.
  awk '!seen[$0]++' "$W/log" | tr '\n' ' '
}

got=$(order ter -i -sort -sorting-method prefix)
[ "$got" = "terminator Terminal xterm st-term " ] || fail "prefix, -i: got '$got'"
got=$(order ter -sort -sorting-method prefix)
[ "$got" = "terminator xterm st-term " ] || fail "prefix, case-sensitive: got '$got'"
# Without -sort the method does not apply: input order.
got=$(order ter -i -sorting-method prefix)
[ "$got" = "xterm terminator Terminal st-term " ] || fail "no -sort: got '$got'"
# levenshtein reorders by distance: the same rows, another order.
got=$(order ter -i -sort -sorting-method levenshtein)
[ "$got" != "terminator Terminal xterm st-term " ] || fail "levenshtein gave the prefix order"
echo "ok: sorting-method prefix"
