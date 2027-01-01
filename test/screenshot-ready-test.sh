#!/usr/bin/env bash
# End-to-end check of -take-screenshot-quit ready in a virtual X server: the
# screenshot waits until the url() background image has loaded (a picture
# large enough to take a while), and ready:MS gives up after MS, warning and
# shooting anyway. Skipped (exit 77) without xvfb-run or ImageMagick.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_SHOT_TEST_INNER:-}" ]; then
  ROFI_SHOT_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
mkdir "$W/config"
fail() { echo "FAIL: $*"; echo "--- stderr"; cat "$W/err"; exit 1; }
# Noise compresses badly, so the picture takes a while to decode.
convert -size 3000x3000 xc:'#ff0000' -attenuate 0.05 +noise Uniform "$W/big.png"

# shoot MODE: run rofi with the picture as its background (green behind it)
# and -take-screenshot-quit MODE.
shoot() {
  rm -f "$W/out.png"
  printf 'a\nb\n' | ROFI_PNG_OUTPUT="$W/out.png" XDG_CONFIG_HOME="$W/config" \
    timeout 30 "$ROFI" -no-config -pid "$W/pid" -dmenu -take-screenshot-quit "$1" -theme-str "
window { width: 300px; height: 200px; border: 0; padding: 0;
  background-color: #00ff00; background-image: url(\"$W/big.png\", cover); }
mainbox { enabled: false; }" >/dev/null 2>"$W/err"
  [ -s "$W/out.png" ] || fail "$1: no screenshot"
}
red_at_center() {
  local r g
  read -r r g < <(convert "$W/out.png" -format \
    "%[fx:int(255*p{150,100}.r)] %[fx:int(255*p{150,100}.g)]" info:)
  [ "$r" -gt 180 ] && [ "$g" -lt 80 ]
}

shoot ready
red_at_center || fail "ready: the picture is missing from the screenshot"
grep -q "still loading" "$W/err" && fail "ready: timed out"
shoot ready:10000
red_at_center || fail "ready:10000: the picture is missing from the screenshot"
# ready:0 gives up at the first check (ready needs two), warns, and shoots.
shoot ready:0
grep -q "still loading after 0 ms" "$W/err" || fail "ready:0: no timeout warning"

# A preview command: the shot waits for its output (a red block, after a
# second) and is not taken with an empty pane.
cat >"$W/preview.sh" <<'SH'
#!/bin/sh
sleep 1
printf '\033[41m          \033[0m\n\033[41m          \033[0m\n'
SH
chmod +x "$W/preview.sh"
rm -f "$W/out.png"
printf 'a\nb\n' | ROFI_PNG_OUTPUT="$W/out.png" XDG_CONFIG_HOME="$W/config" \
  timeout 30 "$ROFI" -no-config -pid "$W/pid" -dmenu -take-screenshot-quit ready \
  -preview-cmd "$W/preview.sh {s}" -theme-str "
window { width: 300px; height: 200px; border: 0; padding: 0; }
mainbox { orientation: horizontal; children: [ listview, preview-text ];
  padding: 0; }
preview-text { expand: false; width: 150px; background-color: #ffffff;
  padding: 0; }
textbox-preview-text { font: \"Monospace 30\"; background-color: transparent; }" \
  >/dev/null 2>"$W/err"
[ -s "$W/out.png" ] || fail "preview: no screenshot"
read -r r g < <(convert "$W/out.png" -format \
  "%[fx:int(255*p{200,20}.r)] %[fx:int(255*p{200,20}.g)]" info:)
[ "$r" -gt 150 ] && [ "$g" -lt 80 ] ||
  fail "preview: the command's output is missing from the screenshot ($r $g)"
grep -q "still loading" "$W/err" && fail "preview: timed out"
echo "ok: screenshot ready"
