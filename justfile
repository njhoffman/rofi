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

# Run the freshly built rofi (e.g. `just run -show drun`)
run *args: build
    ./{{builddir}}/rofi "$@"

# Print the version the build reports
version: build
    ./{{builddir}}/rofi -v

# Remove all build directories
clean:
    rm -rf {{builddir}} {{builddir}}-xcb {{builddir}}-wayland
