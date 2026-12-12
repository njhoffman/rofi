# TODO

Open work for the njhoffman/rofi fork. Items marked [upstream] are worth
sending to davatorium/rofi as a PR.

Reviewed: 2026-12-10

## Completed

### 1. rofi (completed 2026-12-10)

- [x] **kb-select-* defaults clash with -kb-custom keys.** (p1) [bug] (added 2026-12-08) (done 2026-12-08 18:24)
      nh.51 bound Alt+a/d/i by default; a -kb-custom-N on one of them made
      rofi stop with "already bound". Unbound by default in nh.53; the
      multi-select test checks -kb-custom-1 Alt+a exits 10.
- [x] **Shell completions for bash, zsh and fish.** (p2) [docs] (added 2026-12-08) (done 2026-12-08 17:46)
      Generated from `rofi -help` by completions/generate.py (`just
      completions`), installed by meson; test/completions-test.sh fails on a
      stale file. Replaces the zsh-more-completions `_rofi`, which knew none
      of the fork's options.

- [x] **Set up local test dependencies.** (p1) [chore] (done 2026-12-04 20:41) libcheck is not installed, so the check-based tests are skipped.
      `pkg-config check` fails here, so `theme_parser`, `mode` and `helper_tokenize`
      tests (meson.build:578-630) never build. Install `check` and configure with
      `-Dcheck=enabled` so a missing dependency fails the build instead of silently
      dropping tests.
      Done: check 0.15.2 installed; the justfile configures every build
      directory with `-Dcheck=enabled`. Enabling it showed theme_parser's
      string escape test still asserted the pre-nh.9 greedy strings, which
      had kept CI red; it now tests the escaped form.
- [x] **Decide versioning for the fork.** (p1) [chore] (done 2026-12-04 16:31) How fork releases are numbered and where changes are recorded.
      meson.build carries upstream's `2.1.2-dev`, upstream tags are bare `X.Y.Z`, and
      upstream keeps `Changelog` (not CHANGELOG.md). Options: a fork suffix
      (`2.1.2+nh.1`) in meson.build with `v`-prefixed fork tags, or no fork versioning.
- [x] **Symlink loops in recursivebrowser.** (p2) [bug] (done 2026-12-04 16:35) Directory symlinks were resolved against the cwd and deduped by path.
      source/modes/recursivebrowser.c: relative link targets were resolved against
      rofi's working directory (a `..` link from `/` scanned the whole filesystem),
      the visited set used `g_str_hash` with `g_int_equal`, and aliases of one
      directory were scanned repeatedly. Now targets resolve against the link's
      directory and the visited set is keyed on `(st_dev, st_ino)`;
      test/recursivebrowser-test.c covers it. [upstream]
- [x] **Wayland monitor size comes from the layer surface.** (p3) [bug] (added 2026-12-04) (done 2026-12-10 15:23) Monitor size is the first layer-surface configure, not the output.
      Parked 2026-12-04: X11 only for now (no Wayland work until asked).
      source/wayland/view.c:106 caches `display_get_surface_dimensions()`, which
      returns the layer surface size: the full output only until
      `display_set_surface_dimensions()` overwrites it with rofi's own size. The
      cache keeps percentage widths and click-to-exit placement right, but a
      resolution change while rofi is open is missed. Fix: take the current
      output's mode size (scale and transform applied) recorded by
      `wayland_output_mode` in source/wayland/display.c, falling back to today's
      value. Needs testing in a live Wayland session. [upstream]
      Other Wayland stubs found in the TODO/FIXME triage, for the same
      session: kb-secondary-copy does nothing (source/view.c:1867),
      `wayland_keyboard_leave` ignores focus loss (source/wayland/display.c:428),
      `wayland_display_monitor_active` returns no work area (display.c:2175),
      and buffer scale is set without HiDPI-sized buffers (display.c:356).
      Done (nh.58): the size is measured again with a layer surface that is
      never shown (the output's mode would miss panels and fractional
      scales), and the stubs filled in; the buffers were HiDPI-sized already.
      Tested in test/wayland-output-test.sh, in a headless KWin.
- [x] **Config errors on late-registered options were dropped.** (p3) [bug] (done 2026-12-04 17:12) A wrong type for an option registered after parsing was not reported.
      The parser path (lexer/theme-parser.y) already reports type errors through
      `rofi_add_error_message`; its `TODO Generate error` comment was stale. But
      `config_parser_add_option` (source/xrmoptions.c), which applies options
      registered after parsing (`display-<name>` of `-modes "name:cmd"` script
      modes), freed the error unseen. It is now reported the same way;
      test/helper-config-cmdline-parser.c covers it. [upstream]
- [x] **Warn about unknown config options.** (p3) [feature] (done 2026-12-04 17:22) A misspelled option name was silently ignored.
      `config_parser_warn_unknown_options()` (source/xrmoptions.c), called in
      source/rofi.c once modes are set up, prints a `g_warning` for each config
      option nothing claimed. Skipped: `display-<name>` (script modes not in this
      run) and names also given on the command line (`-show`, `-config`). Stderr
      only, not the error dialog, so options removed in newer versions do not
      block every launch. Covered by test/helper-config-cmdline-parser.c.
- [x] **Broken symlinks shown as plain files.** (p3) [feature] (done 2026-12-04 17:14) filebrowser and recursivebrowser could not mark dangling links.
      Both modes now set a `broken` flag when a link's target is missing or loops
      (ENOENT/ELOOP), show it with the `emblem-unreadable` icon, and log it with
      `g_debug` instead of a "Failed to stat" warning. The `@name` link marker is
      unchanged. Covered by test/filebrowser-test.c and test/recursivebrowser-test.c.
- [x] **Add a lint recipe.** (p3) [chore] (done 2026-12-04 17:20) The justfile had no `lint`.
      `just lint` runs clang-analyzer through run-clang-tidy over source/;
      `just format-check` / `just format` apply LLVM style (git clang-format) to C
      lines changed from `upstream/next`. clang-format and clang-tidy come from `uv tool`; cppcheck
      is still not installed, so meson's `cppcheck` target is not used.
