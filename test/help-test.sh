#!/usr/bin/env bash
# The fork's `rofi help [TOPIC]` pages follow help-format v1: line 1
# `rofi TOPIC - summary` (at most 70 characters, no final period), the
# sections in order, two-column tables aligned, 2 to 5 examples starting with
# rofi, each with its explanation at indent 6. -h, --help and `help help` are
# the `rofi help` page; an unknown topic is an error. Colors follow
# CLICOLOR_FORCE and NO_COLOR, the width FZF_PREVIEW_COLUMNS and COLUMNS.
# Each page is timed (a warning above 300 ms, a failure above 2 s), and it
# needs no display and writes nothing.
set -u
ROFI=${1:?usage: $0 path/to/rofi}
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; exit 1; }
warned=0

# Run rofi in a clean environment: no display, an empty home.
mkdir -p "$W/home"
r() {
  env -u DISPLAY -u WAYLAND_DISPLAY -u FZF_PREVIEW_COLUMNS -u CLICOLOR_FORCE \
    HOME="$W/home" XDG_CONFIG_HOME="$W/home/.config" \
    XDG_CACHE_HOME="$W/home/.cache" XDG_DATA_HOME="$W/home/.local/share" \
    XDG_RUNTIME_DIR="$W/home" NO_COLOR=1 COLUMNS=80 "$@"
}

# Time a command in ms; warn above 300, fail above 2000.
timed() {
  local start end ms
  start=$(date +%s%N)
  "$@" >/dev/null 2>&1
  end=$(date +%s%N)
  ms=$(((end - start) / 1000000))
  if [ "$ms" -gt 2000 ]; then
    fail "${*: -2} took ${ms} ms (limit 2000)"
  elif [ "$ms" -gt 300 ]; then
    echo "warning: ${*: -2} took ${ms} ms (over 300)"
    warned=1
  fi
}

# Check one page's layout. $1: the page file, $2: the expected name.
check_page() {
  local f=$1 name=$2 line1 summary
  line1=$(head -n1 "$f")
  case $line1 in
  "$name - "*) ;;
  *) fail "$name: line 1 is '$line1'" ;;
  esac
  summary=${line1#"$name - "}
  [ "${#summary}" -le 70 ] || fail "$name: summary over 70 characters"
  case $summary in *.) fail "$name: summary ends in a period" ;; esac
  # Sections in help-format v1 order, Usage first, Description and Examples.
  local order="Usage Description Commands Arguments Switches Environment Files Examples See also"
  local headings
  headings=$(grep -E '^[A-Z][A-Za-z ]*:$' "$f" | tr -d ':' | tr '\n' '|')
  awk -v order="$order" -v h="$headings" -v name="$name" 'BEGIN {
    n = split(order, o, " "); o[n - 1] = "See also"; n--
    m = split(h, hs, "|"); m--
    pos = 0
    for (i = 1; i <= m; i++) {
      found = 0
      for (j = pos + 1; j <= n; j++) if (o[j] == hs[i]) { pos = j; found = 1; break }
      if (!found) { print "FAIL: " name ": section " hs[i] " out of order"; exit 1 }
    }
  }' || exit 1
  for s in Usage Description Examples; do
    grep -qx "$s:" "$f" || fail "$name: no $s section"
  done
  # A blank line before each heading; bodies indented 2.
  awk -v name="$name" 'NR == 1 { next }
    /^[A-Z][A-Za-z ]*:$/ { if (prev != "") { print "FAIL: " name ": no blank line before " $0; exit 1 } }
    /^[^ A-Z]/ { print "FAIL: " name ": line not indented: " $0; exit 1 }
    { prev = $0 }' "$f" || exit 1
  # Usage lines start with rofi.
  sed -n '/^Usage:$/,/^$/p' "$f" | sed '1d;/^$/d' | grep -qv '^  rofi ' &&
    fail "$name: a Usage line does not start with rofi"
  # Examples: 2 to 5 commands at indent 2 starting with rofi, each followed by
  # its explanation at indent 6.
  sed -n '/^Examples:$/,/^$/p' "$f" | sed '1d;/^$/d' >"$W/ex"
  awk -v name="$name" '
    /^  rofi / { if (want) { print "FAIL: " name ": example without explanation"; exit 1 }
                 n++; want = 1; next }
    /^      [^ ]/ { if (!want && !cont) { print "FAIL: " name ": stray explanation"; exit 1 }
                    want = 0; cont = 1; next }
    { print "FAIL: " name ": bad example line: " $0; exit 1 }
    END { if (want) { print "FAIL: " name ": last example without explanation"; exit 1 }
          if (n < 2 || n > 5) { print "FAIL: " name ": " n " examples (2 to 5)"; exit 1 } }' \
    "$W/ex" || exit 1
  # Arguments: two columns, descriptions in one aligned column.
  if grep -qx 'Arguments:' "$f"; then
    sed -n '/^Arguments:$/,/^$/p' "$f" | sed '1d;/^$/d' | awk -v name="$name" '
      /^  [^ ]/ { match($0, /^  [^ ]+  +/); c = RLENGTH
                  if (col && c != col) { print "FAIL: " name ": Arguments not aligned"; exit 1 }
                  col = c; next }
      { match($0, /^ +/); if (RLENGTH != col) { print "FAIL: " name ": wrapped text not aligned"; exit 1 } }' ||
      exit 1
  fi
  # Wrapped to 80, except command lines (Usage, Examples), which stay whole.
  awk -v name="$name" '/^[A-Z]/ { sec = $0 }
    length($0) > 80 && sec != "Usage:" && sec != "Examples:" && NR > 1 {
      print "FAIL: " name ": line over 80 columns: " $0; exit 1 }' "$f" || exit 1
}

