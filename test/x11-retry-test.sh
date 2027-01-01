#!/usr/bin/env bash
# test/x11-retry.sh with stand-ins for xdotool, import and convert that fail
# the first times: a refused display and a screenshot cut short are tried
# again, other failures are not, and it gives up in the end.
set -u
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
mkdir "$W/bin"
cat >"$W/bin/xdotool" <<'SH'
#!/bin/sh
echo "$*" >>"$W/calls"
if [ "$1" = search ]; then exit 1; fi
if [ "$(wc -l <"$W/calls")" -le "$REFUSED" ]; then
  echo "Error: Can't open display: (null)" >&2
  echo "Failed creating new xdo instance" >&2
  exit 1
fi
echo "did $*"
SH
cat >"$W/bin/import" <<'SH'
#!/bin/sh
echo import >>"$W/calls"
[ "$(wc -l <"$W/calls")" -gt "$REFUSED" ] && echo whole >"$3" || echo cut >"$3"
SH
cat >"$W/bin/convert" <<'SH'
#!/bin/sh
grep -q whole "$1"
SH
printf '#!/bin/sh\n' >"$W/bin/sleep"
chmod +x "$W/bin/"*
export W PATH="$W/bin:$PATH" REFUSED=2
. "$(dirname "$0")/x11-retry.sh"
calls() { wc -l <"$W/calls"; }

: >"$W/calls"
[ "$(xdotool key a 2>"$W/err")" = 'did key a' ] || fail "xdotool: no output after the retries"
[ "$(calls)" = 3 ] || fail "xdotool: $(calls) calls, expected 3"
[ ! -s "$W/err" ] || fail "xdotool: reports an error it got over"
: >"$W/calls"
xdotool search x && fail "xdotool: a failed search succeeds"
[ "$(calls)" = 1 ] || fail "xdotool: a failed search is tried again"
: >"$W/calls"
import -window root "$W/shot" || fail "import: no screenshot after the retries"
[ "$(calls)" = 3 ] || fail "import: $(calls) calls, expected 3"

REFUSED=99
: >"$W/calls"
xdotool key a 2>"$W/err" && fail "xdotool: succeeds with no display"
grep -q "Can't open display" "$W/err" || fail "xdotool: the error is lost"
import -window root "$W/shot" 2>/dev/null && fail "import: succeeds without an image"

# Every test in Xvfb uses it.
for t in "$(dirname "$0")"/*-test.sh; do
  grep -q 'exec xvfb-run' "$t" || continue
  grep -q '^\. .*/x11-retry\.sh"$' "$t" || fail "$(basename "$t") does not source x11-retry.sh"
done
echo "ok: x11 retry"
