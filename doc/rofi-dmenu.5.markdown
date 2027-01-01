# rofi-dmenu(5)

## NAME

**rofi dmenu mode** - Rofi dmenu emulation

## DESCRIPTION

To integrate **rofi** into scripts as simple selection dialogs, 
**rofi** supports emulating **dmenu(1)** (A dynamic menu for X11).

The website for `dmenu` can be found [here](http://tools.suckless.org/dmenu/).

**rofi** does not aim to be 100% compatible with `dmenu`. There are simply too
many flavors of `dmenu`. The idea is that the basic usage command-line flags
are obeyed, theme-related flags are not. Besides, **rofi** offers some extended
features (like multi-select, highlighting, message bar, extra key bindings).

## BASIC CONCEPT

In `dmenu` mode, **rofi** reads data from standard in, splits them into
separate entries and displays them. If the user selects a row, this is printed
out to standard out, allowing the script to process it further.

By default separation of rows is done on new lines, making it easy to pipe the
output a one application into **rofi** and the output of rofi into the next.

## USAGE 

By launching **rofi** with the `-dmenu` flag it will go into dmenu emulation
mode.

```bash
ls | rofi -dmenu
```

### DMENU DROP-IN REPLACEMENT

If `argv[0]` (calling command) is dmenu, **rofi** will start in dmenu mode.
This way, it can be used as a drop-in replacement for dmenu. Just copy or
symlink **rofi** to dmenu in `$PATH`.

```bash
ln -s /usr/bin/rofi /usr/bin/dmenu
```

### DMENU VS SCRIPT MODE

Script mode is used to extend **rofi**, dmenu mode is used to extend a script.
The two do share much of the same input format. Please see the
**rofi-script(5)** manpage for more information.

### DMENU SPECIFIC COMMANDLINE FLAGS

A lot of these options can also be modified by the script using special input.
See the **rofi-script(5)** manpage for more information about this syntax.

`-sep` *separator*

Separator for `dmenu`. Example: To show a list of 'a' to 'e' with '|' as a
separator:

```bash
echo "a|b|c|d|e" | rofi -sep '|' -dmenu
```

`-p` *prompt*

Specify the prompt to show in `dmenu` mode. For example, select 'monkey',
a,b,c,d, or e.

```bash
echo "a|b|c|d|e" | rofi -sep '|' -dmenu -p "monkey"
```

Default: *dmenu*

`-l` *number of lines to show*

Maximum number of lines the menu may show before scrolling.

```bash
rofi -dmenu -l 25
```

Default: *15*

`-i`

Makes `dmenu` searches case-insensitive

`-a` *X*

Active row, mark *X* as active. Where *X* is a comma-separated list of
python(1)-style indices and ranges, e.g.  indices start at 0, -1 refers to the
last row with -2 preceding it, ranges are left-open and right-close, and so on.
You can specify:

- A single row: '5'
- A range of (last 3) rows: '-3:'
- 4 rows starting from row 7: '7:11' (or in legacy notation: '7-10')
- A set of rows: '2,0,-9'
- Or any combination: '5,-3:,7:11,2,0,-9'

`-u` *X*

Urgent row, mark *X* as urgent. See `-a` option for details.

`-only-match`

Only return a selected item, do not allow custom entry.
This mode always returns an entry. It will not return if no matching entry is
selected.

`-no-custom`

Only return a selected item, do not allow custom entry.
This mode returns directly when no entries given.

`-format` *format*

Allows the output of dmenu to be customized (N is the total number of input
entries):

- 's' selected string
- 'i' index (0 - (N-1))
- 'd' index (1 - N)
- 'q' quote string
- 'p' Selected string stripped from Pango markup (Needs to be a valid string)
- 'f' filter string (user input)
- 'F' quoted filter string (user input)
- 'v' the value of the click that closed the menu: a `progressbar` fraction
  (0-1) or a `breadcrumb` crumb index (see **rofi-theme(5)**), empty
  otherwise

Default: 's'

`-select` *string*

Select first line that matches the given string

`-mesg` *string*

Add a message line below the filter entry box. Supports Pango markup. For more
information on supported markup, see
[here](https://docs.gtk.org/Pango/pango_markup.html)

`-dump`

Dump the filtered list to stdout and quit.
This can be used to get the list as **rofi** would filter it.
Use together with `-filter` command.

`-input` *file*

Reads from *file* instead of stdin.

`-password`

Hide the input text. This should not be considered secure!

`-markup-rows`

Tell **rofi** that DMenu input is Pango markup encoded, and should be rendered.
See [here](https://docs.gtk.org/Pango/pango_markup.html)
for details about Pango markup.

`-multi-select`

Allow multiple lines to be selected. Adds a small selection indicator to the
left of each entry. `kb-accept-alt` (Shift+Return) checks or unchecks the
highlighted row; `kb-select-all` and `kb-select-invert` act on every row the
filter shows, so narrow first to check a group; `kb-select-none` unchecks
every row. The control socket's `multi on|off` turns this on or off in an
open menu. These three have no keys by default (so they never take a key
from a `-kb-custom-N`): bind them in the configuration, e.g.
`kb-select-all: "Alt+a";`. A row with the `selected` row
option (`echo -en "beta\0selected\x1ftrue\n"`) is checked from the start,
also for rows sent with the control socket's `rows`.

`-sync`

Force **rofi** mode to first read all data from stdin before showing the
selection window. This is original dmenu behavior.

Note: the default asynchronous mode will also be automatically disabled if used
with conflicting options,
such as `-dump`, `-only-match` or `-auto-select`.

`-window-title` *title*

Set name used for the window title. Will be shown as Rofi - *title*

`-w` *windowid*

Position **rofi** over the window with the given X11 window ID.

`-keep-right`

Set ellipsize mode to start. So, the end of the string is visible.

`-display-columns`

A comma separated list of columns to show.

`-display-column-separator`

The column separator. This is a regex. 

*default*: '\t'

`-ballot-selected-str` *string*

When multi-select is enabled, prefix this string when element is selected.

*default*: "☑ "

`-ballot-unselected-str` *string*

When multi-select is enabled, prefix this string when element is not selected.

*default*: "☐ "

`-ellipsize-mode` (start|middle|end)

Set ellipsize mode on the listview.

*default* "end"

`-persist`

Keep the menu open after a row is accepted. Instead of exiting, rofi writes
one line per result to stdout, made of the event name, a tab, and the usual
`-format` output, flushes it, and shows the menu again with the same filter
and highlighted row. Events: `accept` (a row), `custom` (input that matches
no row), `kb-custom-N` (custom key binding N) and `step` (a row step, see
below). A newline in what `-format` prints (a row read with another `-sep`)
is written as a space, so a line is always one event. With `-multi-select`,
an `accept` or `custom` writes a line for each checked row, then
`accepted<TAB>`*N* with their number, which ends it (*N* is 1 when no row
was checked); `kb-custom-N` and `step` have no such line. An accepted row flashes, to show it was taken (see `flash-color` and
`flash-duration` in **rofi-theme(5)**). Escape still closes the menu, with exit code 1. So does losing the
reader: when the program reading stdout exits or is killed (the pipe hangs
up), or a write to stdout fails, the menu closes with exit code 1 instead of
staying open with nobody to hear it. Stdout redirected to a file never hangs
up.

Rows with the `step` option (`\0step\x1f1`, see **rofi-script(5)**) take
Left and Right while the entry is empty, and the mouse wheel over them:
rofi exits with code 27 (kb-custom-18, a step down) or 28 (kb-custom-19, a
step up) and the signed step (`-1`, `+1`) in `-format v`, without accepting
the row. With `-persist` it writes a `step` event instead and stays open, so
a script can answer with new rows over the control socket:
`rofi -dmenu -persist -format 'i v'` prints `step<TAB>0 +1`.

`-persist-events` *events*

A comma separated list of extra events to write to stdout, in the same form.
Supported: `select`, written whenever the highlighted row changes (keys,
mouse wheel, hover), so a script can update the message for the highlighted
row. Works with or without `-persist`. After `rows` on the control socket it
is written when the highlighted row is another one, or the same one with a
new text or `info`; rows sent again unchanged write nothing.

`input`, written as `input<TAB>`*text* when the typed text changes, once
typing pauses for 50 ms (a word typed at once writes one line; a pasted
newline is written as a space). Nothing typed at the start writes nothing;
emptying the input writes `input<TAB>`. With `-no-filter` and the control
socket's `rows`, a script can show rows of its own for what is typed:

```bash
coproc menu { rofi -dmenu -persist -persist-events input -no-filter \
  -control-socket "$sock" </dev/null; }
while IFS=$'\t' read -r event text <&"${menu[0]}"; do
  case $event in
  input) r=$(qalc -t "$text" 2>/dev/null)
         printf 'rows 1\n%s\n' "$r" | socat - UNIX-CONNECT:"$sock" ;;
  accept) printf '%s' "$text" | xclip -selection clipboard ;;
  esac
done
```

`-no-filter`

Show every row whatever is typed: rofi does no matching, so the typed text
hides and reorders nothing (also for `-dump`). For menus whose script picks
the rows for the typed text itself (`-persist-events input`).

Rows take the row options of script modes (see **rofi-script(5)**), e.g.
`details` for the `details` widget: `echo -en "Spectrum\0details\x1f64 bands\n"`.

`-history` *name*

Rank rows by what was picked before: rows accepted in earlier runs come
first, the most picked first, while the rest keep their input order; while
filtering, picked rows come first among the matches (with `-sort`, only
among rows that match equally well). A row is known by its `info` row option
when it has one, else by its text, so a row with an `info` id keeps its
history under a new label. Each accepted row counts (every `-persist` accept,
every row of a multi-select); custom input and `kb-custom` keys do not. A
pick adds one to the row's score, and scores halve every 30 days without a
pick, so recent picks outweigh old habits. The ranking is read when the menu
opens: picks made while it stays open (`-persist`) count from the next run.

Picks are kept in `rofi-dmenu-history-`*name* in the cache directory
(`$XDG_CACHE_HOME`, else `~/.cache`), at most `-max-history-size` rows (the
highest scores). *name* takes letters, digits, `.`, `_` and `-`.
`-disable-history` turns it off. `-dump` output is not ranked.

```bash
printf 'jazz\nrock\nblues\n' | rofi -dmenu -history genres
```

`-breadcrumb` *path*

The path shown in the `breadcrumb` widget (add it to the layout, see
**rofi-theme(5)**), e.g. `-breadcrumb Music/Genres/Jazz`. Clicking a crumb,
with an `action` set on the widget, closes the menu with that action and
reports the crumb's index (0 is the root) in `-format v`.

`-breadcrumb-delim` *string*

The separator of the `-breadcrumb` path and the `breadcrumb` socket command.
Default: `/`.

`-hotkeys-when-empty` *accept|select*

Row hotkeys: a row given a key with the `hotkey` row option
(`echo -en "Play\0hotkey\x1fp\n"`) is picked by that key while the filter
is empty: `accept` returns it as Enter would, `select` only highlights it.
Keys no row uses type into the filter as before; `/` (unless a row uses it)
starts filtering without being typed, and once the filter is emptied the
hotkeys are back. Layouts without an `entry` widget keep the hotkeys (`/` and
unbound keys then do nothing). Add `element-hotkey` to the `element` children to show the
keys, e.g. `-theme-str 'element { children: [ element-hotkey, element-text ]; }'`.

`-keys-when-empty`

Key bindings on a plain character (a letter, a digit, `/`, `>`; without Ctrl,
Alt or Super), such as `-kb-row-down j` or `-kb-custom-1 e`, act while the
filter is empty. `/` (unless it is bound) starts filtering: characters then
type, until the filter is emptied again or `kb-cancel` (Escape) clears it,
which takes a second press to close the menu. A character bound to nothing
does nothing while the keys act. Without this option a binding on a plain
character acts always, and that character cannot be typed.

`-preview-cmd` *command*

Fill the `preview-text` widget (see **rofi-theme(5)**; add it to the layout)
with the output of *command*, run with `sh -c` for the highlighted row, like
fzf's `--preview`. Placeholders, each shell quoted: `{s}` the row text, `{i}`
its index, `{info}` its `info` row option, `{q}` the filter. Its stdout and
stderr are shown, ANSI colors and bold, dim, italic and underline included;
other escape sequences are dropped, and output past 64 KB is cut. The command
runs once the highlight has stayed on a row for `-preview-delay` ms; moving on
kills one still running (with the processes it started). Outputs are kept by
command, so going back to a row shows its output at once.

```bash
ls | rofi -dmenu -preview-cmd 'bat --color=always --style=plain {s}' \
  -theme-str 'mainbox { children: [ inputbar, box-main ]; }
    box-main { orientation: horizontal; children: [ listview, preview-text ]; }'
```

`-preview-delay` *ms*

How long the highlight stays on a row before its preview command runs.
Default: 100.

`-preview-markup`

The preview command writes pango markup instead of terminal text (output that
is not valid markup is shown as text).

`-control-socket` *path*

Listen on a unix socket at *path* for commands that change the open menu.
Any process can connect (for example with `socat - UNIX-CONNECT:path`) and
send commands, one per line:

- `message` *markup*: replace the message (`-mesg`); empty clears it. `\n`
  is a new line.
- `prompt` *text*: replace the prompt (`-p`).
- `rows` *N*: the next *N* lines replace all rows, in the same format as the
  input, including row options after a `\0`. The highlight follows the row
  it was on: to the first shown row with the same `info` row option, else
  with the same text (the row at the old position first), else it stays on
  the same position. When none of the rows was there before (by `info` for
  rows that have one, else by text) they are another menu's: the highlight
  goes to the first row, and the list scrolls to it. Give rows an `info` id to follow them through a
  reorder or a changed label. Input still coming in on stdin is read but no
  longer adds rows.
- `select` *N*: highlight row *N* (counting from 0). A row the filter hides
  is highlighted once the filter shows it, unless the highlight is moved
  before.
- `flash` *N*: flash row *N* (counting from 0), as an accepted row does under
  `-persist`: for a row picked another way, such as by a `kb-custom-N` key. When `rows`
  replaces the rows meanwhile, the flash goes on on the row with the same
  `info`, or ends when none has it (the rows are another menu's). A row
  without `info` is found by its text, else by its position when there are
  as many rows as before; give rows an `info` id that differs between menus.
- `breadcrumb` *path*: replace the breadcrumb path (split on
  `-breadcrumb-delim`); without a path, hide it.
- `theme` *rasi*: apply a theme string, as with `-theme-str`, to the open
  menu. Colors, `background-image`, the `filename` of `icon-*` widgets and
  the `content` (or `str`) of `textbox-*` widgets follow; sizes, fonts,
  padding and the list of widgets are fixed when the menu opens (use
  `layout` to change those). Example: a cover
  and a breadcrumb that the script updates:
  `theme icon-cover { filename: "/tmp/cover.png"; } textbox-crumb { content: "Music › Jazz"; }`
- `layout` [*rasi*]: apply a theme string, as `theme` does, then rebuild the
  menu's widgets from the theme, so everything follows: the listview's
  `columns` and `lines`, sizes, padding, fonts, a box's `children` and a
  widget's `enabled`, and options set in a `configuration` block (e.g.
  `show-icons`, `eh`). The window resizes to fit. The rows, typed text, cursor
  and highlighted row stay; a layout without the `entry` widget has no
  filter, so the typed text is dropped. Rebuilding sends no `select` event.
  A theme string that does not parse is reported on stderr and changes
  nothing; `layout` alone rebuilds from the theme as it stands. Example: a
  five-column grid without the input bar:
  `layout mainbox { children: [ message, listview ]; } listview { columns: 5; lines: 3; }`
- `keys` *name=keys ...*: rebind keys on the open menu. Assignments are
  separated by spaces; each takes a binding name (as in `rofi
  -list-keybindings`, e.g. `kb-custom-1`) and its keys as in the config,
  comma-separated, or nothing to unbind it. Each `keys` command is the full
  set: a binding it does not name goes back to its startup keys, so `keys`
  alone restores them all. A key named here is taken from the binding that
  had it (e.g. `Tab` from `kb-row-tab`) until the next `keys`. A spec with an
  unknown name or a bad key is reported on stderr and changes nothing.
  Example: `keys kb-custom-1=Tab kb-custom-2=q,Q kb-cancel=Escape`
- `multi` `on`|`off`: turn `-multi-select` on or off; `off` unchecks every
  row. Send `multi on` before the `rows` of a menu that takes several rows.
- `close`: close the menu, as if cancelled (exit code 1),
  also under `-only-match`.

Commands act on the menu also while one of rofi's error dialogs covers it
(what they change shows once the dialog is dismissed); `close` closes both.
A `layout` that lists a widget twice, or a box inside itself, is reported on
stderr and shown without the second one.

Invalid commands are reported on stderr and ignored. A *path* longer than 107 bytes (the
most a unix socket takes) makes rofi exit with an error. The socket is created
with mode 0600 and removed when rofi exits, also when it is ended by
SIGTERM, SIGINT or SIGHUP (SIGTERM still exits with status 143); a stale
socket left by a rofi killed otherwise (SIGKILL) is replaced, while a socket still in use, or any other file at *path*,
makes rofi exit with an error. With `-only-match` or `-no-custom`, rofi
starts even without input rows when a control socket is given.

Example: a menu that stays open and shows details for the highlighted row:

```bash
sock=$XDG_RUNTIME_DIR/menu.sock
printf 'one\ntwo\n' |
  rofi -dmenu -persist -persist-events select -control-socket "$sock" \
    -format i |
  while IFS=$'\t' read -r event index; do
    case $event in
      select) printf 'message Details for row %s\n' "$index" |
                socat - UNIX-CONNECT:"$sock" ;;
      accept) notify-send "picked row $index" ;;
    esac
  done
```

## PARSING ROW OPTIONS

Extra options for individual rows can be also set. See the **rofi-script(5)**
manpage for details; the syntax and supported features are identical.

## RETURN VALUE

- **0**: Row has been selected accepted by user.
- **1**: User cancelled the selection (or `close` on the control socket, or
  `-control-socket` could not be used).
- **10-39**: Row accepted by custom keybinding (`kb-custom-1` to `kb-custom-30`).

## SEE ALSO

rofi(1), rofi-sensible-terminal(1), dmenu(1), rofi-theme(5), rofi-script(5),
rofi-theme-selector(1), ascii(7)

## AUTHOR

Qball Cow <qball@gmpclient.org>

Rasmus Steinke <rasi@xssn.at>

Morgane Glidic <sardemff7+rofi@sardemff7.net>

Original code based on work by: Sean Pringle <sean.pringle@gmail.com>

For a full list of authors, check the AUTHORS file.
