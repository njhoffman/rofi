/*
 * rofi
 *
 * MIT/X11 License
 * Copyright © 2013-2023 Qball Cow <qball@gmpclient.org>
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice shall be
 * included in all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 */

/** The log domain of this file. */
#define G_LOG_DOMAIN "RofiHelp"

#include "rofi-help.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

/** A two-column entry: a name and its text, or an example and its
 * explanation. */
typedef struct {
  /** The name, or the example command. */
  const char *name;
  /** Its description, or the example's explanation. */
  const char *text;
} HelpPair;

/** One `rofi help TOPIC` page. */
typedef struct {
  /** The topic: a mode, or a switch without its dash. */
  const char *name;
  /** Line 1's summary, also the topic's completion description. */
  const char *summary;
  /** The Usage lines. */
  const char *usage[4];
  /** The Description paragraph. */
  const char *description;
  /** The values the switch takes, for the Arguments section. */
  HelpPair arguments[10];
  /** The Examples. */
  HelpPair examples[6];
  /** The See also line. */
  const char *see_also;
} HelpTopic;

/** Line 1's summary of the `rofi help` page. */
#define HELP_SUMMARY "Pages about rofi's modes and the values of its switches"

/** The topics: the modes first, then the switches with a fixed set of
 * values. completions/generate.py reads them through `rofi help`. */
