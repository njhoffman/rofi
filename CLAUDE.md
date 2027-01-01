# rofi (fork)

Personal fork of [davatorium/rofi](https://github.com/davatorium/rofi): a
window switcher, application launcher and dmenu replacement for X11 and
Wayland, written in C99.

## Remotes

- `origin`: `njhoffman/rofi` (the fork; `next` tracks `origin/next`).
- `upstream`: `davatorium/rofi`. Never push here. Sync with
  `git fetch upstream && git merge upstream/next` (or rebase local work onto it).
- Tags `X.Y.Z` (no `v` prefix) come from upstream: never push them to `origin`.
- Changes meant for upstream go on a topic branch cut from `upstream/next`,
  without fork-only files (this file, `TODO.md`).

## Versioning

- The fork's version is upstream's `meson.build` version verbatim plus
  `+nh.N` (e.g. `2.1.2-dev+nh.1`). `N` goes up by one with each finished
  change and restarts at 1 when an upstream merge changes the base version.
- Each fork version gets an annotated tag `v<version>` (e.g. `v2.1.2-dev+nh.1`)
  and a section in `CHANGELOG.md`. Upstream's `Changelog` file is theirs: leave it.
- On an upstream merge, the `version:` line in `meson.build` conflicts: take
  upstream's string and append `+nh.1`.

## Build and test

```sh
just build            # submodules, meson setup build, ninja
just test             # meson test; `just test 'recursivebrowser test'` for one
just check-backends   # xcb-only and wayland-only builds + tests, as CI does
just run -show drun   # run the built binary
just test-asan        # the tests under ASan and UBSan
just lint             # clang-analyzer over source/ (expect 0 findings)
just format           # LLVM clang-format on C lines changed from upstream/next
```

The build directory is `build/` (gitignored as `/build*/`). Plain meson works
too: `meson setup build && ninja -C build && meson test -C build`.

- Tests live in `test/` and are declared in `meson.build`. To test a static
  function, `#include` the source file, then `test/mode-stubs.h` for the
  symbols it links against (see `test/filebrowser-test.c`); define
  `ROFI_TEST_WITH_THEME_PARSER` first when linking the real lexer/parser
  (see `test/theme-string-test.c`). The theme parser,
  mode and tokenize tests need libcheck (`check` package); without it meson
  skips them (`-Dcheck=enabled` forces it).
- `test/window-height-test.sh` checks that the window is sized for every panel
  that comes and goes (preview, details, message, breadcrumb, ...). Show and
  hide one with `rofi_view_show_panel()` (`source/view.c`), not
  `widget_enable()`, and add a new one to that test.
- A test in Xvfb sources `test/x11-retry.sh` after its `exec xvfb-run` block: it
  retries a refused display and a screenshot cut short.
- The `just` recipes remake a build directory configured for another path
  (`_fresh`); test-progress runs `just test`, so it depends on that.
- `test/wayland-output-test.sh` drives one in a headless KWin (kwin_wayland).
- `test/dmenu-persist-test.sh` drives a real rofi in Xvfb (xvfb-run,
  xdotool, socat); meson reports it skipped when a tool is missing.
- CI (`.github/workflows/build.yml`) builds with gcc and clang, and with
  xcb-only and wayland-only configurations: a change touching `display.c` or
  `view.c` should build with each backend disabled in turn.
- `doxycheck` in CI requires every public symbol in `include/` to carry a
  Doxygen comment.

## Layout

- `source/rofi.c`: entry point, mode setup, main loop.
- `source/view.c`: backend-independent view state; `source/xcb/` and
  `source/wayland/` hold the per-backend `display.c` / `view.c`, selected at
  runtime through the proxy tables in `include/display.h` and `include/view.h`.
  `source/xcb/event-source.c` is the fork's X event source, in place of
  libgwater's, which could leave an event unread.
- `source/modes/`: one file per mode (`drun`, `run`, `window`, `dmenu`,
  `script`, `filebrowser`, `recursivebrowser`, `combi`, `ssh`, ...).
  `dmenu-control.c` is the fork's `-control-socket` parser and listener.
- `source/widgets/`: listview, textbox, box, container, icon, scrollbar.
- `lexer/`: flex/bison theme and config parser (`theme-lexer.l`,
  `theme-parser.y`); `source/theme.c` evaluates the parsed theme.
- `source/xrmoptions.c`: configuration options table.
- `source/rofi-help.c`: the fork's `rofi help [TOPIC]` pages (help-format v1).
  `completions/generate.py` (`just completions`) writes the bash, zsh and fish
  completions and `rofi-help.1` from `rofi -help` and those pages; a new mode
  or fixed-value switch gets a topic there.
- `doc/`: man pages (`*.markdown` sources, generated `*.1`/`*.5`); update the
  markdown when adding or changing an option.

## Conventions

- C99, `warning_level=3`, `-Werror=missing-prototypes`: every non-static
  function needs a prototype in a header.
- 2-space indent, LLVM-like brace style (match the surrounding code); GLib
  types and allocation (`g_malloc`, `g_free`, `GString`, ...).
- Commit subjects use a component prefix, as upstream does:
  `[Theme] ...`, `[DMenu] ...`, `Wayland: ...`.