- [x] **Lint baseline in upstream code.** (p3) [chore] (done 2026-12-04 17:24) `just lint` and the build reported four upstream findings.
      source/rofi-icon-fetcher.c included glib.h before config.h, so the
      `GLIB_VERSION_*` limits (glib 2.72) did not apply to it and `G_LOG_DOMAIN`
      was redefined; it now uses the include order upstream fixed elsewhere in
      5cec2fdc. The `security.ArrayBound` report at source/rofi.c:915 (`-e -`
      stdin read) is a false positive, now marked NOLINTNEXTLINE with the reason.
      `just lint` reports 0 findings and the build has no warnings.
- [x] **Triage in-code TODO/FIXME comments.** (p3) [refactor] (added 2026-12-04) (done 2026-12-05 01:59) 46 TODO/FIXME markers in source/, include/ and lexer/.
      Several are stale questions (source/theme.c:1419 "Why did I write this code?",
      source/theme.c:78 "TODO UPDATE", include/widgets/textbox.h:322). Resolve or
      remove them in small, upstreamable commits.
      Done in nh.35, 41 markers. Fixed: drun `%i` never expanded without
      GIO launching (drun.c:274, checked a never-set icon surface);
      `ignored-prefixes` cut by `strtok` after the first history write
      (history.c:187); `-dump-theme` merged padding sides with different
      `calc()` (theme.c:78). Logged as items: custom input skips
      `on-entry-accepted`, `on-mode-changed` gets no mode name, window-mode
      icons not HiDPI-scaled (dropped: window mode is X11-only, where the
      scale is always 1), and four Wayland stubs (added to the parked
      Wayland item). The other 33 stay as upstream wrote them (decided
      2026-12-05: comment edits only add merge conflicts): stale questions
      already answered (drun.c:1442 already checks `%[fFuU]`; textbox.h:327
      is the `get_desired_width` callback; theme.c:1507 records the file and
      returns its absolute path; drun.c:256 quoting is `g_shell_quote`d),
      refactor wishes (textbox.h:58/278, rofi-types.h:372, view.h:523,
      widget.c:540, view.c:2523, xcb/view.c:461, wayland/view.c:298,
      history.c:187 placement), notes on deliberate behavior (run.c:121,
      drun.c:1411 startup notification; run.c:386 timing; window.c:190
      analyzer; listview.c:848 and xrmoptions.c:857 hacks; theme.c:1176 ABI
      cache; xcb/view.c:671; rofi.c:1262; recursivebrowser.c:426;
      scrollbar.c:50; view.c:387/1514/1548/1782; xrmoptions.c:982/1081;
      ssh.c:139; drun.c:274's "Unsupported" label, now fixed).
- [x] **on-entry-accepted skips custom input.** (p3) [feature] (added 2026-12-05) (done 2026-12-05 02:43) The `-on-entry-accepted` command runs only for a picked row.
      source/view.c:2333 (`rofi_quit_user_callback`) returns when the
      highlight is past the filtered rows, so accepting typed text runs no
      command. Pass the input as `{entry}` (or add `{input}`), documented in
      rofi(1). [upstream]
      Done in nh.38: `rofi_quit_user_callback()` also handles
      `MENU_CUSTOM_INPUT` ({entry} is the typed text) and passes `{input}`
      for both. Tested in test/entry-accepted-test.sh.
- [x] **on-mode-changed gets no mode name.** (p3) [feature] (added 2026-12-05) (done 2026-12-05 02:37) The `-on-mode-changed` command cannot tell which mode is shown.
      source/view.c:2354 runs it without arguments. Add a `{mode}`
      placeholder (the new mode's name) through `helper_parse_setup`, like
      `{entry}` for the other hooks. [upstream]
      Done in nh.37: `rofi_mode_changed_user_callback()` in
      source/rofi.c `process_result()` runs it once the next mode is
      known and differs, with `{mode}` and `{previous}` (decided
      2026-12-05: only on a real switch). Tested in
      test/mode-changed-test.sh.
- [x] **Control socket left behind when rofi is killed.** (p2) [bug] (added 2026-12-05) (done 2026-12-05 02:04) A signal ended rofi without removing its `-control-socket` file.
      Reported from charon by the ~/.config/rofi session: dead
      `rofi-applet.*` sockets piled up in `$XDG_RUNTIME_DIR`. Escape, accept
      and the socket's `close` already removed it; SIGTERM/SIGHUP killed rofi
      outright and SIGINT quit the main loop without the dmenu teardown. Done
      in nh.36: source/rofi.c handles SIGTERM and SIGHUP like SIGINT
      (keeping status 128 + signal) and `cleanup()` calls
      `dmenu_mode_cleanup()`, which stops the control socket. SIGKILL still
      leaves it; the next rofi on that path replaces it. Tested in
      test/dmenu-persist-test.sh.
- [x] **Preview widget fallback image.** (p2) [feature] (added 2026-12-05) (done 2026-12-05 03:10) The preview widget showed only a row's image and collapsed otherwise.
      Requested by the backdrop session: `preview { preview: "x.png"; }` was
      ignored (only hovered buttons and icons used the property), and a row
      without `\0preview` hid the widget, so the window resized as the
      highlight moved. Done in nh.39: source/view.c
      `rofi_view_preview_name()` falls back to the widget's own property
      (shown from the start, also with no rows), and `hide-empty: false`
      sets `preview_keep`. Tested in test/preview-test.sh.
- [x] **-on-* hooks parse row text as shell syntax.** (p2) [bug] (added 2026-12-08) (done 2026-12-08 16:08) `{entry}`, `{input}`, `{error}`, `{path}` and `{mode}` are pasted into the template before it is split.
      source/helper.c `helper_parse_setup()` substitutes, then runs `g_shell_parse_argv()`
      over the result, so with `-on-selection-changed "hook {entry}"` a row
      `two words` arrives as two arguments, quotes and backslashes are eaten, and a
      row with one `'` fails to parse: rofi shows "Failed to parse" and the hook
      never runs. Also `-on-menu-canceled` (source/view.c:2371) goes through
      `helper_execute_command()`, i.e. the `run-command` launcher template, unlike
      every other hook. Upstream PR #2369 fixes both: split the template first,
      then substitute inside each argument. Covers the fork's `{input}`,
      `{mode}` and `{previous}` keys too.
      Done in nh.44: source/helper.c `helper_parse_setup_args()` splits the
      template, then replaces keys per argument; every -on-* hook uses it,
      and -on-menu-canceled is spawned directly. Tested in
      test/helper-config-cmdline-parser.c and test/entry-accepted-test.sh.
- [x] **Script new-selection picks the wrong row after a reload.** (p2) [bug] (added 2026-12-08) (done 2026-12-08 16:28) The requested row is looked up in the old list.
      `rofi_view_set_selected_line()` (source/view.c:406) resolves the row
      against `state->line_map`, which still describes the previous entries when
      script mode calls it on reload (source/modes/script.c:692, and the timed
      `refresh` path at :540), and it falls back to row 0 when the row is not
      found. Going back up a nested menu (100 rows, then 5) lands on row 0 when
      the remembered row was past the small list's end. Upstream #2037, fix in
      PR #2318 (keep a pending selection, apply it after the refilter). Hits the
      fork's breadcrumb menus and `refresh`.
      Done in nh.45 (decided 2026-12-08: next refilter, not upstream's
      reload-only): `rofi_view_set_selected_line()` keeps a line the rows
      shown do not hold pending; the next refilter that shows it applies it,
      a reload without it drops it, and the user moving the highlight drops
      it. Also fixes control socket `select` on a filtered-out row. Tested
      in test/new-selection-test.sh.
- [x] **Merge upstream next.** (p3) [chore] (added 2026-12-08) (done 2026-12-08 16:38) One upstream commit is not merged yet.
      c68ff753 "fix memory leak in helper_get_theme_path (#2378)". The base
      version stays 2.1.2-dev, so N keeps counting.
      Done in nh.46: merged with no conflicts.
- [x] **Prefix sorting method.** (p3) [feature] (added 2026-12-08) (done 2026-12-08 17:14) Rank rows that start with the input first, otherwise keep the input order.
      Upstream #1983 (19 comments). levenshtein and fzf reorder short close
      matches above the input's own order, which throws away an order the
      script already gives (recency, history). webstrand/rofi implements it as
      `sorting-method prefix`.
      Done in nh.49 (decided 2026-12-08: whole typed text as prefix, then
      the other matches, input order in each): SORT_PREFIX in view.c,
      ties broken by input position (fzf_v2_sort). Tested in
      test/sorting-test.sh.
- [x] **kb-select-1 to kb-select-9 no longer pick a row.** (p1) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      nh.51 put the SELECT_ALL, SELECT_NONE and SELECT_INVERT cases inside the SELECT_ELEMENT_1..10 list
      (`source/view.c`), so Super+1..9 do nothing, or invert every check with `-multi-select`. Move them out; test
      kb-select-N with and without `-multi-select`.
      Done (nh.57): the three cases stand on their own after SELECT_ELEMENT_10. Tested in
      test/multi-select-test.sh.
- [x] **Use after free when the breadcrumb changes under the pointer.** (p1) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      `rofi_view_breadcrumb_refresh` frees the crumbs but leaves `details_hover` (and perhaps `mouse.motion_target`)
      on one; the next details refresh reads it. ASan: click a crumb, then `breadcrumb` and `rows` over the control
      socket, as backdrop does. Clear both before freeing; extend `test/breadcrumb-test.sh`.
      Done (nh.57): the refresh forgets a hover or motion target inside the breadcrumb. Tested in
      test/breadcrumb-test.sh (under `just test-asan`).
- [x] **Control commands act on rofi's error dialog.** (p2) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      `dmenu_control_handle` uses `rofi_view_get_active()`: with a dialog over the menu, `rows` then Escape is a use
      after free, `prompt` aborts in `mode_result`, and `close` closes only the dialog and stops reading the client.
      Keep dmenu's own view and act on that.
      Done (nh.57): dmenu keeps its view; a covered view neither draws nor resizes, and reloads when shown
      again; `close` drops the dialog too. dmenu_finish also no longer frees the menu as active view under a
      failed hook's dialog. Tested in test/dmenu-dialog-test.sh.
- [x] **Clicking a button in an empty menu crashes.** (p2) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      [upstream] `widget_run_mouse_action` (`source/view.c`) reads `line_map[selected]` unbounded; with no rows it
      is NULL. UINT32_MAX when nothing is listed.
      Done (nh.57): UINT32_MAX with nothing listed; the -persist event is written also without an entry widget.
      Tested in test/mouse-actions-test.sh.
- [x] **A `-control-socket` path over 107 bytes is cut short.** (p2) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      The socket gets the truncated name, with no error, not made 0600 and never removed, so the next run fails with
      "Address already in use". Fail with "path too long", and set umask 077 around the bind.
      Done (nh.57), tested in test/dmenu-control-test.c.
- [x] **Mark the end of a multi-select accept under -persist.** (p2) [feature] (added 2026-12-10) (done 2026-12-10 15:18)
      Two checked rows print two `accept` lines, like two accepts. Print an `accepted<TAB>N` line after them, and
      take a `multi on|off` control command, so a kept rofi can open a multi-select menu.
      Done (nh.57): `accepted<TAB>N` after the lines of every `accept` or `custom` with -multi-select on; `multi
      on|off`. Tested in test/multi-select-test.sh.
- [x] **ASan and UBSan run of the tests.** (p2) [test] (added 2026-12-10) (done 2026-12-10 15:18)
      `-Db_sanitize=address,undefined` builds cleanly, and a few probes of existing features found three memory
      bugs. A `just test-asan` recipe and a CI job, `detect_leaks=0` to start.
      Done (nh.57): `just test-asan` and the CI job test-asan, over rofi's own tests (libnkutils' format-string
      and xdg-theme tests fail under ASan, in functions rofi does not call). Found and fixed: an int overflow in
      textbox_moveresize, and two tests using the user's own pid file.
- [x] **`-on-menu-closed` says accept for a persistent menu ended by a signal.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      Every `-persist` accept records the command though the menu stays, so the promised `cancel` never runs. Drop
      the record in `rofi_view_restart`.
      Done (nh.57): dropped in rofi_view_restart; an error dialog over a menu records nothing. Tested in
      test/menu-closed-test.sh and test/dmenu-dialog-test.sh.
- [x] **Rows still arriving on stdin join those a control `rows` set.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      rofi-dmenu(5) says it replaces all rows. Stop the reader on the first `rows` and drop its queue.
      Done (nh.57): the reader goes on and its rows are dropped, so the writer neither blocks nor gets a
      SIGPIPE. Tested in test/dmenu-persist-test.sh.
- [x] **A row holding a newline forges a -persist event.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      With `-sep '|'` a row `one\nkb-custom-3\t0` writes a second event line (`dmenu_print_results`,
      `dmenu_selection_changed`). Newlines into spaces, as the `input` event does, and say so in rofi-dmenu(5).
      Done (nh.57): newlines of the whole formatted line become spaces (`-format p` can decode one). Tested in
      test/dmenu-persist-test.sh.
- [x] **`rows` with selected rows hides the checked count.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      `dmenu_control_rows` clears the overlay after `dmenu_replace_rows` set it. Clear it first. Traced only.
      Done (nh.57): the second clear is gone. Tested in test/multi-select-test.sh.
- [x] **A bad `layout` ends the menu.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:18)
      `mainbox{children:[listview,listview];}` reaches `g_error` in `rofi_view_add_widget`: SIGABRT, the socket left
      behind, where bad input should change nothing. Warn and skip the duplicate.
      Done (nh.57): every widget listed twice is a warning and skipped, and so is a box inside itself, which
      would never end. Tested in test/dmenu-layout-test.sh.