static const HelpTopic topics[] = {
    {"window",
     "Switch to an open window (X11)",
     {"rofi -show window [switches]",
      "rofi -modes window,MODE... -show window"},
     "Lists the open windows of every desktop with their desktop, class and "
     "title (-window-format). Enter focuses the window, moving to its "
     "desktop; kb-delete-entry closes it. X11 only: under Wayland the mode is "
     "not there.",
     {{NULL, NULL}},
     {{"rofi -show window", "Pick an open window and switch to it"},
      {"rofi -show window -window-format '{c} {t}'",
       "List the windows by class and title only"},
      {NULL, NULL}},
     "rofi help windowcd, rofi -help (-window-format, -window-command)"},
    {"windowcd",
     "Switch to a window on the current desktop (X11)",
     {"rofi -show windowcd [switches]"},
     "Like the window mode, listing only the windows of the current desktop.",
     {{NULL, NULL}},
     {{"rofi -show windowcd", "Pick a window on this desktop and focus it"},
      {"rofi -show windowcd -theme Arc-Dark",
       "The same, in the Arc-Dark theme"},
      {NULL, NULL}},
     "rofi help window"},
    {"run",
     "Run a command found in $PATH",
     {"rofi -show run [switches]"},
     "Lists the executables in $PATH, the ones run before first. Enter runs "
     "the command (-run-command), Shift+Enter runs it in a terminal "
     "(-run-shell-command with -terminal); typed text that matches no row "
     "runs as typed.",
     {{NULL, NULL}},
     {{"rofi -show run", "Pick a command from $PATH and run it"},
      {"rofi -show run -terminal kitty",
       "Run commands in kitty with Shift+Enter"},
      {NULL, NULL}},
     "rofi help drun, rofi -help (-run-command, -run-list-command)"},
    {"drun",
     "Launch an application from its desktop file",
     {"rofi -show drun [switches]"},
     "Lists the applications of the .desktop files in the XDG data "
     "directories, with their icons when -show-icons is on. Enter launches "
     "the application; -drun-match-fields picks the fields that match and "
     "-drun-categories limits the list.",
     {{NULL, NULL}},
     {{"rofi -show drun", "Pick an application and launch it"},
      {"rofi -show drun -show-icons", "The same, with the applications' icons"},
      {"rofi -show drun -drun-categories Development",
       "Only the development tools"},
      {NULL, NULL}},
     "rofi help run, rofi -help (-drun-display-format)"},
    {"ssh",
     "Open an ssh session to a host from ssh's config or known_hosts",
     {"rofi -show ssh [switches]"},
     "Lists the hosts of ~/.ssh/config, of known_hosts (-parse-known-hosts) "
     "and of /etc/hosts (-parse-hosts), the ones used before first. Enter "
     "opens the session in a terminal with -ssh-command.",
     {{NULL, NULL}},
     {{"rofi -show ssh", "Pick a host and open an ssh session to it"},
      {"rofi -show ssh -ssh-client mosh", "Connect with mosh instead of ssh"},
      {NULL, NULL}},
     "rofi -help (-ssh-command, -parse-hosts)"},
    {"combi",
     "Show the rows of several modes in one list",
     {"rofi -show combi -combi-modes MODE,... [switches]"},
     "Combines the modes of -combi-modes into one list, each row prefixed "
     "with its mode (-combi-display-format). Typing a mode's name and a space "
     "limits the list to that mode.",
     {{NULL, NULL}},
     {{"rofi -show combi -combi-modes window,drun,run",
       "Windows, applications and commands in one list"},
      {"rofi -show combi -combi-modes drun,run -combi-display-format '{text}'",
       "Applications and commands, without the mode prefix"},
      {NULL, NULL}},
     "rofi -help (-combi-modes, -combi-display-format)"},
    {"keys",
     "List the key bindings and the keys bound to them",
     {"rofi -show keys [switches]"},
     "Lists every key binding (the kb-* settings) with its keys, as -kb-* "
     "switches and the configuration set them. Filter it to find what a key "
     "does or which key does something.",
     {{NULL, NULL}},
     {{"rofi -show keys", "Browse the key bindings"},
      {"rofi -show keys -filter accept", "The bindings that accept a row"},
      {NULL, NULL}},
     "rofi -list-keybindings, man rofi-keys"},
    {"filebrowser",
     "Browse directories and open a file",
     {"rofi -show filebrowser [switches]"},
     "Lists the files and directories of a directory, starting in the "
     "configuration's filebrowser { directory: } or the current one. Enter "
     "on a directory goes into it, on a file opens it with xdg-open (or the "
     "filebrowser { command: }).",
     {{NULL, NULL}},
     {{"rofi -show filebrowser", "Browse from the current directory"},
      {"rofi -show filebrowser -theme-str "
       "'configuration { filebrowser { directory: \"/etc\"; } }'",
       "Browse from /etc"},
      {NULL, NULL}},
     "rofi help recursivebrowser"},
    {"recursivebrowser",
     "Find a file under a directory by name and open it",
     {"rofi -show recursivebrowser [switches]"},
     "Lists every file under a directory, read in the background, so typing "
     "part of a path finds it at any depth. It starts in the configuration's "
     "recursivebrowser { directory: } or the current directory; Enter opens "
     "the file.",
     {{NULL, NULL}},
     {{"rofi -show recursivebrowser",
       "Find a file under the current directory"},
      {"rofi -show recursivebrowser -matching fuzzy",
       "The same, matching the typed letters in order"},
      {NULL, NULL}},
     "rofi help filebrowser"},
    {"matching",
     "How the typed text matches rows (-matching)",
     {"rofi -matching METHOD[,METHOD...] [switches]"},
     "Sets the matching method of every mode. A list sets the methods "
     "kb-matcher-up and kb-matcher-down step through, the first one in use. "
     "The default is normal.",
     {{"normal", "Each typed word appears somewhere in the row"},
      {"regex", "Each typed word is a regular expression"},
      {"glob", "Each typed word is a glob: * any text, ? one character"},
      {"fuzzy", "The typed letters appear in the row in that order"},
      {"prefix", "Each typed word starts a word of the row"},
      {NULL, NULL}},
     {{"rofi -show drun -matching fuzzy", "Find applications by a few letters"},
      {"rofi -show run -matching glob", "Match commands with * and ?"},
      {NULL, NULL}},
     "rofi help sorting-method"},
    {"sorting-method",
     "How rows are ordered while filtering (-sorting-method)",
     {"rofi -sort -sorting-method METHOD [switches]"},
     "Orders the rows that match by how well they match. Only with -sort; "
     "the default is normal.",
     {{"normal", "By edit distance to the typed text"},
      {"levenshtein", "The same as normal"},
      {"fzf", "fzf's scoring: runs of letters and word starts first"},
      {"fzf-v2", "fzf's newer, optimal scoring"},
      {"prefix", "The rows that start with the typed text first"},
      {NULL, NULL}},
     {{"rofi -show drun -sort -sorting-method fzf",
       "Best fzf matches first in the application list"},
      {"rofi -show run -sort -sorting-method prefix",
       "Commands starting with the typed text first"},
      {NULL, NULL}},
     "rofi help matching"},
    {"location",
     "Where on the monitor the window goes (-location)",
     {"rofi -location N [switches]"},
     "Places the window at one of nine points of the monitor; the theme's "
     "window { location: } does the same. The default is 0, the centre.",
     {{"0", "Centre"},
      {"1", "Top left"},
      {"2", "Top, centred"},
      {"3", "Top right"},
      {"4", "Right, centred"},
      {"5", "Bottom right"},
      {"6", "Bottom, centred"},
      {"7", "Bottom left"},
      {"8", "Left, centred"},
      {NULL, NULL}},
     {{"rofi -show drun -location 1", "The application list in the top left"},
      {"rofi -show window -location 6", "The window list at the bottom"},
      {NULL, NULL}},
     "man rofi-theme (window location)"},
    {"wayland-layer",
     "The Wayland layer the window is drawn in (-wayland-layer)",
     {"rofi -wayland-layer LAYER [switches]"},
     "Under Wayland, the layer-shell layer of rofi's window: which windows it "
     "shows above. The default is overlay. Not used on X11.",
     {{"background", "Below every window, with the wallpaper"},
      {"bottom", "Above the wallpaper, below normal windows"},
      {"top", "Above normal windows, below full screen ones"},
      {"overlay", "Above every window, full screen ones too"},
      {NULL, NULL}},
     {{"rofi -show drun -wayland-layer top",
       "Applications above windows, below full screen ones"},
      {"rofi -show drun -wayland-layer overlay",
       "Applications above everything (the default)"},
      {NULL, NULL}},
     "rofi -help (-normal-window)"},
    {"ellipsize-mode",
     "Where dmenu rows too long to fit are cut (-ellipsize-mode)",
     {"rofi -dmenu -ellipsize-mode MODE [switches]"},
     "Where a row too long for the list is cut and marked with an ellipsis. "
     "kb-ellipsize steps through the modes while the menu is open. The "
     "default is end.",
     {{"start", "Cut the start: the end of the row shows"},
      {"middle", "Cut the middle: both ends show"},
      {"end", "Cut the end: the start of the row shows"},
      {NULL, NULL}},
     {{"rofi -dmenu -ellipsize-mode start -input <(find ~ -maxdepth 3)",
       "Long paths cut at the start, so their file names show"},
      {"rofi -dmenu -ellipsize-mode middle -input /etc/services",
       "Rows cut in the middle"},
      {NULL, NULL}},
     "rofi -help (-keep-right)"},
    {"hotkeys-when-empty",
     "What a row's hotkey does while the filter is empty",
     {"rofi -dmenu -hotkeys-when-empty accept | select [switches]"},
     "Rows given a hotkey (\\0hotkey\\x1fK on the row) react to that key while "
     "nothing is typed: the key accepts the row or highlights it. Typing / "
     "starts filtering as usual.",
     {{"accept", "The hotkey accepts its row, as Enter on it"},
      {"select", "The hotkey highlights its row"},
      {NULL, NULL}},
     {{"rofi -dmenu -hotkeys-when-empty accept "
       "-input <(printf 'Lock\\0hotkey\\x1fl\\nSuspend\\0hotkey\\x1fs\\n')",
       "l picks Lock, s picks Suspend"},
      {"rofi -dmenu -hotkeys-when-empty select "
       "-input <(printf 'One\\0hotkey\\x1f1\\nTwo\\0hotkey\\x1f2\\n')",
       "1 and 2 highlight their row; Enter accepts it"},
      {NULL, NULL}},
     "man rofi-dmenu, man rofi-script"},
    {"persist-events",
     "Which more events a -persist menu writes on stdout",
     {"rofi -dmenu -persist -persist-events EVENT[,EVENT] [switches]"},
     "With -persist, rofi writes an event line for each accept and custom "
     "key. -persist-events adds lines for the events named, each a tab "
     "separated line starting with the event's name.",
     {{"select", "The highlighted row changed: select, tab, -format output"},
      {"input", "The typed text changed: input, tab, the text"},
      {NULL, NULL}},
     {{"rofi -dmenu -persist -persist-events select -input <(seq 10)",
       "Report every row highlighted, and each accept"},
      {"rofi -dmenu -persist -persist-events select,input -input <(seq 10)",
       "Report highlights and the typed text too"},
      {NULL, NULL}},
     "rofi -help (-persist, -control-socket)"},
    {"scroll-method",
     "How the list scrolls when the highlight moves off it",
     {"rofi -scroll-method N [switches]"},
     "How the list moves when the highlight leaves the rows shown. The "
     "default is 0.",
     {{"0", "By pages: the next page of rows"},
      {"1", "Centred: the highlighted row stays in the middle"},
      {"2", "Edge: one row at a time, as the highlight passes the edge"},
      {NULL, NULL}},
     {{"rofi -show run -scroll-method 2",
       "Scroll the command list a row at a time"},
      {"rofi -show run -scroll-method 1",
       "Keep the highlighted command centred"},
      {"rofi -show run -scroll-method 0", "Scroll the command list by pages"},
      {NULL, NULL}},
     "rofi -help (-cycle)"},
    {"theme",
     "The theme to draw the window with (-theme)",
     {"rofi -theme NAME | FILE [switches]"},
     "A theme by name is looked up as NAME.rasi in ~/.config/rofi/themes, "
     "then in rofi/themes under each XDG data directory "
     "(~/.local/share/rofi/themes first) and rofi's own theme directory. A "
     "path is read as it is. -theme-str adds rasi text on top.",
     {{"NAME", "A theme in the theme directories, without .rasi"},
      {"FILE", "A .rasi file"},
      {NULL, NULL}},
     {{"rofi -show drun -theme Arc-Dark", "Applications in the Arc-Dark theme"},
      {"rofi -show run -theme ~/.config/rofi/config.rasi",
       "Commands drawn with a theme file"},
      {"rofi -show drun -theme Arc-Dark -theme-str 'window { width: 40%; }'",
       "Arc-Dark, with a narrower window"},
      {NULL, NULL}},
     "man rofi-theme, rofi-theme-selector"},
};

