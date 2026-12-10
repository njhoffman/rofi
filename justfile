# rofi fork tasks. `just` lists them.

set positional-arguments

builddir := "build"

default:
    @just --list

# Fetch the libgwater and libnkutils submodules
submodules:
    git submodule update --init --recursive

# Configure the build directory (extra meson options pass through). The
# libcheck tests are required: a missing `check` fails setup rather than
# skipping theme_parser, mode and helper_tokenize.
setup *opts: submodules
    test -d {{builddir}} || meson setup {{builddir}} -Dcheck=enabled "$@"

# Build rofi and the tests
build: setup
    ninja -C {{builddir}}

# Run the test suite (extra args go to meson test, e.g. a test name)
test *args: build
    meson test -C {{builddir}} --print-errorlogs "$@"

# Install a release build to ~/.local (bin, man pages, themes); with
# ~/.local/bin first in PATH it replaces any other rofi. Extra meson options
# pass through on the first run.
install *opts: submodules
    test -d {{builddir}}-install || meson setup {{builddir}}-install --prefix="$HOME/.local" --buildtype=release "$@"
    ninja -C {{builddir}}-install install

# Regenerate the bash, zsh and fish completions from the built rofi's -help
completions: build
    python3 completions/generate.py {{builddir}}/rofi completions

# Build and test with each backend alone, as CI does
check-backends: submodules
    test -d {{builddir}}-xcb || meson setup {{builddir}}-xcb -Dcheck=enabled -Dwayland=disabled
    ninja -C {{builddir}}-xcb test
    test -d {{builddir}}-wayland || meson setup {{builddir}}-wayland -Dcheck=enabled -Dxcb=disabled
    ninja -C {{builddir}}-wayland test

# Build and test with ASan and UBSan (extra args go to meson test; default:
# all but the submodules' tests, which have errors of their own). Leaks are not
# reported; a memory error or undefined behaviour fails the test it is in.
test-asan *args: submodules
    test -d {{builddir}}-asan || meson setup {{builddir}}-asan -Dcheck=enabled -Db_sanitize=address,undefined
    ninja -C {{builddir}}-asan
    ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 meson test -C {{builddir}}-asan --timeout-multiplier 3 --print-errorlogs "${@:-rofi:}"

# clang-analyzer over source/ (this clang-tidy needs the checks named)
lint: build
    #!/usr/bin/env bash
    set -euo pipefail
    rct=$(command -v run-clang-tidy || command -v run-clang-tidy.py)
    # -Wno-c11-extensions: glibc's strchr macro uses _Generic under -std=c99.
    "$rct" -p {{builddir}} -quiet -extra-arg=-Wno-c11-extensions \
        -checks='clang-analyzer-*,-clang-analyzer-optin.core.EnumCastOutOfRange,-clang-analyzer-optin.performance.Padding' \
        '(^|/)source/'

# Check LLVM formatting of C lines changed from upstream/next
format-check:
    git clang-format --style=LLVM --diff upstream/next -- '*.c' '*.h'

# Apply LLVM formatting to C lines changed from upstream/next (upstream's own
# lines are left alone, so merges stay clean)
format:
    # git clang-format exits 1 when it changed files; the check below decides.
    -git clang-format --style=LLVM --force upstream/next -- '*.c' '*.h'
    git clang-format --style=LLVM --diff upstream/next -- '*.c' '*.h' >/dev/null

# Run the freshly built rofi (e.g. `just run -show drun`)
run *args: build
    ./{{builddir}}/rofi "$@"

# Print the version the build reports
version: build
    ./{{builddir}}/rofi -v

# Remove all build directories
clean:
    rm -rf {{builddir}} {{builddir}}-xcb {{builddir}}-wayland {{builddir}}-asan