- [x] **A theme variable set over the socket empties it.** (p2) [bug] (added 2026-12-10) (done 2026-12-10 15:43)
      `theme * { accent: #f00; }` on an open menu leaves every property that uses `var(accent)` without a value
      (a background turns transparent), also with `layout`. The links are resolved once, at startup
      (`rofi_theme_parse_process_links`, `source/rofi.c`). Reproduced on nh.58. musicman opens a new rofi for
      another accent color because of it.
      Done (nh.59): the links kept a pointer to the replaced variable, freed by then. They are now resolved
      again after a change of variables. Tested in test/theme-string-test.c. `password-mask` and the font cache
      kept such pointers too; they have copies now.
- [x] **Control `close` does not close an -only-match menu.** (p3) [bug] (added 2026-12-10) (done 2026-12-10 15:43)
      `dmenu_finalize` restarts the menu on cancel under `-only-match`, which the socket's `close` and a reader
      that went away run into too.
      Done (nh.59): both close it, Escape still does not. Tested in test/dmenu-persist-test.sh.

### 2. Features for scripted menus (completed 2026-12-10)

- [x] **Persistent dmenu with a control channel.** (p1) [feature] (done 2026-12-04 18:13) Update an open menu instead of closing and reopening it.
      `-persist` writes `accept`/`custom`/`kb-custom-N`, a tab and the `-format`
      output per result and keeps the menu open (filter and highlight kept);
      `-persist-events select` adds highlight changes; `-control-socket PATH`
      takes `message`, `prompt`, `rows N` (+ N rows with `\0` options),
      `select N` and `close` from any process (source/modes/dmenu-control.c).
      Documented in doc/rofi-dmenu.5.markdown; covered by
      test/dmenu-control-test.c and the Xvfb test test/dmenu-persist-test.sh.