/** The number of topics. */
#define N_TOPICS (sizeof(topics) / sizeof(topics[0]))

/** Bold, for headings and line 1's name. */
#define BOLD "\033[1m"
/** The end of BOLD. */
#define NOBOLD "\033[22m"
/** The accent color, for commands, switches and names. */
#define ACCENT "\033[36m"
/** The end of ACCENT. */
#define NOACCENT "\033[39m"
/** Underline, for placeholders. */
#define ULINE "\033[4m"
/** The end of ULINE. */
#define NOULINE "\033[24m"

/** @returns TRUE when s is an UPPERCASE placeholder (NAME, N, MODE). */
static gboolean is_placeholder(const char *s, size_t len) {
  if (len == 0) {
    return FALSE;
  }
  for (size_t i = 0; i < len; i++) {
    if (!(isupper((unsigned char)s[i]) || s[i] == '_')) {
      return FALSE;
    }
  }
  return TRUE;
}

/** Append n spaces to out. */
static void pad(GString *out, int n) {
  for (int i = 0; i < n; i++) {
    g_string_append_c(out, ' ');
  }
}

/**
 * Append text to out wrapped to width, the cursor being at column col;
 * continuation lines start at column indent. Ends with a newline.
 */
static void wrap(GString *out, const char *text, int col, int indent,
                 int width) {
  gchar **words = g_strsplit(text, " ", -1);
  gboolean line_start = TRUE;
  for (int i = 0; words[i] != NULL; i++) {
    if (words[i][0] == '\0') {
      continue;
    }
    int len = (int)g_utf8_strlen(words[i], -1);
    if (!line_start && col + 1 + len > width) {
      g_string_append_c(out, '\n');
      pad(out, indent);
      col = indent;
      line_start = TRUE;
    }
    if (!line_start) {
      g_string_append_c(out, ' ');
      col++;
    }
    g_string_append(out, words[i]);
    col += len;
    line_start = FALSE;
  }
  g_strfreev(words);
  g_string_append_c(out, '\n');
}

