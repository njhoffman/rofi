# rofi-actions(5)

## NAME

**rofi-actions** - Custom commands following interaction with rofi menus

## DESCRIPTION

**rofi** allows to set custom commands or scripts to be executed when some actions are performed in the menu, such as changing selection, accepting an entry or canceling.

This makes it possible for example to play sound effects or read aloud menu entries on selection.

## USAGE

Following is the list of rofi flags for specifying custom commands or scripts to execute on supported actions:

`-on-selection-changed` *cmd*

Command or script to run when the current selection changes. Selected text is forwarded to the command replacing the pattern *{entry}*.

`-on-entry-accepted` *cmd*

Command or script to run when a menu entry is accepted. Accepted text is forwarded to the command replacing the pattern *{entry}*: the row's text, or the typed text when it is accepted as custom input (`kb-accept-custom`, or Enter with no row left). The typed text (the filter) replaces *{input}* either way. Accepting custom input with nothing typed runs nothing.

`-on-mode-changed` *cmd*

Command or script to run when the menu switches to another mode (e.g. drun,
window, ssh...), by key (`kb-mode-next`, `kb-mode-previous`, `kb-mode-complete`,
a mode button) or because a mode asked for it. The new mode's name replaces
*{mode}* and the one it left *{previous}*. It does not run when the
mode stays the same (a single mode, or completion that reloads it).

`-on-menu-canceled` *cmd*

Command or script to run when the menu is canceled.

`-on-menu-closed` *cmd*

Command or script to run once, when rofi exits: after its window is gone and
the keyboard is released, so a command that types into or focuses another
window (`xdotool type`, `wtype`) reaches it. How the menu was left replaces
*{result}*: `accept`, `custom` (typed text accepted as custom input),
`kb-custom-`*N* (a custom key) or `cancel` (also for a menu closed another
way, such as the control socket's `close` or a signal; what a menu that
stays open, as with dmenu `-persist`, accepted before does not count). *{entry}* is the
highlighted row (accept, `kb-custom-`*N*) or the typed text (custom input),
empty on cancel; *{input}* is the typed text. It runs after
`-on-entry-accepted` and `-on-menu-canceled`, which run while the window is
still open.

`-on-menu-error` *cmd*

Command or script to run when an error menu is shown (e.g. `rofi -e "error message"`). Error text is forwarded to the command replacing the pattern *{error}*.

`-on-screenshot-taken` *cmd*

Command or script to run when a screenshot of rofi is taken. Screenshot path is forwarded to the command replacing the pattern *{path}*.

Each command is split into arguments first, as a shell would split it; then
each pattern is replaced with its text as is, inside the argument it is written
in. The text is not split on spaces, and quotes, backslashes and `$( )` in it
are not interpreted, so `/path/to/select.sh {entry}` gets the whole entry as one
argument whatever it holds (quoting the pattern, `'{entry}'`, does the same).
To use the text in a shell command, pass it as an argument rather than writing
the pattern inside the script: `sh -c 'notify-send "$1"' sh {entry}`. The
commands are run directly, not through `run-command`.

### Example usage

Rofi command line:

```bash
rofi -on-selection-changed "/path/to/select.sh {entry}" \
     -on-entry-accepted "/path/to/accept.sh {entry}" \
     -on-menu-canceled "/path/to/exit.sh" \
     -on-menu-closed "/path/to/closed.sh {result} {entry}" \
     -on-mode-changed "/path/to/change.sh {mode} {previous}" \
     -on-menu-error "/path/to/error.sh {error}" \
     -on-screenshot-taken "/path/to/camera.sh {path}" \
     -show drun
```

Rofi config file:

```css
configuration {
    on-selection-changed: "/path/to/select.sh {entry}";
    on-entry-accepted: "/path/to/accept.sh {entry}";
    on-menu-canceled: "/path/to/exit.sh";
    on-menu-closed: "/path/to/closed.sh {result} {entry}";
    on-mode-changed: "/path/to/change.sh {mode} {previous}";
    on-menu-error: "/path/to/error.sh {error}";
    on-screenshot-taken: "/path/to/camera.sh {path}";
}
```

### Play sound effects

Here's an example bash script that plays a sound effect using `aplay` when the current selection is changed:

```bash
#!/bin/bash

coproc aplay -q $HOME/Music/selecting_an_item.wav
```

The use of `coproc` for playing sounds is suggested, otherwise the rofi process will wait for sounds to end playback before exiting.

### Read aloud

Here's an example bash script that reads aloud currently selected entries using `espeak`:

```bash
#!/bin/bash

killall espeak
echo "selected: $@" | espeak
```
