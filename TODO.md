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
- [x] **Warn about unknown config options.** (p3) [feature] A misspelled option name was silently ignored.
      `config_parser_warn_unknown_options()` (source/xrmoptions.c), called in
      source/rofi.c once modes are set up, prints a `g_warning` for each config
      option nothing claimed. Skipped: `display-<name>` (script modes not in this
      run) and names also given on the command line (`-show`, `-config`). Stderr
      only, not the error dialog, so options removed in newer versions do not
      block every launch. Covered by test/helper-config-cmdline-parser.c.
- [x] **Broken symlinks shown as plain files.** (p3) [feature] filebrowser and recursivebrowser could not mark dangling links.
      Both modes now set a `broken` flag when a link's target is missing or loops
      (ENOENT/ELOOP), show it with the `emblem-unreadable` icon, and log it with
      `g_debug` instead of a "Failed to stat" warning. The `@name` link marker is
      unchanged. Covered by test/filebrowser-test.c and test/recursivebrowser-test.c.
- [x] **Add a lint recipe.** (p3) [chore] The justfile had no `lint`.
      `just lint` runs clang-analyzer through run-clang-tidy over source/;
      `just format-check` / `just format` apply LLVM style (git clang-format) to C
      lines changed from `upstream/next`. clang-format and clang-tidy come from `uv tool`; cppcheck
      is still not installed, so meson's `cppcheck` target is not used.
- [x] **Lint baseline in upstream code.** (p3) [chore] `just lint` and the build reported four upstream findings.
      source/rofi-icon-fetcher.c included glib.h before config.h, so the
      `GLIB_VERSION_*` limits (glib 2.72) did not apply to it and `G_LOG_DOMAIN`
      was redefined; it now uses the include order upstream fixed elsewhere in
      5cec2fdc. The `security.ArrayBound` report at source/rofi.c:915 (`-e -`
      stdin read) is a false positive, now marked NOLINTNEXTLINE with the reason.
      `just lint` reports 0 findings and the build has no warnings.
- [ ] **Triage in-code TODO/FIXME comments.** (p3) [refactor] 46 TODO/FIXME markers in source/, include/ and lexer/.
      Several are stale questions (source/theme.c:1419 "Why did I write this code?",
      source/theme.c:78 "TODO UPDATE", include/widgets/textbox.h:322). Resolve or
      remove them in small, upstreamable commits.

## 2. Features for scripted menus

Ideas to get more out of rofi as a UI for scripts, from what the musicman
`menu` (rofi -dmenu, a cover/details panel over a grid of buttons) and the
~/.config/rofi applets have to work around today. Checked against this tree:
markup is already stripped before matching under `-markup-rows`, rows already
take `icon`/`meta`/`info`/`nonselectable`/`permanent`, and `icon`/`button`
widgets already run a key binding on click through their `action` property.

- [x] **Persistent dmenu with a control channel.** (p1) [feature] Update an open menu instead of closing and reopening it.
      `-persist` writes `accept`/`custom`/`kb-custom-N`, a tab and the `-format`
      output per result and keeps the menu open (filter and highlight kept);
      `-persist-events select` adds highlight changes; `-control-socket PATH`
      takes `message`, `prompt`, `rows N` (+ N rows with `\0` options),
      `select N` and `close` from any process (source/modes/dmenu-control.c).
      Documented in doc/rofi-dmenu.5.markdown; covered by
      test/dmenu-control-test.c and the Xvfb test test/dmenu-persist-test.sh.
- [x] **Control channel: theme command.** (p2) [feature] Change theme properties of the open menu, e.g. the cover image.
      `theme <rasi>` over `-control-socket` parses into the live theme and
      redraws the whole view (`rofi_view_queue_full_redraw`; a plain
      `rofi_view_queue_redraw` repaints nothing unless a widget is dirty).
      Colors and images were already read per draw; icon widgets now follow a
      changed `filename` and textboxes a changed `content`/`str`
      (source/widgets/icon.c, textbox.c). Sizes, fonts, padding and the widget
      tree stay fixed. A failed parse is reported on stderr. Tested in
      test/textbox-test.c, test/dmenu-control-test.c and the Xvfb test.