/** Append a section heading. */
static void heading(GString *out, const char *name, gboolean color) {
  g_string_append_printf(out, "\n%s%s:%s\n", color ? BOLD : "", name,
                         color ? NOBOLD : "");
}

/** Append one Usage line: the command, its subcommand and switches in the
 * accent color, placeholders underlined. */
static void usage_line(GString *out, const char *line, gboolean color) {
  g_string_append(out, "  ");
  if (!color) {
    g_string_append(out, line);
    g_string_append_c(out, '\n');
    return;
  }
  gchar **tokens = g_strsplit(line, " ", -1);
  for (int t = 0; tokens[t] != NULL; t++) {
    if (t > 0) {
      g_string_append_c(out, ' ');
    }
    const char *p = tokens[t];
    while (*p != '\0') {
      size_t sep = strspn(p, "[]|,.$");
      g_string_append_len(out, p, (gssize)sep);
      p += sep;
      size_t len = strcspn(p, "[]|,.$");
      if (len == 0) {
        continue;
      }
      if (t == 0 || p[0] == '-' ||
          (t == 1 && len == 4 && strncmp(p, "help", 4) == 0)) {
        g_string_append(out, ACCENT);
        g_string_append_len(out, p, (gssize)len);
        g_string_append(out, NOACCENT);
      } else if (is_placeholder(p, len)) {
        g_string_append(out, ULINE);
        g_string_append_len(out, p, (gssize)len);
        g_string_append(out, NOULINE);
      } else {
        g_string_append_len(out, p, (gssize)len);
      }
      p += len;
    }
  }
  g_strfreev(tokens);
  g_string_append_c(out, '\n');
}

