# TODO

Open work for the njhoffman/rofi fork. Items marked [upstream] are worth
sending to davatorium/rofi as a PR.

Reviewed: 2026-12-04

## 1. rofi

- [~] **Set up local test dependencies.** (p1) [chore] libcheck is not installed, so the check-based tests are skipped.
      `pkg-config check` fails here, so `theme_parser`, `mode` and `helper_tokenize`
      tests (meson.build:578-630) never build. Install `check` and configure with
      `-Dcheck=enabled` so a missing dependency fails the build instead of silently
      dropping tests.
- [x] **Decide versioning for the fork.** (p1) [chore] How fork releases are numbered and where changes are recorded.
      meson.build carries upstream's `2.1.2-dev`, upstream tags are bare `X.Y.Z`, and
      upstream keeps `Changelog` (not CHANGELOG.md). Options: a fork suffix
      (`2.1.2+nh.1`) in meson.build with `v`-prefixed fork tags, or no fork versioning.
- [x] **Symlink loops in recursivebrowser.** (p2) [bug] Directory symlinks were resolved against the cwd and deduped by path.
      source/modes/recursivebrowser.c: relative link targets were resolved against
      rofi's working directory (a `..` link from `/` scanned the whole filesystem),
      the visited set used `g_str_hash` with `g_int_equal`, and aliases of one
      directory were scanned repeatedly. Now targets resolve against the link's
      directory and the visited set is keyed on `(st_dev, st_ino)`;
      test/recursivebrowser-test.c covers it. [upstream]
- [ ] **Wayland monitor size comes from the layer surface.** (p3) [bug] Monitor size is the first layer-surface configure, not the output.
      source/wayland/view.c:106 caches `display_get_surface_dimensions()`, which
      returns the layer surface size: the full output only until
      `display_set_surface_dimensions()` overwrites it with rofi's own size. The
      cache keeps percentage widths and click-to-exit placement right, but a
      resolution change while rofi is open is missed. Fix: take the current
      output's mode size (scale and transform applied) recorded by
      `wayland_output_mode` in source/wayland/display.c, falling back to today's
      value. Needs testing in a live Wayland session. [upstream]
- [x] **Config errors on late-registered options were dropped.** (p3) [bug] A wrong type for an option registered after parsing was not reported.
      The parser path (lexer/theme-parser.y) already reports type errors through
      `rofi_add_error_message`; its `TODO Generate error` comment was stale. But
      `config_parser_add_option` (source/xrmoptions.c), which applies options
      registered after parsing (`display-<name>` of `-modes "name:cmd"` script
      modes), freed the error unseen. It is now reported the same way;
      test/helper-config-cmdline-parser.c covers it. [upstream]
- [ ] **Warn about unknown config options.** (p3) [feature] A misspelled option name is silently ignored.
      `config_parse_set_property` (source/xrmoptions.c) keeps unknown names in
      `extra_parsed_options` for options registered later, and never reports the
      ones nothing claims. Warning after `setup_modes()` would catch typos, but
      options of disabled modes and of plugins not loaded in this run would be
      false positives: needs a design (e.g. only warn under `-debug`, or a
      `-check-config` command).
- [x] **Broken symlinks shown as plain files.** (p3) [feature] filebrowser and recursivebrowser could not mark dangling links.
      Both modes now set a `broken` flag when a link's target is missing or loops
      (ENOENT/ELOOP), show it with the `emblem-unreadable` icon, and log it with
      `g_debug` instead of a "Failed to stat" warning. The `@name` link marker is
      unchanged. Covered by test/filebrowser-test.c and test/recursivebrowser-test.c.
- [ ] **Add a lint recipe.** (p3) [chore] The justfile has no `lint`; no linter is installed.
      .clang-tidy exists and meson.build defines a `cppcheck` run target, but neither
      clang-tidy nor cppcheck is installed here, there is no .clang-format, and
      ~/.local/bin/clang-format is a broken pip shim (`No module named
      'clang_format'`). Fix or install them and add `just lint` (clang-tidy over source/, `ninja -C build cppcheck`).
- [ ] **Triage in-code TODO/FIXME comments.** (p3) [refactor] 46 TODO/FIXME markers in source/, include/ and lexer/.
      Several are stale questions (source/theme.c:1419 "Why did I write this code?",
      source/theme.c:78 "TODO UPDATE", include/widgets/textbox.h:322). Resolve or
      remove them in small, upstreamable commits.
