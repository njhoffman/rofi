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
- [ ] **Wayland monitor size is cached forever.** (p2) [bug] Resolution changes after the first call are ignored.
      source/wayland/view.c:106 fills `WlState.monitor_width/height` once and never
      resets them, so a mode change or monitor hotplug keeps the old size. Reset the
      cache from the output `mode`/`done` events in source/wayland/display.c. [upstream]
- [ ] **Theme config errors are only warnings.** (p3) [bug] Invalid config properties do not produce a parse error.
      lexer/theme-parser.y:471 logs via `g_warning` unless `FATAL_CONFIG_ERROR` is
      defined. Check whether the message reaches the user-visible error dialog in
      both branches; if not, route it through `rofi_add_error_message`.
- [ ] **Broken symlinks shown as plain files.** (p3) [feature] filebrowser and recursivebrowser cannot mark dangling links.
      source/modes/filebrowser.c:336 and recursivebrowser.c:276 fall back to RFILE
      when `g_stat` fails. A distinct type (and icon) for broken links would make them
      visible.
- [ ] **Add a lint recipe.** (p3) [chore] The justfile has no `lint`; no linter is installed.
      .clang-tidy exists and meson.build defines a `cppcheck` run target, but neither
      clang-tidy nor cppcheck is installed here, and there is no .clang-format.
      Install them and add `just lint` (clang-tidy over source/, `ninja -C build cppcheck`).
- [ ] **Triage in-code TODO/FIXME comments.** (p3) [refactor] 46 TODO/FIXME markers in source/, include/ and lexer/.
      Several are stale questions (source/theme.c:1419 "Why did I write this code?",
      source/theme.c:78 "TODO UPDATE", include/widgets/textbox.h:322). Resolve or
      remove them in small, upstreamable commits.