r "$ROFI" help >"$W/help" || fail "rofi help exited non-zero"
check_page "$W/help" "rofi help"
for alias in -h --help help; do
  r "$ROFI" help "$alias" >"$W/alias" || fail "rofi help $alias exited non-zero"
  cmp -s "$W/help" "$W/alias" || fail "rofi help $alias differs from rofi help"
done

topics=$(sed -n '/^Arguments:$/,/^$/p' "$W/help" | grep -E '^  [a-z]' | awk '{ print $1 }')
[ "$(echo "$topics" | wc -l)" -ge 10 ] || fail "rofi help lists too few topics"
for t in $topics; do
  grep -E "^  $t  +[^ ]" "$W/help" >/dev/null || fail "topic $t has no summary"
  r "$ROFI" help "$t" >"$W/page" 2>"$W/err" || fail "rofi help $t exited non-zero"
  [ -s "$W/err" ] && fail "rofi help $t wrote to stderr"
  check_page "$W/page" "rofi $t"
  # The summary in the list is the page's line 1.
  summary=$(head -n1 "$W/page" | sed "s/^rofi $t - //")
  listed=$(awk -v t="$t" '$1 == t { $1 = ""; sub(/^ +/, ""); s = $0; getline;
    while ($0 ~ /^      /) { sub(/^ +/, ""); s = s " " $0; if (!getline) break } print s; exit }' \
    <(sed -n '/^Arguments:$/,/^$/p' "$W/help"))
  [ "$summary" = "$listed" ] || fail "topic $t: listed '$listed', page says '$summary'"
  for alias in -h --help; do
    r "$ROFI" help "$t" "$alias" >"$W/alias" || fail "rofi help $t $alias exited non-zero"
    cmp -s "$W/page" "$W/alias" || fail "rofi help $t $alias differs"
  done
  timed r "$ROFI" help "$t"
done

# Unknown topic: an error on stderr, nothing on stdout, a non-zero exit.
if r "$ROFI" help no-such-topic >"$W/out" 2>"$W/err"; then
  fail "unknown topic exited 0"
fi
[ -s "$W/err" ] || fail "unknown topic: no error on stderr"
[ -s "$W/out" ] && fail "unknown topic: wrote to stdout"
if r "$ROFI" help drun window >/dev/null 2>&1; then
  fail "two topics exited 0"
fi

# Color: CLICOLOR_FORCE colors, NO_COLOR wins; the colors change no column.
env -u NO_COLOR CLICOLOR_FORCE=1 COLUMNS=80 "$ROFI" help matching >"$W/color"
grep -q $'\033\\[' "$W/color" || fail "CLICOLOR_FORCE=1 printed no color"
grep -q $'\033\\[1mUsage:' "$W/color" || fail "headings not bold"
sed 's/\x1b\[[0-9;]*m//g' "$W/color" | cmp -s - <(r "$ROFI" help matching) ||
  fail "colored page differs from the plain one without its colors"
NO_COLOR=1 CLICOLOR_FORCE=1 COLUMNS=80 "$ROFI" help matching | grep -q $'\033' &&
  fail "NO_COLOR=1 still colored"
env -u NO_COLOR -u CLICOLOR_FORCE "$ROFI" help matching | grep -q $'\033' &&
  fail "colored a pipe without CLICOLOR_FORCE"

# Width: FZF_PREVIEW_COLUMNS first, then COLUMNS, at most 100.
narrow() { sed -n '/^Description:$/,/^$/p' | awk '{ if (length($0) > m) m = length($0) } END { print m }'; }
[ "$(r env COLUMNS=50 "$ROFI" help drun | narrow)" -le 50 ] || fail "COLUMNS=50 not followed"
[ "$(r env COLUMNS=200 FZF_PREVIEW_COLUMNS=50 "$ROFI" help drun | narrow)" -le 50 ] ||
  fail "FZF_PREVIEW_COLUMNS not preferred to COLUMNS"
[ "$(r env COLUMNS=300 "$ROFI" help theme | narrow)" -le 100 ] || fail "width over 100"

# No side effects: nothing written under the (empty) home.
[ -z "$(find "$W/home" -mindepth 1 -print -quit)" ] || fail "rofi help wrote under HOME"

timed r "$ROFI" help
timed r "$ROFI" -no-config -help
[ "$warned" = 0 ] || echo "(slow pages warned above)"
echo "ok: rofi help pages ($(echo "$topics" | wc -l) topics) in help-format v1"