- [x] **Control channel: theme command.** (p2) [feature] (done 2026-12-04 18:35) Change theme properties of the open menu, e.g. the cover image.
      `theme <rasi>` over `-control-socket` parses into the live theme and
      redraws the whole view (`rofi_view_queue_full_redraw`; a plain
      `rofi_view_queue_redraw` repaints nothing unless a widget is dirty).
      Colors and images were already read per draw; icon widgets now follow a
      changed `filename` and textboxes a changed `content`/`str`
      (source/widgets/icon.c, textbox.c). Sizes, fonts, padding and the widget
      tree stay fixed. A failed parse is reported on stderr. Tested in
      test/textbox-test.c, test/dmenu-control-test.c and the Xvfb test.
- [x] **Control channel: keep the highlight by info.** (p3) [feature] (done 2026-12-05 00:53) `rows` keeps the highlight by position only.
      After `rows`, the highlight stays on the same index. Keeping it on the
      row with the same `info` (or same text) would follow an item that moved,
      e.g. when a playlist reorders. Also emit a `select` event when the
      highlighted row's content changed under the same index.
      Done in nh.32: source/modes/dmenu.c `dmenu_control_rows()` reloads
      at once (`rofi_view_reload_now()`) and places the highlight with
      `dmenu_rows_follow()`. Tested in test/dmenu-persist-test.sh.
- [x] **Timed refresh in script mode.** (p2) [feature] (done 2026-12-04 18:41) A script asks to be called again after N ms.
      `\0refresh\x1f<ms>` arms a timeout (source/modes/script.c
      `script_mode_refresh`); the rerun gets `ROFI_RETV=4` (3 was already
      kb-delete-entry) and `ROFI_INPUT`, replaces rows/message/prompt and keeps
      the filter and highlight. Each run must ask again. Skipped while another
      mode (or combi) is shown. Tested in test/script-refresh-test.sh.
- [x] **Escapes in rasi strings.** (p2) [bug] (done 2026-12-04 17:28) Two strings on one line merged; quotes could not be escaped reliably.
      The cause was the opposite of a missing quote: lexer/theme-lexer.l `STRING`
      allowed `"` inside, so flex's longest match ran a string to the last quote
      on the line (`a: "x"; b: "y";` gave `a` = `x"; b: "y`), which broke
      one-line `-theme-str` values. A string now ends at the first unescaped
      quote of its kind and `\` escapes any character (`\"`, `\'`, `\\`), so
      markup attributes (`<span foreground=\"red\">`) work. `-dump-theme` and
      `-dump-config` escape strings (`rofi_rasi_escape_string`) so dumps parse
      back. Bare inner quotes (`"say "hi""`) are now a parse error. Covered by
      test/theme-string-test.c; all 253 .rasi files in themes/ and
      ~/.config/rofi parse identically before and after.
