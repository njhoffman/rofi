# rofi-script(5)

## NAME

**rofi script mode** - Rofi format for scriptable mode.

## DESCRIPTION

**rofi** supports modes that use simple scripts in the background to generate a
list and process the result from user actions.  This provide a simple interface
to make simple extensions to rofi.

## USAGE

To specify a script mode, set a mode with the following syntax:
"{name}:{executable}"

For example:

```bash
rofi -show fb -modes "fb:file_browser.sh"
```

The name should be unique.

## API

Rofi calls the executable without arguments on startup.  This should generate a
list of options, separated by a newline (`\n`) (This can be changed by the
script). If the user selects an option, rofi calls the executable with the text
of that option as the first argument. If the script returns no entries, rofi
quits.

A simple script would be:

```bash
#!/usr/bin/env bash

if [ x"$@" = x"quit" ]
then
    exit 0
fi
echo "reload"
echo "quit"

```

This shows two entries, reload and quit. When the quit entry is selected, rofi
closes.

## Environment

Rofi sets the following environment variable when executing the script:

### `ROFI_RETV`

An integer number with the current state:

- **0**: Initial call of script.
- **1**: Selected an entry.
- **2**: Selected a custom entry.
- **3**: Deleted an entry.
- **4**: Refresh, asked for by the `refresh` option.
- **10-28**: Custom keybinding 1-19 ( need to be explicitly enabled by script ).

### `ROFI_INFO`

Environment get set when selected entry get set with the property value of the
'info' row option, if set.

### `ROFI_DATA`

Environment get set when script sets `data` option in header.

### `ROFI_INPUT`

The original input string from user.

### `ROFI_VALUE`

Set when a click ran the script: on a `progressbar` widget, the clicked
fraction from 0 to 1 (e.g. `0.2500`); on a `breadcrumb` crumb, its index
(0 is the root). See **rofi-theme(5)**. For a row step (see the `step` row
option), the signed step, e.g. `+1` or `-0.5`.

## Passing mode options

Extra options, like setting the prompt, can be set by the script. Extra options
are lines that start with a NULL character (`\0`) followed by a key, separator
(`\x1f`) and value.

For example to set the prompt:

```bash
    echo -en "\0prompt\x1fChange prompt\n"
```

The following extra options exists:

-   **prompt**:      Update the prompt text.

-   **message**:     Update the message text.

-   **markup-rows**: If 'true' renders markup in the row.

-   **urgent**:      Mark rows as urgent. (for syntax see the urgent option in
    dmenu mode)

-   **active**:      Mark rows as active. (for syntax see the active option in
    dmenu mode)

-   **delim**:       Set the delimiter for for next rows. Default is '\n' and
    this option should finish with this. Only call this on first call of script,
    it is remembered for consecutive calls.

-   **no-custom**:   If set to 'true'; only accept listed entries, ignore custom
    input.

-   **use-hot-keys**: If set to true, it enabled the Custom keybindings for
    script. Warning this breaks the normal rofi flow.

-   **keep-selection**: If set, the selection is not moved to the first entry,
    but the current position is maintained. The filter is cleared.

-   **keep-filter**: If set, the filter is not cleared.

-   **new-selection**: If `keep-selection` is set, this allows you to override
    the selected entry (absolute position).

-   **data**:         Passed data to the next execution of the script via
    **ROFI\_DATA**.

-   **theme**:       Small theme snippet to f.e. change the background color of
    a widget.

-   **switch-mode**:  Switches to the given mode if enabled, otherwise ignored.

-   **breadcrumb**:   The path shown in the `breadcrumb` widget (see
    **rofi-theme(5)**), crumbs separated by `\x1f`:
    `\0breadcrumb\x1fMusic\x1fGenres\x1fJazz`. A blank value hides it.
    Clicking a crumb, with an action set on the widget, runs the script with
    the crumb's index (0 is the root) in **ROFI\_VALUE**.

-   **hotkeys-when-empty**: `accept` or `select` turns on row hotkeys (see
    the `hotkey` row option): while the filter is empty, a row's key accepts
    it (as Enter would, **ROFI\_RETV** 1) or only highlights it. Keys no row
    uses type into the filter as before, and `/` (unless a row uses it)
    starts filtering without being typed, until the filter is emptied again.
    `off` turns them off. Stays set for later runs. Not available inside
    `combi`.

-   **preview-cmd**:  Fill the `preview-text` widget (see **rofi-theme(5)**)
    with the output of this command for the highlighted row, as dmenu's
    `-preview-cmd` (see **rofi-dmenu(5)**): `{s}` the row text, `{i}` its
    index, `{info}` its `info` option, `{q}` the filter, each shell quoted.
    E.g. `\0preview-cmd\x1fgit show --color=always {info}`. An empty value
    stops it. Stays set for later runs. Not available inside `combi`.

-   **preview-delay**: Milliseconds the highlight stays on a row before its
    preview command runs (default 100).

-   **preview-markup**: If 'true', the preview command writes pango markup
    instead of terminal text.

