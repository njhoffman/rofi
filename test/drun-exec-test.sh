#!/usr/bin/env bash
# End-to-end check of drun's Exec field codes in a virtual X server: a desktop
# entry whose Exec runs a script that writes its arguments, launched with
# -filter and -auto-select, with GIO launching off (gio-launch: false), so
# rofi expands the field codes itself. %i gives "--icon" and the Icon key as
# two arguments, %c the name, %% a percent sign. Skipped (exit 77) without
# xvfb-run.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
command -v xvfb-run >/dev/null || { echo "skip: xvfb-run not found"; exit 77; }
"$ROFI" -help 2>/dev/null | grep -q 'drun' || { echo "skip: built without drun"; exit 77; }

if [ -z "${ROFI_DRUN_TEST_INNER:-}" ]; then
  ROFI_DRUN_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/config" "$W/cache" "$W/data/applications" "$W/none"
fail() { echo "FAIL: $*"; echo "--- args"; cat "$W/args" 2>/dev/null; echo "--- stderr"; cat "$W/err"; exit 1; }

cat >"$W/args.sh" <<SH
#!/bin/sh
printf '%s\n' "\$@" >"$W/args.tmp" && mv "$W/args.tmp" "$W/args"
SH
chmod +x "$W/args.sh"
printf 'configuration { drun { gio-launch: false; } }\n' >"$W/config.rasi"

# launch NAME ICON-LINE: write the entry, run drun on it, wait for the args.
launch() {
  rm -f "$W/args"
  {
    echo '[Desktop Entry]'
    echo 'Type=Application'
    echo "Name=$1"
    [ -n "$2" ] && echo "$2"
    echo "Exec=$W/args.sh %i %c 100%%"
  } >"$W/data/applications/rofitest.desktop"
  # -auto-select needs a second entry, filtered out.
  printf '[Desktop Entry]\nType=Application\nName=Other\nExec=/bin/true\n' \
    >"$W/data/applications/other.desktop"
  XDG_CONFIG_HOME="$W/config" XDG_CACHE_HOME="$W/cache" \
    XDG_DATA_HOME="$W/data" XDG_DATA_DIRS="$W/none" \
    timeout 20 "$ROFI" -config "$W/config.rasi" -pid "$W/pid" -show drun \
    -filter "$1" -auto-select >/dev/null 2>"$W/err"
  for _ in $(seq 100); do [ -s "$W/args" ] && return 0; sleep 0.05; done
  fail "$1: not launched"
}

launch RofiExecTest 'Icon=my icon'
expected=$(printf '%s\n' --icon 'my icon' RofiExecTest '100%')
[ "$(cat "$W/args")" = "$expected" ] || fail "%i with an Icon key"

# Without an Icon key %i gives nothing.
launch RofiExecTestTwo ''
expected=$(printf '%s\n' RofiExecTestTwo '100%')
[ "$(cat "$W/args")" = "$expected" ] || fail "%i without an Icon key"
echo "ok: drun exec field codes"
