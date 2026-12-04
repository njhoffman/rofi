# rofi fork tasks. `just` lists them.

set positional-arguments

builddir := "build"

default:
    @just --list

# Fetch the libgwater and libnkutils submodules
submodules:
    git submodule update --init --recursive

# Configure the build directory (extra meson options pass through)
setup *opts: submodules
    test -d {{builddir}} || meson setup {{builddir}} "$@"

# Build rofi and the tests
build: setup
    ninja -C {{builddir}}

# Run the test suite (extra args go to meson test, e.g. a test name)
test *args: build
    meson test -C {{builddir}} --print-errorlogs "$@"

# Build and test with each backend alone, as CI does
check-backends: submodules
    test -d {{builddir}}-xcb || meson setup {{builddir}}-xcb -Dwayland=disabled
    ninja -C {{builddir}}-xcb test
    test -d {{builddir}}-wayland || meson setup {{builddir}}-wayland -Dxcb=disabled
    ninja -C {{builddir}}-wayland test

# clang-analyzer over source/ (this clang-tidy needs the checks named)
lint: build
    #!/usr/bin/env bash
    set -euo pipefail
    rct=$(command -v run-clang-tidy || command -v run-clang-tidy.py)
    # -Wno-c11-extensions: glibc's strchr macro uses _Generic under -std=c99.
    "$rct" -p {{builddir}} -quiet -extra-arg=-Wno-c11-extensions \
        -checks='clang-analyzer-*,-clang-analyzer-optin.core.EnumCastOutOfRange,-clang-analyzer-optin.performance.Padding' \
        '(^|/)source/'

# Check LLVM formatting of C files changed from upstream/next
format-check:
    #!/usr/bin/env bash
    set -euo pipefail
    files=$(git diff --name-only --diff-filter=d upstream/next -- '*.c' '*.h')
    [ -z "$files" ] || clang-format --style=LLVM --dry-run --Werror $files

# Apply LLVM formatting to C files changed from upstream/next
format:
    #!/usr/bin/env bash
    set -euo pipefail
    files=$(git diff --name-only --diff-filter=d upstream/next -- '*.c' '*.h')
    [ -z "$files" ] || clang-format --style=LLVM -i $files

# Run the freshly built rofi (e.g. `just run -show drun`)
run *args: build
    ./{{builddir}}/rofi "$@"

# Print the version the build reports
version: build
    ./{{builddir}}/rofi -v

# Remove all build directories
clean:
    rm -rf {{builddir}} {{builddir}}-xcb {{builddir}}-wayland