-   **refresh**:      Run the script again after this many milliseconds, with
    **ROFI\_RETV** set to 4 and **ROFI\_INPUT** to the current filter. The
    rows, message and prompt are replaced; the filter and the highlighted
    position stay (or `new-selection`, when given). Each run must ask again:
    a run without the option stops refreshing. Refreshing waits while another
    mode is shown, and does not run inside `combi`. The script runs while
    rofi waits for it, so keep it quick (or set `-script-async`, see below).
    Example, a clock:
    `printf '\0refresh\x1f1000\n'; date +%T`

The **theme** property cannot change the interface while running, it is only
usable for small changes in, for example background color, of widgets that get
updated during display like the row color of the listview.

### Reading the script without blocking

With `-script-async` (config `script-async: true;`), rofi does not wait for
the first run of a script mode before showing the window, nor for `refresh`
runs: their output is read while the menu is open.

- First run: rows are added as they arrive. Options apply when their line is
  read, so the default prompt can show until a `prompt` line comes, and a
  `theme` line read after the window is shown rebuilds it once the run ends.
  `-selected-row` can miss a row that arrives after the window opens.
- `refresh` runs: the menu keeps working while the script runs; its rows
  replace the old ones when it exits. A refresh waits while a run is still
  being read.
- Runs after a selection (Enter, custom keys) still wait for the script,
  because its output decides whether the menu closes or switches mode. Such a
  run stops reading a run still in progress.

## Parsing row options

Extra options for individual rows can be set. The extra option can be specified
following the same syntax as mode option, but following the entry.

For example:

```bash
    echo -en "aap\0icon\x1ffolder\n"
```

The following options are supported:

-   **icon**: Set the icon for that row. Multiple fallback icons can be specified using comma-separated values.
    `color:#ff7a33` draws a color swatch, and `color:#3d0c02,#ff7a33` a
    gradient (see **rofi-theme(5)**); a swatch takes the rest of the list,
    so it comes last: `audio-volume-high,color:#888888`.

-   **display**: Replace the displayed string. (Original string will still be used for filtering)

-   **meta**: Specify invisible search terms used for filtering.

-   **nonselectable**: If true the row cannot activated.

-   **disabled**: If true the row can be highlighted (and its `details`
    shown), but accepting it, or a custom key or step on it, does nothing.
    It is drawn in the `disabled` state: `element normal.disabled`,
    `element selected.disabled` (see **rofi-theme(5)**). For a button that
    does not apply right now, e.g. `\0disabled\x1ftrue\x1fdetails\x1fNothing to save`.

-   **permanent**: If true the row always shows, independent of filter.

-   **selected**: If true the row is checked from the start (dmenu
    `-multi-select` only).

-   **info**: Info that, on selection, gets placed in the `ROFI_INFO`
    environment variable. This entry does not get searched for filtering.

-   **urgent**: Set urgent flag on entry (true/false)

-   **active**: Set active flag on entry (true/false)

-   **details**: Markup shown in the `details` widget (see
    **rofi-theme(5)**) while this row is highlighted, e.g. the description
    of a preset. Rows without it show their full text there when the list
    cuts them short.

-   **step**: Make the row's value adjustable in place: with an empty entry,
    Left and Right (and the mouse wheel over the row, up and down) run the
    script with **ROFI\_RETV** 27 (kb-custom-18, down) or 28 (kb-custom-19,
    up), the row as argument and the signed step in **ROFI\_VALUE**: with
    `\0step\x1f5`, Right gives `+5` and Left `-5` (a negative step flips
    them). This works without `use-hot-keys`. Answer with the rows again,
    showing the new value (`keep-selection` keeps the highlight).

-   **preview**: An image (file path or icon name) shown in the `preview`
    widget (see **rofi-theme(5)**) while this row is highlighted, e.g. a
    screenshot of a preset; only the highlighted row's image is loaded.

-   **hotkey**: A key (one character) that picks this row while the filter
    is empty, when `hotkeys-when-empty` is on. Shown by the `element-hotkey`
    widget.

multiple entries can be passed using the `\x1f` separator.

```bash
    echo -en "aap\0icon\x1ffolder,inode-directory\x1finfo\x1ftest\n"
```

## Executing external program

If you want to launch an external program from the script, you need to make
sure it is launched in the background. If not rofi will wait for its output (to
display).

In bash the best way to do this is using `coproc`.

```bash
 coproc ( myApp  > /dev/null  2>&1 )
```

## DASH shell

If you use the `dash` shell for your script, take special care with how dash
handles escaped values for the separators. See issue #1201 on github.

## Script locations

To specify a script there are the following options:

- Specify an absolute path to the script.
- The script is executable and located in your $PATH

Scripts located in the following location are **loaded** on startup
and can be directly launched based on the filename (without extension):

- The script is in `$XDG_CONFIG_HOME/rofi/scripts/`, this is usually
  `~/.config/rofi/scripts/`.

If you have a script 'mymode.sh' in this folder you can open it using:

```bash
rofi -show mymode
```

See `rofi -h` output for a list of detected scripts.

## SEE ALSO

rofi(1), rofi-sensible-terminal(1), dmenu(1), rofi-theme(5),
rofi-theme-selector(1)

## AUTHOR

Qball Cow <qball@gmpclient.org>

Rasmus Steinke <rasi@xssn.at>

Morgane Glidic <sardemff7+rofi@sardemff7.net>

Original code based on work by: Sean Pringle <sean.pringle@gmail.com>

For a full list of authors, check the AUTHORS file.
