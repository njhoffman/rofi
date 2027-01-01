# TODO

Open work for the njhoffman/rofi fork. Items marked [upstream] are worth
sending to davatorium/rofi as a PR.

Reviewed: 2026-12-31

## Scrolling and scrollbar

- [x] **Rows out of sight after `rows` and `select` on a scrolled menu.** (p1) [bug] (added 2026-12-31) (done 2026-12-31 18:14) with `-scroll-method 2` the new menu scrolls for the old menu's highlight first, and `select` then moves it only as far as it must
  Reproduced (Xvfb, nh.61): 12 rows, 4 in sight, highlight on row 9; `rows 12` + `select 2` shows rows 2-5, rows 0 and 1
  hidden, where a fresh menu with `-selected-row 2` shows 0-3. The same after `layout`. backdrop sends this on every
  return to a menu. Cause: `rofi_view_refilter_real()` (source/view.c) ends in `rofi_view_update()`, which draws at
  once, so `scroll_edge()` stores a `last_offset` for the old position before `select` is read. Fix: a listview scroll
  reset when `rows` brings another menu (see the next item), the offset then worked out from the top at the next draw.
- [x] **A submenu opens at the old menu's position.** (p1) [bug] (added 2026-12-31) (done 2026-12-31 18:14) `rows` without `select` keeps the highlight's position when no new row matches by `info` or text, so a new menu opens scrolled down
  Reproduced: highlight on row 9, `rows 12` of another menu: highlight on 9, rows 6-9 shown (per page: 8-11). backdrop
  sends no `select` the first time a submenu opens. `dmenu_rows_follow()` (source/modes/dmenu.c); documented in
  rofi-dmenu(5), and right for a relabelled row, so it needs a rule for "another menu" (none of the new rows has the
  `info` or text of an old one), which then starts at row 0, scrolled to the top.
- [x] **A menu taller than the monitor runs off the screen.** (p1) [bug] (added 2026-12-31) (done 2026-12-31 18:14) the input bar, the first and the last rows are out of sight, with no scrollbar and no scrolling to them
  Reproduced on X11: 40 rows with `lines: 40` on 1024x768 shows rows 10-28; End changes nothing in sight.
  `xcb_rofi_view_calculate_window_height()` never limits the height, so nh.61's changelog ("those a window too tall for
  the screen does") holds only when something else shrinks the window. Fix: limit to the monitor's height; the listview
  then gets fewer `max_rows` and scrolls. Wayland's calculation to be checked the same way.
- [x] **Scrollbar clicks are upside down in a `reverse` list.** (p2) [bug] (added 2026-12-31) (done 2026-12-31 18:44) a click at the top of the bar selects the first rows, which are at the bottom
  Reproduced with methods 0 and 2: a reverse list gives the same rows as a forward one. `listview_draw()` mirrors the
  handle, `scrollbar_scroll_get_line()` (source/widgets/scrollbar.c) does not mirror the click.
- [x] **Scrollbar handle ignores the bar's padding.** (p2) [bug] (added 2026-12-31) (done 2026-12-31 18:44) with `handle-rounded-corners` it is drawn from the top edge and stops short of the end
  `scrollbar_draw()`: the rounded branch leaves out `widget_padding_get_top()`; the by-position length uses `wid->h`
  where the range uses the height inside the padding. `scrollbar_scroll_get_line()` takes off only the top border, so
  clicks are off by the padding too. backdrop's bar is rounded (no padding, so not hit today).
- [x] **Scrollbar handle shrinks to 2px in long lists.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:44) 3000 rows leave a line one can hardly see or grab, and the minimum can push it past the bar's end
  Give it a minimum length (the bar's width, or a `handle-min-length` property) and map the position over what is left.
- [x] **Switching modes keeps the highlight's position.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:14) row 9 of one mode opens the next one at row 9, scrolled down
  Reproduced with two script modes. Same rule as for another menu's `rows`; `rofi_view_switch_mode()` also serves the
  socket's `prompt`, which must keep the highlight.
- [x] **Page up in a horizontal list sends no selection change.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:52) `-on-selection-changed` and `select` events miss it
  Read, not run: the BARVIEW branch of `listview_nav_page_prev_int()` returns before `sc_callback`; page down calls it.
- [x] **Rows of context at the edge.** (p3) [feature] (added 2026-12-31) (done 2026-12-31 19:12) a listview property (say `scroll-margin: 1`) for method 2: scroll before the highlight reaches the last row in sight, so what comes next shows
- [x] **The wheel scrolls the view.** (p3) [feature] (added 2026-12-31) (done 2026-12-31 19:12) the wheel and a drag on the bar move the highlight today; an option to move only the rows in sight until the next key

- [x] **Script mode: `new-selection` in a new menu keeps the old scroll position.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:52) with `keep-selection` and `-scroll-method 2`, a script's submenu can open with the rows above the selected one out of sight
  Read, not run. `script_mode_result()` (source/modes/script.c) replaces the rows without `rofi_view_restart_list()`,
  which the control socket's `rows` calls since nh.62 when none of the rows was there before. Share that check.

## View and drawing

- [x] **One draw per batch of socket commands.** (p3) [perf] (added 2026-12-31) (done 2026-12-31 19:12) a submenu change (prompt, theme, layout, rows, select) draws the whole window 4 times for 1 repaint
  Counted in the debug log. Each refilter draws at once rather than leaving it to the queued repaint. Dropping that draw
  needs `listview_find_mouse_target()` and the other `req_elements - last_offset` users guarded: the offset can then be
  past the new rows and the subtraction wraps.
- [x] **A click made in one instant can be lost on X11.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:52) `xdotool mousemove X Y click 1` on a menu just opened does nothing now and then; a click held 50 ms always works
  nh.61 too: 1 of 30, more in a slow (ASan) build. On the scrollbar the press was handled and the release not. No
  mouse clicks that fast, but scripts and tests do. Look at the release in source/xcb/display.c and libnkutils.
- [x] **Leak in rows with nested boxes.** (p3) [bug] (added 2026-12-31) (done 2026-12-31 18:52) `listview_add_widget()` never frees the `children` list of a box inside `element`, once per row made

## Tests, docs and CI

- [x] **No test drives the listview's scrolling.** (p2) [test] (added 2026-12-31) (done 2026-12-31 18:14) only `listview_edge_first()` is tested; the bugs above all pass the suite
  A test/scroll-test.sh in Xvfb, as test/dmenu-persist-test.sh: which rows are in sight after `rows`, `select`,
  `layout`, a mode switch, and in a window too tall; clicks on the bar, forward and reverse.
- [x] **Merge upstream's 3 new commits.** (p2) [chore] (added 2026-12-31) (done 2026-12-31 18:52) 26b115aa (deleting ssh history entries), 34fa7aa3 (hwb colors), 6c2580bc (`-dump-theme` doubles)
- [x] **`just lint` has a finding.** (p3) [chore] (added 2026-12-31) (done 2026-12-31 18:44) dead store to `handle`, source/widgets/scrollbar.c:200 (from nh.61); 0 expected
- [x] **`scrollbar-width` is documented but never read.** (p3) [docs] (added 2026-12-31) (done 2026-12-31 18:52) rofi-theme(5) lists it for the listview and themes/fancy2.rasi sets it; the width is the scrollbar's `handle-width`

## Completed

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
