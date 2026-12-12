#!/usr/bin/env bash
# The committed completions (completions/_rofi, rofi.bash, rofi.fish) and the
# rofi-help(1) man page match what completions/generate.py makes from this
# rofi's -help and `rofi help` pages, so a new option or topic fails here
# until `just completions` is run; each file parses; every zsh item has a
# description, and every value list a `rofi help` page; bash and zsh complete
# the help command, its topics, options and their values, zsh in separate
# groups. Skipped (77) without python3.
set -u
ROFI=${1:?usage: $0 path/to/rofi SRCDIR}
SRC=${2:?usage: $0 path/to/rofi SRCDIR}
command -v python3 >/dev/null || { echo "skip: python3 not found"; exit 77; }
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
fail() { echo "FAIL: $*"; exit 1; }

python3 "$SRC/completions/generate.py" "$ROFI" "$W" >/dev/null || fail "generate.py"
for f in _rofi rofi.bash rofi.fish rofi-help.1; do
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
[ "$(comp rofi he)" = "help" ] || fail "bash: the help command"
[ "$(comp rofi help sorting-m)" = "sorting-method" ] || fail "bash: rofi help TOPIC"
[ -z "$(comp rofi help drun "")" ] || fail "bash: a second topic offered"
mkdir -p "$W/data/rofi/themes" && : >"$W/data/rofi/themes/Test-Theme.rasi"
XDG_DATA_HOME=$W/data comp rofi -theme Test-T | grep -qx Test-Theme ||
  fail "bash: -theme NAME from the theme directories"

# Every zsh item has a description: options, and the values in the arrays.
grep -E "^  '-[A-Za-z0-9-]+\[\]" "$SRC/completions/_rofi" && fail "zsh: an option without description"
grep -E "^    '[^:']+:'?$" "$SRC/completions/_rofi" && fail "zsh: a value without description"
# Every value list is a page: the modes' and options' `rofi help` pages.
for f in $(grep -oE '^_rofi_[a-z_]+\(\)' "$SRC/completions/_rofi" | sed 's/^_rofi_//;s/()$//;s/_/-/g'); do
  case $f in modes | mode-list | themes | topics) continue ;; esac
  "$ROFI" help "$f" >/dev/null 2>&1 || fail "zsh: values of -$f have no rofi help page"
done
for m in $(sed -n "/^_rofi_modes()/,/^}/p" "$SRC/completions/_rofi" | grep -oE "^    '[a-z]+" | tr -d " '"); do
  "$ROFI" help "$m" >/dev/null 2>&1 || fail "zsh: mode $m has no rofi help page"
done
if command -v groff >/dev/null; then
  groff -man -Tutf8 -ww -z "$SRC/completions/rofi-help.1" 2>"$W/groff"
  [ -s "$W/groff" ] && { cat "$W/groff"; fail "rofi-help.1: groff warnings"; }
fi

# zsh, in a pty: what Tab offers, with each group's heading (<tag description>).
if command -v zsh >/dev/null && zsh -c 'zmodload zsh/zpty' 2>/dev/null; then
  zcomp() {
    HISTFILE= SHELL_HISTORY=off timeout 30 zsh -f -c '
      zmodload zsh/zpty
      zpty z "env -i HOME=$3 TERM=dumb PATH=$PATH HISTFILE= SHELL_HISTORY=off zsh -f -i"
      zpty -w z "PS1=; fpath=($1 \$fpath); autoload -Uz compinit; compinit -u -D"
      zpty -w z "zstyle \":completion:*\" format \"<%d>\"; zstyle \":completion:*\" group-name \"\""
      zpty -w z "zstyle \":completion:*\" verbose yes; LISTMAX=1000; unsetopt beep; print R\EADY"
      zpty -r -m z out "*READY*"
      zpty -n -w z "$2"$'"'"'\t'"'"'
      zpty -r -m z out "*$4*"
      sleep 0.3
      while zpty -r -t z chunk; do out+=$chunk; done
      print -r -- "$out"
      zpty -d z' _ "$SRC/completions" "$1" "$W" "$2" | tr -d '\r' | sed 's/\x1b\[[0-9;?]*[a-zA-Z]//g'
  }
  zcomp "rofi " "<option>" >"$W/z1"
  grep -q '^<command>' "$W/z1" || fail "zsh: no command group"
  grep -qE '^help +-- [A-Z]' "$W/z1" || fail "zsh: help without its summary"
  grep -q '^<option>' "$W/z1" || fail "zsh: no option group"
  zcomp "rofi help " "recursivebrowser" >"$W/z2"
  grep -q '^<help topic>' "$W/z2" || fail "zsh: no help topic group"
  grep -qE '^matching +-- How' "$W/z2" || fail "zsh: topic without its summary"
  zcomp "rofi -show " "windowcd" >"$W/z3"
  grep -qE '^drun +-- Launch' "$W/z3" || fail "zsh: -show modes without summaries"
  grep -q '^<option>' "$W/z3" && fail "zsh: options mixed into the modes"
else
  echo "note: zsh with zpty not found, zsh completion not driven"
fi
echo "ok: completions current and parse"