- [x] **Hotkeys while the input is empty.** (p2) [feature] (done 2026-12-04 18:49) Plain letters trigger rows without giving up filtering.
      `\0hotkey\x1fk` row option plus `-hotkeys-when-empty accept|select`
      (dmenu) or the `hotkeys-when-empty` mode option (script). The view asks
      the mode through `rofi_view_set_hotkeys()` (per mode; no plugin ABI
      change, so not in combi). Unbound keys filter; `/` starts filtering
      until the filter is emptied. `element-hotkey` shows the key. Tested in
      test/hotkeys-test.sh.
- [x] **Progress bar widget.** (p2) [feature] (done 2026-12-04 19:03) A themeable bar with a value, clickable to seek.
      `progressbar-*` (source/widgets/progressbar.c). The value is the theme
      `value` property, read per draw, so `-theme-str`, the script `theme`
      option and the socket `theme` command all set it (no separate mode
      option). `action` runs a keybinding on click; the fraction goes to
      `-format v` (`p` was taken) and `ROFI_VALUE`, and is cleared by any
      other action. Click only, no drag. Tested in test/progressbar-test.c
      and test/progressbar-test.sh.
- [x] **More mouse actions on widgets.** (p2) [feature] (done 2026-12-04 19:09) Scroll and right/middle click on `button` and `icon` widgets.
      New default mouse actions (include/keyb.h `MOUSE_SECONDARY_DOWN`,
      `MOUSE_MIDDLE_DOWN`, `MOUSE_SCROLL_UP/DOWN`, bound to MouseSecondary,
      MouseMiddle, ScrollUp/Down in the widget scopes) and the theme
      properties `action-secondary`, `action-middle`, `action-scroll-up`,
      `action-scroll-down` on buttons, icons and progressbars
      (source/view.c `widget_run_mouse_action`). The wheel over the rows still
      scrolls the list. Tested in test/mouse-actions-test.sh.
- [x] **Live info panel for the highlighted item.** (p2) [feature] (done 2026-12-04 19:24) Update details as the selection moves, without a reload key.
      Fixed `details` widget (container + `textbox-details`), hidden when
      empty. Content: the hovered button/icon's `details` property or a
      button's full label when cut; else the row's `\0details\x1f<markup>`
      (dmenu/script, via `rofi_view_set_details_source()`); else the row's
      full text when cut (`textbox_is_truncated`: ellipsized, too big, or
      sized past its parent). Refreshed on highlight/hover changes, pointer
      leave, and after the listview draws (`listview_set_drawn_callback`).
      Tested in test/details-test.sh.
- [x] **Breadcrumb header for nested menus.** (p2) [feature] (done 2026-12-04 19:40) An optional title bar showing where the user is in nested menus.
      Fixed `breadcrumb` widget (container + `breadcrumb-box` of `crumb` /
      `crumb-separator` textboxes, last crumb `selected`), hidden when empty,
      rebuilt when the path changes (`rofi_view_set_breadcrumb()` per mode,
      `container_replace()`). Sources: `\0breadcrumb\x1fA\x1fB` (script),
      `-breadcrumb A/B` + `-breadcrumb-delim` and the socket `breadcrumb`
      command (dmenu). Crumb clicks run the widget's action-* and report the
      index via `rofi_set_clicked_index()`. Tested in
      test/breadcrumb-test.sh.
- [x] **Per-row image in the info panel.** (p2) [feature] (done 2026-12-04 19:45) Show a picture for the highlighted row only, not in every row.
      Fixed `preview` icon widget (not `icon-preview`, to keep the icon-*
      prefix generic), hidden when empty. Image from the row option
      `\0preview\x1f<file|icon>` (dmenu/script, `rofi_view_set_preview_source()`)
      or a hovered button/icon's `preview` property; refreshed with the
      details panel. `icon_set_filename()` sets it at runtime. Tested in
      test/preview-test.sh.
- [x] **Adjust a value in place with Left and Right.** (p2) [feature] (done 2026-12-04 20:20) Step a setting without leaving the menu.
      Opacity, amplitude, fps and veil strength are menus of fixed values today. A row option `\0step\x1f1` makes
      Left/Right (and the scroll wheel over the row) emit `step -1`/`step +1` in `-persist-events` mode, or exit with
      a `kb-custom` code and the direction otherwise, without accepting the row; the script answers with `rows` to
      show the new value. Left/Right keep moving the cursor in the entry while it has text.
      Done: `\0step\x1f<size>` (`rofi_view_set_step_source()`), Left/Right
      with an empty entry and the wheel over the row (listview wheel
      callback). kb-custom-18 (down) / kb-custom-19 (up), as there is no
      kb-custom-20; the signed step as the clicked value
      (`rofi_set_clicked_step()`), a `step` event under -persist, and it
      reaches scripts without use-hot-keys. Tested in test/step-test.sh.

- [x] **Color swatches as row icons.** (p2) [feature] (done 2026-12-04 20:09) Draw a color, or a gradient of several, as a row's icon.
      Color pickers (visualizer bar colors, veil tint, lyrics text) show hex codes as text. Let the icon fetcher take
      `\0icon\x1fcolor:#ff7a33` (a filled square or circle, themeable shape) and `color:#3d0c02,#ff7a33` (a gradient
      strip), so a palette reads at a glance. [upstream]
      Done: the icon fetcher draws `color:` names
      (`rofi_icon_fetcher_create_swatch()`, pango color parsing, marked so
      `rofi_icon_fetcher_is_swatch()` lets the icon widget clip a circle for
      `swatch-shape: circle`; `circle`/`square` are new rasi keywords).
      The row icon list keeps a `color:` entry whole (it takes the rest).
      Tested in test/swatch-test.sh.