- [ ] **Control channel: keep the highlight by info.** (p3) [feature] `rows` keeps the highlight by position only.
      After `rows`, the highlight stays on the same index. Keeping it on the
      row with the same `info` (or same text) would follow an item that moved,
      e.g. when a playlist reorders. Also emit a `select` event when the
      highlighted row's content changed under the same index.
- [x] **Timed refresh in script mode.** (p2) [feature] A script asks to be called again after N ms.
      `\0refresh\x1f<ms>` arms a timeout (source/modes/script.c
      `script_mode_refresh`); the rerun gets `ROFI_RETV=4` (3 was already
      kb-delete-entry) and `ROFI_INPUT`, replaces rows/message/prompt and keeps
      the filter and highlight. Each run must ask again. Skipped while another
      mode (or combi) is shown. Tested in test/script-refresh-test.sh.
- [x] **Escapes in rasi strings.** (p2) [bug] Two strings on one line merged; quotes could not be escaped reliably.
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
- [x] **Hotkeys while the input is empty.** (p2) [feature] Plain letters trigger rows without giving up filtering.
      `\0hotkey\x1fk` row option plus `-hotkeys-when-empty accept|select`
      (dmenu) or the `hotkeys-when-empty` mode option (script). The view asks
      the mode through `rofi_view_set_hotkeys()` (per mode; no plugin ABI
      change, so not in combi). Unbound keys filter; `/` starts filtering
      until the filter is emptied. `element-hotkey` shows the key. Tested in
      test/hotkeys-test.sh.
- [x] **Progress bar widget.** (p2) [feature] A themeable bar with a value, clickable to seek.
      `progressbar-*` (source/widgets/progressbar.c). The value is the theme
      `value` property, read per draw, so `-theme-str`, the script `theme`
      option and the socket `theme` command all set it (no separate mode
      option). `action` runs a keybinding on click; the fraction goes to
      `-format v` (`p` was taken) and `ROFI_VALUE`, and is cleared by any
      other action. Click only, no drag. Tested in test/progressbar-test.c
      and test/progressbar-test.sh.
- [x] **More mouse actions on widgets.** (p2) [feature] Scroll and right/middle click on `button` and `icon` widgets.
      New default mouse actions (include/keyb.h `MOUSE_SECONDARY_DOWN`,
      `MOUSE_MIDDLE_DOWN`, `MOUSE_SCROLL_UP/DOWN`, bound to MouseSecondary,
      MouseMiddle, ScrollUp/Down in the widget scopes) and the theme
      properties `action-secondary`, `action-middle`, `action-scroll-up`,
      `action-scroll-down` on buttons, icons and progressbars
      (source/view.c `widget_run_mouse_action`). The wheel over the rows still
      scrolls the list. Tested in test/mouse-actions-test.sh.
- [ ] **Live info panel for the highlighted item.** (p2) [feature] Update details as the selection moves, without a reload key.
      Moving through buttons or rows (keys, mouse wheel, hover) should refresh an
      info panel for the highlighted entry: e.g. the backdrop visualization
      presets now need `i` pressed to reload the presets and load their details.
      The panel should also show the full label of a button or row whose text is
      truncated (ellipsized) in the list. Today `-on-selection-changed` only runs
      a command; it cannot change the open menu. Options: per-row details given
      up front (`\0details\x1f<markup>`) shown in a `textbox-details` widget
      without running anything, falling back to the full row text when it is
      ellipsized; or a command run on selection change whose output fills the
      widget (see the preview pane below). Scripted menus can already do this
      with dmenu `-persist-events select` plus `message` over `-control-socket`;
      what remains is a no-script path (per-row details) and the full label of
      a truncated row or button.
- [ ] **Breadcrumb header for nested menus.** (p2) [feature] An optional title bar showing where the user is in nested menus.
      Scripted menus that open submenus (applets, musicman) have no way to show
      the path, e.g. `Music > Genres > Jazz`. Add an optional header widget
      (`textbox-breadcrumb`, hidden unless set) filled from a mode option
      (`\0breadcrumb\x1fMusic\x1fGenres\x1fJazz`) in script mode and a
      `-breadcrumb` flag for dmenu, styled per crumb and separator in the theme.
      Clicking a crumb could exit with a `kb-custom` code and the crumb's index,
      so the script can jump back up. A dmenu script can already show one: a
      `textbox-crumb` in its theme, updated with `theme textbox-crumb {
      content: "..."; }` over `-control-socket`; what remains is script mode,
      per-crumb styling and clickable crumbs.