/** Append a two-column table, its descriptions aligned and wrapped. */
static void table(GString *out, const HelpPair *rows, size_t n, int width,
                  gboolean color) {
  int name_width = 0;
  for (size_t i = 0; i < n; i++) {
    name_width = MAX(name_width, (int)g_utf8_strlen(rows[i].name, -1));
  }
  int column = 2 + name_width + 2;
  for (size_t i = 0; i < n; i++) {
    const char *name = rows[i].name;
    size_t len = strlen(name);
    g_string_append(out, "  ");
    if (color) {
      gboolean ph = is_placeholder(name, len);
      g_string_append(out, ph ? ULINE : ACCENT);
      g_string_append(out, name);
      g_string_append(out, ph ? NOULINE : NOACCENT);
    } else {
      g_string_append(out, name);
    }
    pad(out, column - 2 - (int)g_utf8_strlen(name, -1));
    wrap(out, rows[i].text, column, column, width);
  }
}

/** Append line 1, Usage, Description, Arguments, Examples and See also. */
static void render(GString *out, const char *name, const char *summary,
                   const char *const *usage, size_t n_usage,
                   const char *description, const HelpPair *arguments,
                   size_t n_arguments, const HelpPair *examples,
                   const char *see_also, int width, gboolean color) {
  g_string_append_printf(out, "%s%s%s - %s\n", color ? BOLD : "", name,
                         color ? NOBOLD : "", summary);
  heading(out, "Usage", color);
  for (size_t i = 0; i < n_usage; i++) {
    usage_line(out, usage[i], color);
  }
  heading(out, "Description", color);
  pad(out, 2);
  wrap(out, description, 2, 2, width);
  if (n_arguments > 0) {
    heading(out, "Arguments", color);
    table(out, arguments, n_arguments, width, color);
  }
  heading(out, "Examples", color);
  for (size_t i = 0; examples[i].name != NULL; i++) {
    g_string_append_printf(out, "  %s%s%s\n", color ? ACCENT : "",
                           examples[i].name, color ? NOACCENT : "");
    pad(out, 6);
    wrap(out, examples[i].text, 6, 6, width);
  }
  if (see_also != NULL) {
    heading(out, "See also", color);
    pad(out, 2);
    wrap(out, see_also, 2, 2, width);
  }
}