- [x] **Cover and position for background images.** (p2) [feature] (done 2026-12-04 19:59) `url()` scaled to one side shows only the top-left part of the picture.
      source/theme.c `rofi_theme_get_image_inside` scales a `url(path, height)`
      image to the widget's height and paints it from (0,0) with
      `CAIRO_EXTEND_REPEAT`: a landscape picture in a narrow box shows its
      left edge, and `both` or `none` can show the picture tiled. The
      ~/.config/rofi applets (type-5 picture layouts) work around it by
      cutting each picture to the box size with ImageMagick into a cache
      (theme.bash `applet_image`), which needs the box size worked out from
      the window width and row count in the script. Add `cover` (scale to fill
      both sides, keeping the aspect ratio, crop the rest) and `contain`
      scalings, and a position (`url("x.png", cover, center)` or a
      `background-position` property; translate the pattern matrix), with
      `no-repeat` the default for those. [upstream]
      Done: `url(path, cover|contain[, position])`, position words
      center/top/bottom/left/right (or north/...), stored as a WindowLocation
      in `RofiImage.position` (appended, so offsets stay). cover picks the
      side to scale once the image is loaded; translation by pattern matrix;
      no repeat for cover/contain only. Tested in
      test/background-image-test.sh and test/theme-string-test.c.

- [x] **Prompt that can be narrowed.** (p2) [feature] (done 2026-12-04 19:52) The prompt always takes its full text width and runs past its box.
      source/view.c creates `prompt` with `TB_AUTOWIDTH | TB_AUTOHEIGHT`, so a
      long prompt is never ellipsized or wrapped and a theme `width` does not
      hold it in (`textbox_get_desired_width` returns the text width first).
      The applets' Session prompt overflowed the type-5 picture box; their
      script now splits it at ": " and cuts it with "..." by character count
      (applet.bash `applet_fit_prompt`), which guesses at the font. Honour a
      theme `width` (or a new `max-width`) on the prompt, ellipsizing at the
      end, and let `wrap: true` (as on `textbox-*` widgets) break it over
      lines. [upstream]
      Done: `textbox_get_auto_width()` takes `width`, else the text width
      capped by `max-width`, for all TB_AUTOWIDTH textboxes (ellipsized at
      the end); `wrap` is a theme boolean on every textbox, and the wrapped
      height is measured at the textbox's own width. Tested in
      test/textbox-test.c.
- [x] **Flaky hotkeys test "select" case.** (p3) [test] (done 2026-12-04 20:41) Failed once in a full `just test` run (2026-12-04), passes alone.
      test/hotkeys-test.sh `dmenu_case "select" select 1 t Return` gave empty output with rofi exited, not
      `0` (a lost first key) or a timeout: rofi closed without accepting. Reproduce under load (loop the full
      suite) and check whether Return arrives before the hotkey selection's redraw/grab settles.
      Cause: Xvfb resets when its last client disconnects, and a rofi or
      xdotool connecting during the reset fails ("Failed to open display"),
      so rofi exited with no output. All Xvfb tests now start the server with
      `-noreset`; the same reset had failed the progressbar and
      background-image tests.
- [x] **Disabled rows that can still be highlighted.** (p3) [feature] (done 2026-12-04 20:28) A row that cannot be accepted but shows why.
      `nonselectable` rows are skipped by the cursor, so a button that does not apply now (backdrop's `save preset`
      with nothing changed) can be neither reached nor explained; backdrop fades it with markup and ignores the pick.
      A `\0disabled\x1ftrue` row option: highlightable, drawn with an `element disabled` theme state, refused on
      accept (no exit), its details still shown in the live info panel.
      Done: `DISABLED` row state (`normal.disabled` / `selected.disabled` /
      `alternate.disabled`, as urgent and active are named; a bare
      `element disabled` would not match), dimmed in the default theme.
      dmenu restarts the view on a refused pick, script mode reloads; custom
      keys and steps are refused too. Tested in test/disabled-test.sh.

- [x] **Preview pane for the selected row.** (p3) [feature] (done 2026-12-04 21:29) Show details of the highlighted row, like fzf's --preview.
      A `-preview-cmd 'cmd {info}'` (or `\0preview` per row) whose output fills
      a `textbox-preview` widget, rerun (debounced, cancelled when the selection
      moves on) as the selection changes. Useful for clipboard, file, window and
      song-details lists alike.
      Done: dmenu `-preview-cmd`/`-preview-delay`/`-preview-markup`, script
      `preview-cmd`/`preview-delay`/`preview-markup`; the `preview-text`
      widget (source/view.c `rofi_view_preview_text_refresh`), commands run
      in their own process group (source/preview-command.c) so a kill stops
      their children, ANSI to markup in `rofi_ansi_to_markup()`. Tested in
      test/preview-text-test.sh and test/helper-test.c.
- [x] **Screenshot ready waits for the preview command.** (p3) [feature] (done 2026-12-04 22:09) `-take-screenshot-quit ready` shoots before a `preview-text` command's output arrives.
      source/rofi.c `take_screenshot_ready` waits only for
      `rofi_icon_fetcher_pending()`. Also wait while the view has a preview
      command pending (debounce timer or a run in progress), under the same
      timeout. Only needed once a ~/.config/rofi applet uses `preview-text`
      (candidate: bluetooth, `bluetoothctl info`), so rofi-styles cards don't
      show an empty pane.
      Done: `rofi_view_preview_text_pending()` (debounce timer or a run in
      progress) joins the icon fetcher in source/rofi.c
      `take_screenshot_ready`. Tested in test/screenshot-ready-test.sh.
- [x] **Unchecked wake-pipe writes in the dmenu reader.** (p3) (added 2026-12-04) (done 2026-12-05 01:16) [chore] Release builds warn -Wunused-result four times in source/modes/dmenu.c.
      The input reader thread (`read_input_thread`, upstream code, not
      -persist) wakes the main loop with `write(pd->pipefd2[1], "r"/"q", 1)`
      at dmenu.c:345, 362, 378 and 384 and ignores the result. With
      `--buildtype=release` (`_FORTIFY_SOURCE`) each warns. Wrap them in one
      helper that retries on EINTR and logs other failures (a full pipe is
      harmless: a wake-up is already pending). Reported by the ~/.config/rofi
      session building `just install`.
      Done in nh.33: `rofi_pipe_signal()` (source/helper.c), used by
      source/modes/dmenu.c (also the stop signal in `dmenu_finish`, which
      `g_thread_join` waits on) and source/modes/recursivebrowser.c, which
      had the same four writes. Tested in test/helper-test.c.
