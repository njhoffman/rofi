# Sourced by the tests that drive a real rofi in Xvfb. On a busy machine the
# X server now and then refuses a connection, and a screenshot is cut short:
# neither says anything about rofi, so both are tried again here, for a few
# seconds at most. Anything else fails as it did. Tested in
# test/x11-retry-test.sh.

# xdotool, again while it cannot open the display: nothing was sent then, so
# no key is pressed twice. Its other failures (no window found) pass through.
xdotool() {
  local err rc try
  for try in 1 2 3 4 5 6 7 8 9 10; do
    { err=$(command xdotool "$@" 2>&1 >&3 3>&-); rc=$?; } 3>&1
    case $err in
    *"Can't open display"* | *'Failed creating new xdo'*) sleep 0.3 ;;
    *) break ;;
    esac
  done
  [ -z "$err" ] || printf '%s\n' "$err" >&2
  return "$rc"
}

# import ... FILE, again until FILE is a whole image.
import() {
  local try
  for try in 1 2 3 4 5; do
    timeout 10 import "$@" && convert "${!#}" null: 2>/dev/null && return 0
    sleep 0.3
  done
  echo "import: no whole screenshot after $try tries" >&2
  return 1
}