char *rofi_help_page(int width, gboolean color, const char *topic) {
  GString *out = g_string_new(NULL);
  if (topic == NULL || g_strcmp0(topic, "help") == 0) {
    static const char *const usage[] = {"rofi help [TOPIC]",
                                        "rofi help -h | --help"};
    static const HelpPair examples[] = {
        {"rofi help drun", "The drun mode: launching applications"},
        {"rofi help matching", "The matching methods -matching takes"},
        {"rofi -help", "Every switch, with its default, and the modes found"},
        {NULL, NULL}};
    HelpPair arguments[N_TOPICS];
    for (size_t i = 0; i < N_TOPICS; i++) {
      arguments[i].name = topics[i].name;
      arguments[i].text = topics[i].summary;
    }
    render(out, "rofi help", HELP_SUMMARY, usage, G_N_ELEMENTS(usage),
           "rofi -help lists every switch, in upstream rofi's layout. "
           "rofi help TOPIC explains a mode (the values of -show and -modes) "
           "or a switch that takes one of a fixed set of values. With no "
           "topic, help, -h or --help it prints this page.",
           arguments, N_TOPICS, examples, "rofi -help, man rofi, man rofi-help",
           width, color);
    return g_string_free(out, FALSE);
  }
  for (size_t i = 0; i < N_TOPICS; i++) {
    const HelpTopic *t = &topics[i];
    if (g_strcmp0(t->name, topic) != 0) {
      continue;
    }
    size_t n_usage = 0;
    while (n_usage < G_N_ELEMENTS(t->usage) && t->usage[n_usage] != NULL) {
      n_usage++;
    }
    size_t n_arguments = 0;
    while (t->arguments[n_arguments].name != NULL) {
      n_arguments++;
    }
    char *name = g_strconcat("rofi ", t->name, NULL);
    render(out, name, t->summary, t->usage, n_usage, t->description,
           t->arguments, n_arguments, t->examples, t->see_also, width, color);
    g_free(name);
    return g_string_free(out, FALSE);
  }
  g_string_free(out, TRUE);
  return NULL;
}

/** @returns The width to wrap to: $FZF_PREVIEW_COLUMNS, $COLUMNS, the
 * terminal's, at most 100; 80 when none is known. */
static int help_width(void) {
  static const char *const vars[] = {"FZF_PREVIEW_COLUMNS", "COLUMNS"};
  int width = 0;
  for (size_t i = 0; i < G_N_ELEMENTS(vars) && width <= 0; i++) {
    const char *v = g_getenv(vars[i]);
    if (v != NULL) {
      width = atoi(v);
    }
  }
  if (width <= 0) {
    struct winsize ws;
    if (isatty(STDOUT_FILENO) && ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0) {
      width = ws.ws_col;
    }
  }
  if (width <= 0) {
    width = 80;
  }
  return CLAMP(width, 40, 100);
}

/** @returns TRUE to color: stdout a terminal or CLICOLOR_FORCE set, and no
 * NO_COLOR. */
static gboolean help_color(void) {
  const char *no_color = g_getenv("NO_COLOR");
  if (no_color != NULL && no_color[0] != '\0') {
    return FALSE;
  }
  const char *force = g_getenv("CLICOLOR_FORCE");
  if (force != NULL && force[0] != '\0' && g_strcmp0(force, "0") != 0) {
    return TRUE;
  }
  return isatty(STDOUT_FILENO);
}

int rofi_help_main(int argc, char **argv) {
  const char *topic = argc > 0 ? argv[0] : NULL;
  if (g_strcmp0(topic, "-h") == 0 || g_strcmp0(topic, "--help") == 0 ||
      g_strcmp0(topic, "-help") == 0) {
    topic = NULL;
  }
  if (argc > 1 && g_strcmp0(argv[1], "-h") != 0 &&
      g_strcmp0(argv[1], "--help") != 0) {
    fprintf(stderr, "rofi help: one topic at a time (rofi help lists them)\n");
    return EXIT_FAILURE;
  }
  char *page = rofi_help_page(help_width(), help_color(), topic);
  if (page == NULL) {
    fprintf(stderr, "rofi help: no topic '%s' (rofi help lists them)\n", topic);
    return EXIT_FAILURE;
  }
  fputs(page, stdout);
  g_free(page);
  return EXIT_SUCCESS;
}