- [x] **Details falls back to the highlighted row on hover.** (p3) [feature] (done 2026-12-05 00:53) Hovering a widget without `details` blanks the panel, and the window jumps on the next relayout.
      source/view.c `rofi_view_details_markup()` returns NULL when
      `state->details_hover` is set and has no `details` property (and is not
      a cut-off button), so pointing at a progressbar or crumb empties the
      details line. The empty container is hidden; the next prompt/message
      update relays out and the window shrinks (400x346 to 400x314 in the
      ~/.config/rofi applets) and re-centers, moving widgets from under the
      pointer. Fall back to the highlighted row's details when the hovered
      widget has none (leaving a button does the same already). Optionally
      `details { hide-empty: false; }` to keep the panel's height when
      empty, so a live menu never changes size. Found by the ~/.config/rofi
      session; its workaround gives the bar and breadcrumb a `details` text.
      Done in nh.31: source/view.c `rofi_view_details_markup()` and
      `rofi_view_preview_name()` fall through to the row; `hide-empty` sets
      `details_keep`. Tested in test/details-test.sh.
- [x] **Selection history for dmenu.** (p3) [feature] (added 2026-12-04) (done 2026-12-05 01:44) Rank a dmenu list by what was picked before.
      The run/drun modes keep history, dmenu does not. A `-history NAME` that
      stores picks under the cache dir and sorts (or boosts, with
      `-sorting-method fzf`) frequent and recent entries first; useful for
      genre/tag pickers and the applets.
      Done in nh.34: source/modes/dmenu-history.c (frecency file, keys by
      info else text) and a per-mode rank source in the view
      (`rofi_view_set_rank_source()`, applied in the refilter). Tested in
      test/dmenu-history-test.c and test/dmenu-history-test.sh.
- [x] **Screenshot when the window is ready.** (p3) [feature] (done 2026-12-04 21:04) `-take-screenshot-quit` waits a fixed time, not for images to load.
      `-take-screenshot-quit MS` (source/rofi.c) shoots after a timer, but
      `url()` images and icons load in the icon fetcher's threads, so a short
      timer catches the window without them. ~/.config/rofi's `rofi-styles`
      renders each style in Xvfb with maim after a guessed settle time (250 ms,
      1500 ms for styles with pictures) and still needs retries under load.
      Add a `ready` value (`-take-screenshot-quit ready`): shoot after the
      first redraw that follows the last pending icon fetch (with a timeout),
      writing to `ROFI_PNG_OUTPUT` as now.
      Done: `-take-screenshot-quit ready[:ms]` polls every 50 ms
      (source/rofi.c `take_screenshot_ready`) for no pending fetches
      (`rofi_icon_fetcher_pending()`) and a frame drawn after that
      (`rofi_view_get_frames_drawn()`, counted by both backends); 5000 ms cap
      by default, then a warning and the shot. Tested in
      test/screenshot-ready-test.sh.
- [x] **Change the menu's shape on an open menu.** (p2) [feature] (added 2026-12-05) (done 2026-12-05 08:22) A control-socket command (`layout`, or the
      `theme` command taking these) for what is fixed when the menu opens today: the listview's `columns` and `lines`,
      the element height (`-eh`), `-show-icons` and the `element-icon` size, and a widget's padding, with the window
      resizing to fit. Requested by the backdrop session: its visualizer menus (a 5-column grid of 3-line buttons, a
      pick list of one-line choices, a grid of preset screenshots) each open their own rofi now; one `-persist` rofi
      moving between them needs the grid to change shape as the rows do.
      Done in nh.42 with the next item: the `layout [rasi]` control command
      (decided 2026-12-05: rebuild the widget tree, a new command next to
      `theme`). source/view.c `rofi_view_relayout()`; show-icons and eh come
      from a `configuration` block. Tested in test/dmenu-layout-test.sh.
- [x] **Show or hide a widget on an open menu.** (p2) [feature] (added 2026-12-05) (done 2026-12-05 08:22) A control-socket command that changes
      `mainbox`'s (any box's) children, or a widget's `enabled`, after the menu opens. backdrop's menus each pick one
      banner: `box-banner` (the playing item's picture), the `preview` widget (the highlighted row's picture) or none;
      with the widget list fixed at open, a persistent menu would keep an empty banner or the wrong one.
      Done in nh.42: `layout` rebuilds from `children` and `enabled` too.
- [x] **Rebind kb-custom keys on an open menu.** (p2) [feature] (added 2026-12-05) (done 2026-12-05 08:10) A control-socket command, e.g.
      `keys kb-custom-1=c,kb-custom-2=x` (empty to unbind), so each menu shown in one `-persist` rofi binds its own keys.
      Row `hotkey` options cover a key that picks a row, but backdrop's menus also bind keys that are no row (`Tab`,
      `q`, keys a menu handles itself), as `-kb-custom-1..16` set per menu today.
      Done in nh.41 as `keys name=keys ...` (space-separated, since one
      binding can hold several comma-separated keys): source/keyb.c
      `keyb_rebind()` (any binding; the full set, unnamed ones back to
      startup keys; named keys taken from other bindings; decided
      2026-12-05). Tested in test/mode-test.c and dmenu-persist-test.sh.
- [x] **-persist: exit once stdout's reader is gone.** (p2) [bug] (added 2026-12-05) (done 2026-12-05 08:33) A `-persist` rofi whose reader has
      exited stays open: writing an event to the closed pipe fails quietly (SIGPIPE ignored, the EPIPE dropped), and
      it goes on taking events. Checked on nh.40: `printf 'a\nb\n' | rofi -dmenu -persist ... | head -c0`, then a key,
      leaves the window open. backdrop binds Escape to a kb-custom key in its kept menu, so a backdrop killed with
      SIGKILL leaves a rofi holding the keyboard that only Control+g closes (backdrop closes it on SIGTERM, SIGINT and
      SIGHUP). Exit (status 1, as cancelled) when a write to stdout fails, or when stdout's reader hangs up (poll
      POLLHUP/POLLERR on fd 1 while persisting).
      Done in nh.43: source/modes/dmenu.c watches fd 1 for G_IO_ERR/HUP
      while persisting and checks each event flush; either closes the
      menu as cancelled from an idle callback. Tested in
      test/dmenu-persist-test.sh.