- [ ] **Per-row image in the info panel.** (p2) [feature] Show a picture for the highlighted row only, not in every row.
      The backdrop visualizer menu wants preset screenshots in the info panel as each preset is highlighted, with
      plain text buttons in the grid (today it loads every screenshot into the buttons, or one after `i`). A row option
      `\0preview\x1f/path/to.png` shown in a theme widget (`icon-preview`, hidden when the row has none) as the
      highlight moves; goes with the live info panel above and needs the icon widget to take a new file at runtime
      (see the control channel theme command).
- [ ] **Adjust a value in place with Left and Right.** (p2) [feature] Step a setting without leaving the menu.
      Opacity, amplitude, fps and veil strength are menus of fixed values today. A row option `\0step\x1f1` makes
      Left/Right (and the scroll wheel over the row) emit `step -1`/`step +1` in `-persist-events` mode, or exit with
      a `kb-custom` code and the direction otherwise, without accepting the row; the script answers with `rows` to
      show the new value. Left/Right keep moving the cursor in the entry while it has text.
- [ ] **Color swatches as row icons.** (p2) [feature] Draw a color, or a gradient of several, as a row's icon.
      Color pickers (visualizer bar colors, veil tint, lyrics text) show hex codes as text. Let the icon fetcher take
      `\0icon\x1fcolor:#ff7a33` (a filled square or circle, themeable shape) and `color:#3d0c02,#ff7a33` (a gradient
      strip), so a palette reads at a glance. [upstream]
- [ ] **Cover and position for background images.** (p2) [feature] `url()` scaled to one side shows only the top-left part of the picture.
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
- [ ] **Prompt that can be narrowed.** (p2) [feature] The prompt always takes its full text width and runs past its box.
      source/view.c creates `prompt` with `TB_AUTOWIDTH | TB_AUTOHEIGHT`, so a
      long prompt is never ellipsized or wrapped and a theme `width` does not
      hold it in (`textbox_get_desired_width` returns the text width first).
      The applets' Session prompt overflowed the type-5 picture box; their
      script now splits it at ": " and cuts it with "..." by character count
      (applet.bash `applet_fit_prompt`), which guesses at the font. Honour a
      theme `width` (or a new `max-width`) on the prompt, ellipsizing at the
      end, and let `wrap: true` (as on `textbox-*` widgets) break it over
      lines. [upstream]
- [ ] **Disabled rows that can still be highlighted.** (p3) [feature] A row that cannot be accepted but shows why.
      `nonselectable` rows are skipped by the cursor, so a button that does not apply now (backdrop's `save preset`
      with nothing changed) can be neither reached nor explained; backdrop fades it with markup and ignores the pick.
      A `\0disabled\x1ftrue` row option: highlightable, drawn with an `element disabled` theme state, refused on
      accept (no exit), its details still shown in the live info panel.
- [ ] **Preview pane for the selected row.** (p3) [feature] Show details of the highlighted row, like fzf's --preview.
      A `-preview-cmd 'cmd {info}'` (or `\0preview` per row) whose output fills
      a `textbox-preview` widget, rerun (debounced, cancelled when the selection
      moves on) as the selection changes. Useful for clipboard, file, window and
      song-details lists alike.
- [ ] **Selection history for dmenu.** (p3) [feature] Rank a dmenu list by what was picked before.
      The run/drun modes keep history, dmenu does not. A `-history NAME` that
      stores picks under the cache dir and sorts (or boosts, with
      `-sorting-method fzf`) frequent and recent entries first; useful for
      genre/tag pickers and the applets.
- [ ] **Screenshot when the window is ready.** (p3) [feature] `-take-screenshot-quit` waits a fixed time, not for images to load.
      `-take-screenshot-quit MS` (source/rofi.c) shoots after a timer, but
      `url()` images and icons load in the icon fetcher's threads, so a short
      timer catches the window without them. ~/.config/rofi's `rofi-styles`
      renders each style in Xvfb with maim after a guessed settle time (250 ms,
      1500 ms for styles with pictures) and still needs retries under load.
      Add a `ready` value (`-take-screenshot-quit ready`): shoot after the
      first redraw that follows the last pending icon fetch (with a timeout),
      writing to `ROFI_PNG_OUTPUT` as now.
