# Changelog

Changes in the njhoffman/rofi fork, on top of upstream
[davatorium/rofi](https://github.com/davatorium/rofi). Upstream's own history
is in `Changelog`. Fork versions are upstream's version plus `+nh.N`.

## [Unreleased]

## [2.1.2-dev+nh.66] - 2027-01-01

### Fixed

- A `preview` (or icon) with `squared: false` has its picture's shape from the
  first time on. It asked for a square until the picture had been drawn once,
  so the window was taller the first time than after, and the window did not
  follow from one shape to another. For one height for pictures of any shape,
  leave `squared` on: they are drawn to fit.

## [2.1.2-dev+nh.65] - 2027-01-01

### Fixed

- The window follows the `preview`, `details` and `preview-text` widgets: it
  shrinks when the highlighted row has none, and grows again for one that
  does. It kept the height it opened with, or grew for a picture loaded for
  the first time and stayed so. The same for a `breadcrumb` shown or removed
  over the control socket. `hide-empty: false` keeps one height for all rows,
  as before.
- `just` recipes work again after the checkout moved: a build directory made for
  another path is made again, with its options.

## [2.1.2-dev+nh.64] - 2026-12-31

### Added

- `-scroll-wheel-lines N` (`scroll-wheel-lines: 3;` in the configuration): the
  wheel scrolls the list by N rows and leaves the highlight, and so does the
  scrollbar. The next key brings the highlight back in sight. 0, the default,
  moves the highlight as before.
- `scroll-margin` for the theme's `listview`: with `-scroll-method 2`, rows to
  keep in sight past the highlight. 0 by default.

### Changed

- Commands sent together on the control socket are drawn once, not after each
  one: opening a submenu drew the window up to 6 times.
- Merged upstream: deleting ssh history entries works (#2382), hwb colors whose
  whiteness and blackness sum to 100% or more (#2386), `-dump-theme` keeps the
  value of doubles (#2387).

### Fixed

- On X11 a click or key could do nothing until the next event, a move of the
  pointer say, when it came while rofi was talking to the X server.
- A script's submenu opened with `new-selection` shows its first rows, as
  `-dmenu` submenus do since nh.62.
- Page up in a horizontal list reports the row it goes to
  (`-on-selection-changed`, `select` events).
- A memory leak for each row with a box inside `element`.

### Removed

- `scrollbar-width` from rofi-theme(5): it was never read. The width is the
  scrollbar's `handle-width`.

## [2.1.2-dev+nh.63] - 2026-12-31

### Changed

- The scrollbar's handle is at least as long as the bar is wide: with
  thousands of rows it was a line of 2 pixels.

### Fixed

- A click or drag on the scrollbar of a `reverse` list goes to the rows at
  that end of the list. It went to the ones at the other end.
- The scrollbar's handle stays inside the bar's `padding` and reaches both its
  ends, also with `handle-rounded-corners`, and clicks match where it is drawn.

## [2.1.2-dev+nh.62] - 2026-12-31

### Added

- `-max-window-height` (`max-window-height: 90;` in the configuration): the
  most of the monitor's height a window takes, in percent, 90 by default; 0 is
  no limit. A `height` in the theme and `fullscreen` are not limited.

### Changed

- The control socket's `rows` starts at the first row, scrolled to the top,
  when none of the new rows was there before (by `info` for rows that have
  one, else by text): they are another menu's. The highlight kept its position
  there, so a submenu opened scrolled down.
- Switching modes starts the next mode at its first row, not at the position
  the last one was at.

### Fixed

- `select` after another menu's `rows` no longer leaves the rows above it out
  of sight: the list scrolled for the old menu's highlight first.
- A menu with more rows than fit the monitor no longer runs off its top and
  bottom: it shows the rows that fit and scrolls.

## [2.1.2-dev+nh.61] - 2026-12-12

### Added

- `-scroll-method 2` (edge): the list moves one row at a time, and only when
  the highlight passes the first or last row shown. With 4 rows and 3 in
  sight, going down from the third row brings the fourth into the third's
  place instead of turning a page. In a grid packed column by column it moves
  a column at a time.
- With it, the scrollbar's handle is drawn to scale: its length is the rows in
  sight against all of them, its place where they are; a click on the bar
  selects the first item of the row under it. A scrollbar the theme turns on
  shows only while rows are out of sight: those the theme's lines leave out, or
  those a window too tall for the screen does.

## [2.1.2-dev+nh.60] - 2026-12-12

### Added

- `rofi help [TOPIC]`: a page about each mode (`rofi help drun`) and about
  each switch with a fixed set of values (`rofi help matching`, `location`,
  `theme`, ...), in help-format v1, colored on a terminal (`CLICOLOR_FORCE`,
  `NO_COLOR`), wrapped to `FZF_PREVIEW_COLUMNS` or `COLUMNS`. It reads no
  configuration and needs no display. `rofi -help` keeps upstream's layout.
- A `rofi-help(1)` man page of those pages, installed with the completions.
- The zsh completion describes every value it offers and groups them: the
  `help` command and its topics, the options, the modes of `-show`, `-modes`
  and `-combi-modes`, and the values of `-matching`, `-sorting-method`,
  `-location` and the others, each with its one-line summary. `-theme`
  completes the theme names in rofi's theme directories as well as files.
  bash completes `help`, its topics and theme names too.

### Fixed

- The completions offer `-theme`, `-theme-str`, `-rasi-validate` and
  `-take-screenshot-quit`, which `rofi -help` does not list.

## [2.1.2-dev+nh.59] - 2026-12-10

### Fixed

- A theme variable changed on an open menu (`theme * { accent: #f00; }` over
  the control socket, or `layout`, or a script mode's `theme`) reaches every
  property that uses it. They lost their value, and rofi read freed memory.
- `font` and `password-mask` changed on an open menu no longer leave rofi
  reading freed memory.
- The control socket's `close` closes an `-only-match` menu, and so does its
  reader going away. The menu stayed open; Escape still does not close it.
- X11 input methods (XIM): no crash when the input method connects while no
  menu is open, or in a menu without an entry.

## [2.1.2-dev+nh.58] - 2026-12-10

### Added

- Wayland: `kb-secondary-copy` copies the highlighted row to the clipboard.
  As on X11, the clipboard holds it until rofi closes.

### Fixed

- Wayland: the window follows the monitor when it is turned, scaled or
  resized, or when the window moves to another one, while rofi is open. Its
  size was read once, at the start.
- Wayland: `@media` in themes sees the monitor's size (with several monitors,
  that of the one named with `-m`). It saw 0 by 0.
- Wayland: a held key stops repeating when the window loses the keyboard.
- `-take-screenshot-quit ready:MS` counts its time from when the menu is
  there. A short time on a slow start took no screenshot.

## [2.1.2-dev+nh.57] - 2026-12-10

### Added

- Control socket command `multi on|off`: turn `-multi-select` on or off in
  an open menu, so a menu kept open with `-persist` can become one that takes
  several rows.
- dmenu `-persist` with `-multi-select`: `accepted<TAB>N` after the N lines of
  an `accept` (or `custom`), to tell one accept of two rows from two accepts.
- `just test-asan`, and a CI job: the tests under ASan and UBSan.

### Changed

- A newline in a `-persist` or `-persist-events` line's `-format` output is
  written as a space: a row with one, read with another `-sep`, could forge
  an event.
- A widget listed twice in the layout, or a box that holds itself, is
  reported and skipped. It ended rofi, also over the control socket's
  `layout`.

### Fixed

- `kb-select-1` to `kb-select-9` (Super+1 to Super+9) pick a row again. Since
  nh.51 they did nothing, or flipped every check with `-multi-select`.
- A crash after the breadcrumb changed with the pointer on one of its crumbs.
- Control socket commands act on the menu when an error dialog covers it.
  They acted on the dialog: some crashed rofi, and `close` left the menu open.
- A crash when the command of `-on-entry-accepted` or `-on-menu-canceled`
  could not be run in dmenu mode.
- A crash on clicking a button in a menu without rows. Under `-persist` it
  now writes its `kb-custom-N` event also without an `entry` widget.
- A `-control-socket` path over 107 bytes is refused. The socket got a
  shortened name, open to other users and never removed. The socket is
  also never open to others while it is being made.
- `-on-menu-closed` reports `cancel` for a `-persist` menu ended by a signal
  after an accept, and keeps its result when an error dialog follows.
- Input still arriving on stdin no longer joins the rows of the control
  socket's `rows`.
- `rows` with `selected` rows shows how many are checked.

## [2.1.2-dev+nh.56] - 2026-12-10

### Added

- dmenu `-keys-when-empty`: key bindings on plain characters (`-kb-row-down
  j`, `-kb-custom-1 e`) act while the filter is empty; `/` starts filtering
  and Escape or emptying the filter brings the keys back.
- `kb-custom-20` to `kb-custom-30`, bound to nothing by default. In dmenu
  they exit with 29 to 39.

## [2.1.2-dev+nh.55] - 2026-12-10

### Fixed

- A flash ends when the control socket's `rows` draws another menu, instead
  of moving to whatever row is at its position there. It goes on on the row
  with the same `info`; for a row without `info`, the one with the same text,
  else the one at its position among as many rows.

## [2.1.2-dev+nh.54] - 2026-12-10

### Added

- dmenu `-persist`: an accepted row flashes and fades out, to show it was
  taken while the menu stays open. The theme sets the color (`element {
  flash-color }`, default its `text-color`) and the length (`listview {
  flash-duration }` in ms, default 350, 0 for none).
- Control socket command `flash N`: flash a row picked another way, such as
  by a `kb-custom-N` key.

## [2.1.2-dev+nh.53] - 2026-12-08

### Fixed

- `kb-select-all`, `kb-select-none` and `kb-select-invert` (nh.51) have no
  keys by default. Their Alt+a, Alt+d and Alt+i defaults clashed with any
  other binding on those keys (a `-kb-custom-N Alt+a`, as musicman's pinned
  tag buttons use), and rofi then stopped with "Binding is already bound".
  Bind them in the configuration, e.g. `kb-select-all: "Alt+a";`.

## [2.1.2-dev+nh.52] - 2026-12-08

### Added

- Shell completions for bash, zsh and fish (`completions/`), installed to
  `share/bash-completion/completions/rofi`, `share/zsh/site-functions/_rofi`
  and `share/fish/vendor_completions.d/rofi.fish`. They cover every option
  `rofi -help` lists, with values for modes, sorting and matching methods,
  `-persist-events`, layers and files. `just completions` regenerates them
  from `completions/generate.py`; the completions test fails when they fall
  behind `-help`.

## [2.1.2-dev+nh.51] - 2026-12-08

### Added

- dmenu `-multi-select`: `kb-select-all` (Alt+a) and `kb-select-invert`
  (Alt+i) check or flip every row the filter shows, and `kb-select-none`
  (Alt+d) unchecks every row.
- Row option `selected`: a row checked from the start under
  `-multi-select`, also for rows sent with the control socket's `rows`.

## [2.1.2-dev+nh.50] - 2026-12-08

### Added

- `-on-menu-closed`: a command run once rofi's window is gone and the
  keyboard released, so it can type into or focus another window. It gets
  `{result}` (`accept`, `custom`, `kb-custom-N` or `cancel`), `{entry}` and
  `{input}`.

## [2.1.2-dev+nh.49] - 2026-12-08

### Added

- `-sorting-method prefix` (with `-sort`): rows that start with the typed
  text come first, then the other matching rows, each group in the order the
  rows were given, so a menu fed most-recent-first keeps that order.

## [2.1.2-dev+nh.48] - 2026-12-08

### Added

- `-script-async` (config `script-async`, off by default): script modes no
  longer hold up the window. The first run's rows are added as they arrive,
  and `refresh` runs are read while the menu keeps working, their rows
  replacing the old ones when the script exits. A `theme` line read after
  the window is shown rebuilds it. Runs after a selection still wait for the
  script.

## [2.1.2-dev+nh.47] - 2026-12-08

### Added

- dmenu `-persist-events input`: writes `input<TAB>text` when the typed
  text changes, once typing pauses for 50 ms, so a script can answer what
  is typed (a calculator, a remote search) with `rows` on the control socket.
- dmenu `-no-filter`: show every row whatever is typed (rofi does no
  matching, also for `-dump`), for menus whose script picks the rows itself.

## [2.1.2-dev+nh.46] - 2026-12-08

### Fixed

- Upstream merge (c68ff753): a memory leak when looking up a theme file
  given with its extension.

## [2.1.2-dev+nh.45] - 2026-12-08

### Fixed

- Script mode `new-selection` (and `keep-selection`, and the timed
  `refresh`) highlights the asked-for row of the new rows. It was looked up
  in the rows still shown, so going back from a short submenu to a row past
  its end highlighted the first row.
- dmenu control socket `select N` on a row the filter hides highlights it
  once the filter shows it, instead of the first row shown; moving the
  highlight first drops the request.

## [2.1.2-dev+nh.44] - 2026-12-08

### Fixed

- `-on-*` commands: `{entry}`, `{input}`, `{mode}`, `{previous}`, `{error}`
  and `{path}` reach the command whole, as one argument, whatever they hold.
  They were pasted in before the command was split, so a row `two words`
  arrived as two arguments, quotes and backslashes were dropped, and a row
  with a lone `'` showed "Failed to parse" and never ran the command. The
  command is now split first and each pattern replaced inside its argument.
- `-on-menu-canceled` is run directly like the other `-on-*` commands,
  no longer through `run-command`.

## [2.1.2-dev+nh.43] - 2026-12-05

### Fixed

- `-persist` closes the menu (exit code 1) when stdout's reader exits or is
  killed, or a write to stdout fails, instead of staying open with nobody
  reading its events (and holding the keyboard).

## [2.1.2-dev+nh.42] - 2026-12-05

### Added

- `-control-socket` command `layout [rasi]`: applies a theme string and
  rebuilds the open menu's widgets from the theme, so the listview's
  columns and lines, sizes, padding, a box's `children`, a widget's
  `enabled` and `configuration` options such as `show-icons` and `eh`
  change on an open menu; the window resizes to fit. Rows, typed text and
  the highlighted row stay, and the rebuild sends no `select` event.

## [2.1.2-dev+nh.41] - 2026-12-05

### Added

- `-control-socket` command `keys name=keys ...`: rebind keys on an open
  menu, e.g. `keys kb-custom-1=Tab kb-custom-2=q`. Each command is the full
  set (unnamed bindings return to their startup keys, `keys` alone restores
  all); a key named is taken from the binding that had it; a bad spec is
  reported and changes nothing.

## [2.1.2-dev+nh.40] - 2026-12-05

### Fixed

- rofi-theme(5): with `squared: false`, an icon's (and the preview
  widget's) `size` is documented as the image's longer side, and the image
  as drawn to fit the room the layout gives the widget.

## [2.1.2-dev+nh.39] - 2026-12-05

### Added

- The `preview` widget's own `preview` property is a fallback image, shown
  when the highlighted row has no preview (or there are no rows), so the
  widget no longer disappears and the window keeps its size.
- `preview { hide-empty: false; }` keeps the widget's room when there is no
  image at all.

## [2.1.2-dev+nh.38] - 2026-12-05

### Changed

- `-on-entry-accepted` also runs for custom input (`kb-accept-custom`, or
  Enter with no row left), with the typed text as `{entry}`; a new
  `{input}` placeholder gives the typed text for rows and custom input
  alike. Custom input with nothing typed runs nothing.

## [2.1.2-dev+nh.37] - 2026-12-05

### Changed

- `-on-mode-changed` gets the new mode's name as `{mode}` and the one left
  as `{previous}`. It now runs when the menu has switched to another mode
  (including a switch a mode asks for), not when a mode key leaves the same
  mode in place (a single mode, completion reloading it).

## [2.1.2-dev+nh.36] - 2026-12-05

### Fixed

- dmenu `-control-socket`: the socket file is now removed when rofi is
  ended by SIGTERM, SIGINT or SIGHUP, not only when the menu closes; it was
  left in place (e.g. `$XDG_RUNTIME_DIR/rofi-applet.*` from killed applets).
  SIGTERM and SIGHUP now quit through the main loop, with the same exit
  status (128 + signal) a kill gave before.

## [2.1.2-dev+nh.35] - 2026-12-05

### Fixed

- drun: `%i` in an Exec line now gives `--icon` and the entry's Icon when
  rofi launches the entry itself (`gio-launch: false`, or GIO failing); it
  always expanded to nothing.
- `ignored-prefixes`: every prefix is now checked on every history write;
  the first write cut the setting at the first `;`. An empty prefix (a
  trailing `;`) no longer ignores everything.
- `-dump-theme` no longer merges padding sides that use different `calc()`
  expressions into one value.

## [2.1.2-dev+nh.34] - 2026-12-05

### Added

- dmenu `-history NAME`: rows picked in earlier runs rank first (the most
  and most recently picked first; scores halve every 30 days), with an
  empty filter and among the matches while filtering (with `-sort`, among
  equal matches). A row is known by its `info` option, else its text. Picks
  are kept in `rofi-dmenu-history-NAME` in the cache directory, capped by
  `-max-history-size`; `-disable-history` turns it off.

## [2.1.2-dev+nh.33] - 2026-12-05

### Fixed

- Release builds (`just install`) no longer warn `-Wunused-result` for the
  wake-up pipe writes of the dmenu input reader and the recursive file
  browser: the writes retry on EINTR and log any other failure, which would
  otherwise lose rows or hang dmenu's exit waiting for the reader thread.

## [2.1.2-dev+nh.32] - 2026-12-05

### Changed

- The control socket's `rows` keeps the highlight on the row it was on: the
  shown row with the same `info`, else the same text, else the same
  position. A `-persist-events select` event is written when the highlighted
  row is another one or changed; rows sent again unchanged write nothing.

## [2.1.2-dev+nh.31] - 2026-12-05

### Changed

- Hovering a button or icon without a `details` (or `preview`) property
  leaves the highlighted row's details (and preview image) in place instead
  of emptying the panel, so the window no longer shrinks and moves widgets
  from under the pointer.

### Added

- `details { hide-empty: false; }` keeps the details panel shown when it
  has nothing to show, so a live menu keeps its size.

## [2.1.2-dev+nh.30] - 2026-12-04

### Changed

- `-take-screenshot-quit ready` also waits for the `preview-text` command's
  output, under the same timeout, so a screenshot no longer shows an empty
  preview pane.

## [2.1.2-dev+nh.29] - 2026-12-04

### Fixed

- Row hotkeys (`-hotkeys-when-empty`, the script `hotkeys-when-empty`
  option) did nothing in layouts without an `entry` widget.

## [2.1.2-dev+nh.28] - 2026-12-04

### Added

- A `preview-text` widget filled by a command run for the highlighted row,
  like fzf's `--preview`: dmenu `-preview-cmd 'cmd {s}'` (with `{i}`,
  `{info}` and `{q}`), `-preview-delay` and `-preview-markup`, and the script
  mode options `preview-cmd`, `preview-delay` and `preview-markup`. Terminal
  colors show; the command runs once the highlight settles, one still running
  is killed when it moves on, outputs are cached, and the wheel scrolls it.
- Containers (`message`, `details`, `preview-text`, ...) take a `width`.

## [2.1.2-dev+nh.27] - 2026-12-04

### Added

- `just install`: a release build installed to `~/.local` (rofi, its man
  pages and themes).

## [2.1.2-dev+nh.26] - 2026-12-04

### Fixed

- CI: Doxygen attached the `rofi_output_formatted_line()` comment to the
  clicked-value functions, failing the doxycheck job.

## [2.1.2-dev+nh.25] - 2026-12-04

### Added

- `-take-screenshot-quit ready` (or `ready:<ms>` for the most to wait,
  5000 by default) shoots once every icon and `url()` image has loaded and
  the window has been drawn with them, instead of after a fixed delay; on a
  timeout it warns and shoots anyway. Documented in rofi-debugging(5) with
  `-record-screenshots`.

## [2.1.2-dev+nh.24] - 2026-12-04

### Fixed

- CI: the theme parser test still expected strings to run on to the last
  quote of a line (changed in 2.1.2-dev+nh.9); it now tests escaped quotes
  and that an unescaped inner quote is an error.
- CI: the docs deploy and the release tarball upload run only in
  davatorium/rofi; the fork's tag builds still build and test.
- The X server tests no longer fail at random when Xvfb resets between two
  rofi runs (`-noreset`).

### Changed

- `just setup` and `just check-backends` require libcheck
  (`-Dcheck=enabled`), so the theme parser, mode and tokenize tests always
  run.

## [2.1.2-dev+nh.23] - 2026-12-04

### Added

- Disabled rows: the `\0disabled\x1ftrue` row option (dmenu and script
  modes) keeps a row highlightable, with its details, while refusing
  Return, custom keys and steps on it. It is themed with the new `disabled`
  state (`element normal.disabled`, `element selected.disabled`), which the
  default theme dims.

## [2.1.2-dev+nh.22] - 2026-12-04

### Added

- Row steps: a dmenu or script row with `\0step\x1f<size>` takes Left and
  Right (with an empty entry) and the mouse wheel over it, and reports a
  step down or up without accepting the row: dmenu exits 27/28 with the
  signed step in `-format v`, or writes a `step` event with `-persist`;
  script mode runs the script with ROFI_RETV 27/28 and ROFI_VALUE.

## [2.1.2-dev+nh.21] - 2026-12-04

### Added

- Color swatch icons: an icon named `color:#ff7a33` draws that color, and
  `color:#3d0c02,#ff7a33` a gradient, e.g. as a dmenu or script row icon;
  `swatch-shape: circle` on the icon draws a circle. A swatch can end a list
  of fallback icon names.

## [2.1.2-dev+nh.20] - 2026-12-04

### Added

- `url()` images take `cover` (fill the widget, crop the rest) and `contain`
  (fit inside it) scales, which keep the aspect ratio and do not tile, and a
  position: `url("x.png", cover, top)`, `url("x.png", contain, bottom right)`.

### Fixed

- `-dump-theme` printed `url()` images as `url ("(null)")`; it now prints
  the path, scale and position.

## [2.1.2-dev+nh.19] - 2026-12-04

### Added

- The prompt (and other auto-width textboxes) honours a theme `width`, and a
  new `max-width` that caps it, ellipsizing the text at the end; `wrap: true`
  breaks it over lines instead. `wrap` can be set on any textbox.

## [2.1.2-dev+nh.18] - 2026-12-04

### Added

- `preview` widget: the image of the highlighted row (`\0preview\x1f<file or
  icon name>` row option in dmenu and script modes) or of the hovered button
  or icon (`preview` theme property), loaded only when shown and hidden when
  there is none.

## [2.1.2-dev+nh.17] - 2026-12-04

### Added

- `breadcrumb` widget: the path of nested menus as clickable crumbs, set by
  the script mode `breadcrumb` option, dmenu `-breadcrumb` (with
  `-breadcrumb-delim`) or the `breadcrumb` control-socket command. A crumb
  click runs the widget's `action` and reports the crumb's index in
  `-format v` / `ROFI_VALUE`.

### Changed

- `-format v` and `ROFI_VALUE` carry the clicked value as text: a
  progressbar fraction or a crumb index.

## [2.1.2-dev+nh.16] - 2026-12-04

### Added

- `details` widget: an info panel that follows the highlight and the pointer.
  It shows a row's `details` row option (dmenu and script modes), or the
  full text of a row or button the layout cuts short, or the `details`
  property of the hovered button or icon; it hides when there is nothing to
  show.

## [2.1.2-dev+nh.15] - 2026-12-04

### Added

- `action-secondary`, `action-middle`, `action-scroll-up` and
  `action-scroll-down` theme properties on `button`, `icon` and
  `progressbar` widgets: run a keybinding on right or middle click or the
  mouse wheel, next to `action` for the primary click.

## [2.1.2-dev+nh.14] - 2026-12-04

### Added

- `progressbar-*` widget: a bar filled to its theme `value` (0-1), which a
  script can move at runtime. With an `action`, a click runs that keybinding
  and reports the clicked fraction (dmenu `-format v`, script `ROFI_VALUE`),
  e.g. to seek.

## [2.1.2-dev+nh.13] - 2026-12-04

### Added

- Row hotkeys for dmenu (`-hotkeys-when-empty accept|select`) and script
  modes (`hotkeys-when-empty` mode option): a row given a key with the
  `hotkey` row option is accepted or highlighted by that key while the filter
  is empty. Other keys filter as before; `/` starts filtering when every key
  is taken.
- `element-hotkey` widget, showing each row's hotkey.

## [2.1.2-dev+nh.12] - 2026-12-04

### Added

- Script mode `refresh` option: `\0refresh\x1f<ms>` reruns the script after
  the delay (`ROFI_RETV=4`), keeping the filter and highlight, for status
  menus such as now playing, battery or VPN state.

## [2.1.2-dev+nh.11] - 2026-12-04

### Added

- dmenu `-control-socket` takes `theme <rasi>`: change colors, images, the
  `filename` of `icon-*` widgets and the `content` of `textbox-*` widgets in
  the open menu (e.g. a cover image or a breadcrumb line).

### Changed

- `icon` widgets follow a change of their theme `filename`, and textboxes a
  change of their theme `content`/`str`, while the menu is open.

## [2.1.2-dev+nh.10] - 2026-12-04

### Added

- dmenu `-persist`: accepting a row, custom input or a `kb-custom-N` key writes
  an event line (`accept`, `custom`, `kb-custom-N`, a tab, then the `-format`
  output) and keeps the menu open with its filter and highlight.
- dmenu `-persist-events select`: also write a `select` line when the
  highlighted row changes.
- dmenu `-control-socket PATH`: change the open menu from any process with
  `message`, `prompt`, `rows N`, `select N` and `close` commands.

### Changed

- `rofi -dmenu` exits with status 1 when it cannot start, e.g. when the
  `-control-socket` is in use.
- `just format` exits 0 once the changed lines are formatted.

## [2.1.2-dev+nh.9] - 2026-12-04

### Fixed

- Two strings on one line of a theme or `-theme-str` no longer merge into one
  (`a: "x"; b: "y";` set `a` to `x"; b: "y`).
- Rasi strings accept `\"`, `\'` and `\\` escapes anywhere, so markup
  attributes such as `<span foreground=\"red\">` can be passed in `-theme-str`.
- `-dump-theme` and `-dump-config` escape quotes, backslashes and newlines in
  strings, so their output parses back.

### Changed

- An unescaped quote of the same kind inside a string (`"say "hi""`) is now a
  parse error; write `"say \"hi\""` or `'say "hi"'`.

## [2.1.2-dev+nh.8] - 2026-12-04

### Fixed

- The build no longer warns about `G_LOG_DOMAIN` and `GLIB_VERSION_*`
  redefinitions in `rofi-icon-fetcher.c`, and the glib version limits now
  apply to that file too.
- `just lint` reports no findings: a false positive in the `-e -` stdin reader
  is marked as such.

## [2.1.2-dev+nh.7] - 2026-12-04

### Added

- rofi warns on stderr about each option in the configuration file that it
  does not know (`Unknown configuration option: show-icon`), such as a
  misspelling or an option removed in this version.

### Changed

- `just format` and `just format-check` cover only lines changed from
  upstream, not whole files.

## [2.1.2-dev+nh.6] - 2026-12-04

### Added

- `just lint` (clang-analyzer via run-clang-tidy) and `just format` /
  `just format-check` (LLVM clang-format on C files changed from upstream).

## [2.1.2-dev+nh.5] - 2026-12-04

### Added

- filebrowser and recursivebrowser show a symlink whose target is missing (or
  that loops) with the `emblem-unreadable` icon.

### Changed

- A dangling symlink in filebrowser or recursivebrowser no longer logs a
  "Failed to stat file" warning.

## [2.1.2-dev+nh.4] - 2026-12-04

### Fixed

- A configuration value of the wrong type for an option registered after the
  config is read (`display-<name>` of a `-modes "name:cmd"` script mode) now
  shows the error dialog; it used to be ignored without a message.

## [2.1.2-dev+nh.3] - 2026-12-04

### Added

- justfile with `build`, `test`, `check-backends`, `run`, `version` and
  `clean` recipes.

## [2.1.2-dev+nh.2] - 2026-12-04

### Fixed

- recursivebrowser: a relative directory symlink (`up -> ..`) is followed from
  the link's own directory, not from rofi's working directory; launched from
  `/`, such a link made rofi scan the whole filesystem.
- recursivebrowser: each directory is scanned once, however many symlinks or
  aliased paths lead to it, and symlink loops end the scan of that branch.

## [2.1.2-dev+nh.1] - 2026-12-04

### Added

- Fork version suffix `+nh.N` in `meson.build`, shown by `rofi -v`.
- CLAUDE.md with build, test, remote and versioning notes, and TODO.md.
