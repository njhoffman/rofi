#!/usr/bin/env bash
# The committed completions (completions/_rofi, rofi.bash, rofi.fish) match
# what completions/generate.py makes from this rofi's -help, so a new option
# fails here until `just completions` is run; each file parses, and bash
# completes an option and an option's value. Skipped (77) without python3.
set -u
ROFI=${1:?usage: $0 path/to/rofi SRCDIR}
SRC=${2:?usage: $0 path/to/rofi SRCDIR}
command -v python3 >/dev/null || { echo "skip: python3 not found"; exit 77; }
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; exit 1; }

python3 "$SRC/completions/generate.py" "$ROFI" "$W" >/dev/null || fail "generate.py"
for f in _rofi rofi.bash rofi.fish; do
  diff -u "$SRC/completions/$f" "$W/$f" >"$W/diff" ||
    { cat "$W/diff" | head -20; fail "completions/$f is stale: run just completions"; }
done
bash -n "$SRC/completions/rofi.bash" || fail "rofi.bash does not parse"
if command -v zsh >/dev/null; then
  zsh -n "$SRC/completions/_rofi" || fail "_rofi does not parse"
fi
if command -v fish >/dev/null; then
  fish -n "$SRC/completions/rofi.fish" || fail "rofi.fish does not parse"
fi

# bash: complete COMP_WORDS, print COMPREPLY.
comp() {
  HISTFILE= bash --norc -c '
    source "$1"; shift
    COMP_WORDS=("$@"); COMP_CWORD=$(($# - 1))
    _rofi; printf "%s\n" "${COMPREPLY[@]}"' _ "$SRC/completions/rofi.bash" "$@"
}
[ "$(comp rofi -kb-select-a)" = "-kb-select-all" ] || fail "bash: -kb-select-a"
[ "$(comp rofi -sorting-method pre)" = "prefix" ] || fail "bash: -sorting-method pre"
[ "$(comp rofi -persist-events select,in)" = "select,input" ] || fail "bash: -persist-events list"
comp rofi -show d | grep -qx drun || fail "bash: -show d"
echo "ok: completions current and parse"
