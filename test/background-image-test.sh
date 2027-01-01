#!/usr/bin/env bash
# End-to-end check of url() background placement in a virtual X server: a
# portrait image, red on top and blue below, in a 300x100 window. cover fills
# the window (cropping), contain fits inside it, and the position picks the
# part shown or where the image sits. Skipped (exit 77) without xvfb-run,
# xdotool or ImageMagick's import/convert.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
for tool in xvfb-run xdotool import convert; do
  command -v "$tool" >/dev/null || { echo "skip: $tool not found"; exit 77; }
done

if [ -z "${ROFI_BGIMAGE_TEST_INNER:-}" ]; then
  ROFI_BGIMAGE_TEST_INNER=1 exec xvfb-run -a -s "-noreset -screen 0 1024x768x24" "$0" "$@"
fi
. "$(dirname "$0")/x11-retry.sh"

W=$(mktemp -d)
PID=
trap '[ -n "$PID" ] && kill "$PID" 2>/dev/null; rm -rf "$W"' EXIT
mkdir "$W/config"
convert -size 100x100 xc:'#ff0000' -size 100x100 xc:'#0000ff' -append "$W/img.png"

name() {
  case $1 in
  *'255,0,0'* | *red*) echo red ;;
  *'0,0,255'* | *blue*) echo blue ;;
  *'0,255,0'* | *lime*) echo green ;;
  *) echo "other($1)" ;;
  esac
}
# close: close the rofi of the last show.
close() {
  if [ -n "$PID" ]; then
    kill "$PID"
    wait "$PID" 2>/dev/null
    PID=
    sleep 0.2
  fi
}
# show URL-ARGS: run rofi with the image as the window background (green
# behind it), leave it open and keep a screenshot.
show() {
  close
  XDG_CONFIG_HOME="$W/config" "$ROFI" -no-config -pid "$W/pid" -dmenu -theme-str "
window { location: north west; anchor: north west; x-offset: 0; y-offset: 0;
  width: 300px; height: 100px; border: 0; padding: 0;
  background-color: #00ff00; background-image: url(\"$W/img.png\"$1); }
mainbox { enabled: false; }" </dev/null >/dev/null 2>"$W/err" &
  PID=$!
  for _ in $(seq 100); do
    xdotool search --onlyvisible --class rofi >/dev/null 2>&1 && break
    sleep 0.05
  done
  # Wait until the window has drawn (the middle is no longer the black root).
  for _ in $(seq 30); do
    sleep 0.2
    import -window root "$W/shot.png"
    case $(convert "$W/shot.png" -format '%[pixel:p{150,50}]' info:) in
    *'gray(0)'* | *'0,0,0'* | black) ;;
    *) break ;;
    esac
  done
  # Let a cover image load at its final size.
  sleep 0.5
  import -window root "$W/shot.png"
}
# at X Y COLOR: the pixel at X,Y is COLOR; the window is still open, so
# under load retake the screenshot for a while (images load in threads).
at() {
  local c
  for _ in $(seq 15); do
    c=$(name "$(convert "$W/shot.png" -format "%[pixel:p{$1,$2}]" info:)")
    [ "$c" = "$3" ] && return 0
    sleep 0.2
    import -window root "$W/shot.png"
  done
  echo "FAIL: $CASE: at $1,$2 expected $3, got $c"
  echo "--- stderr"
  cat "$W/err"
  exit 1
}

# Unscaled, from the top left, tiled: red on top of the first 100px column,
# repeated to the right.
CASE="url()"; show ""
at 10 10 red; at 150 10 red; at 250 90 red
# cover, centered: scaled to 300x600, the middle (rows 250-350) shows: the
# red-blue edge runs across the middle.
CASE="cover"; show ", cover"
at 10 20 red; at 290 20 red; at 10 80 blue; at 290 80 blue
CASE="cover, top"; show ", cover, top"
at 150 10 red; at 150 90 red
CASE="cover, bottom"; show ", cover, bottom"
at 150 10 blue; at 150 90 blue
# contain, centered: 50x100 in the middle (x 125-175), no tiling: the
# background color on both sides.
CASE="contain"; show ", contain"
at 150 20 red; at 150 80 blue; at 20 50 green; at 280 50 green
CASE="contain, right"; show ", contain, right"
at 275 20 red; at 275 80 blue; at 150 50 green; at 20 50 green
CASE="contain, left"; show ", contain, left"
at 25 20 red; at 150 50 green
# A position on an old scale keeps tiling: none, bottom shows the image's
# bottom (blue) at the window top and shifts the tiles.
CASE="none, bottom left"; show ", none, bottom left"
at 10 10 blue; at 10 90 blue; at 250 10 blue
close
echo "ok: background image"