- [x] **-persist-events input: report the typed text.** (p2) [feature] (added 2026-12-08) (done 2026-12-08 16:45) Let a persistent menu's script answer what is typed.
      Upstream #2144 (run a command when the input changes, show its output as
      rows) and #997. With `-persist` and `-control-socket` the script can
      already replace the rows; it lacks the input. An `input` event (a line
      with the filter text, debounced or on each change) would make live
      calculators and remote searches a plain script, with no plugin.
      Done in nh.47 (decided 2026-12-08: debounced, plus -no-filter): view.c
      `rofi_view_set_input_changed_callback()` after each refilter, dmenu
      writes `input<TAB>text` 50 ms after typing pauses (rofi's own refilter
      delay applies only to slow filtering, so dmenu keeps its own timer);
      `rofi_view_set_no_filter()` for `-no-filter`. Tested in
      test/dmenu-persist-test.sh.
- [x] **Script modes that do not block startup.** (p2) [feature] (added 2026-12-08) (done 2026-12-08 16:57) A slow script delays the window, since every mode loads before it shows.
      Upstream #947 and #2287 (lazy load). dmenu reads asynchronously but
      cannot be a tab. webstrand/rofi adds `name:<IN[>OUT]` modes that read rows
      from an open fd on the main loop, appending as they arrive. Options: read
      the script's stdout asynchronously, or load a script mode only when it is
      first shown.
      Done in nh.48 (decided 2026-12-08: async stdout, opt-in
      `script-async`, first run and refresh runs; runs after a selection
      stay synchronous since closing and switch-mode depend on the output):
      source/modes/script.c `script_async_start()` reads on the main loop
      (`g_unix_fd_add`), records parsed by `script_parse_record()` shared
      with the sync path. Tested in test/script-async-test.sh.
- [x] **Run the accepted action after the window is gone.** (p3) [feature] (added 2026-12-08) (done 2026-12-08 17:23) Commands that type into another window lose keys while rofi holds the keyboard.
      Upstream #2276 (`sleep 0.1 && xdotool type ...` is the workaround). A
      hook (or a `-on-entry-accepted` flag) that runs once the window is
      unmapped and the keyboard grab released.
      Done in nh.50 (decided 2026-12-08: an -on-menu-closed hook): view.c
      records the command at each closing quit
      (`rofi_view_take_closed_command()`), rofi.c spawns it after cleanup()
      closed the display. Tested in test/menu-closed-test.sh.
- [x] **Select all, none and invert in -multi-select.** (p3) [feature] (added 2026-12-08) (done 2026-12-08 17:32) Key bindings for the whole list, and rows checked from the start.
      Upstream #666 (select all, invert, deselect), PR #1809 (pre-check rows on
      `-multi-select`; here a `\0selected\x1ftrue` row option would fit the
      fork's other row options). mess110/rofi binds Control+a to select all.
      Done in nh.51 (decided 2026-12-08: shown rows, the `selected` row
      option, Alt+a/Alt+d/Alt+i): keyb.c kb-select-all/none/invert, view.c
      `rofi_view_set_multi_select_handler()`, dmenu's bitset code shared in
      dmenu_selected_*(). Tested in test/multi-select-test.sh.
      nh.53 (decided 2026-12-08): no default keys, since Alt+a/d/i stopped
      rofi when a -kb-custom-N used them (musicman's tag buttons).

### 3. Help format (completed 2026-12-12)

- [x] **Help and completion in help-format v1, with its completion data.** (p2) [feature] (added 2026-12-12) (done 2026-12-12 05:59)
  `rofi`: the "--help format" and its "Completion data" rule in `~/.claude/CLAUDE.md` (settled with
  the musicman and fzf-tab sessions, 2026-12-11/12; fzf-tab's list and previews read it):
  - `--help`, `SUB --help`, `-h` and `help SUB` the same text: line 1 `NAME [SUB] - summary` (at most
    70 characters, no final period), then Usage, Description, Commands, Arguments, Switches,
    Environment, Files, Examples, See also; colored when it can be (CLICOLOR_FORCE, NO_COLOR),
    width from FZF_PREVIEW_COLUMNS/COLUMNS, under 300 ms (timed in the tests), no side effects.
  - A man page and zsh and bash completions from the same spec as the help; a test fails when one
    is missing or out of date.
  - Every completion item has a description and something to preview: subcommands their line-1
    summary and help, switches their Switches entry, literal values (modes, names, fields) a
    one-line summary and a `rofi help TOPIC` page (help-format v1: Usage, Description, Examples;
    an unknown topic exits non-zero). Subcommands and switches in separate completion groups.
  - Fields, where there are any: `FIELD:VALUE` filters (`~FIELD:VALUE` excludes), `FIELD=VALUE`,
    `FIELD=+VALUE`, `FIELD=-VALUE` assign.
  - Examples: 2 to 5 whole commands starting with the tool's name, copyable as typed, each with
    its explanation at indent 6; fzf-tab's examples group offers them as completions.
  - A fork of davatorium/rofi: upstream's own --help layout and completion stay as upstream has them
    where reformatting them would only make merges harder; the fork's own commands and switches
    follow the format in full, and the zsh completion data (descriptions, groups, values) is
    brought in line for every command, in files the fork owns.
  The config's own tools (`rofi-menu`, `rofi-styles`, ...) have their item in ~/.config/rofi/TODO.md.
  When it lands, `~/.shell`'s `ftb_help_preview_commands` (zsh/plugin-configs/fzf-tab.zsh) gets
  `rofi`, so fzf-tab previews their help.
  Done in nh.60: `rofi help [TOPIC]` (source/rofi-help.c, 18 topics: the
  modes and the switches with fixed values), rofi-help(1), and the zsh/bash
  completions generated from those pages; `rofi -help` left as upstream has it.
