#ifndef ROFI_HELP_H
#define ROFI_HELP_H

#include <glib.h>

/**
 * @defgroup ROFIHELP RofiHelp
 * @ingroup HELPERS
 *
 * The fork's `rofi help [TOPIC]` pages, in help-format v1: one page about
 * each mode (the values of -show and -modes) and about each switch that
 * takes one of a fixed set of values. The completions and the rofi-help(1)
 * man page are generated from these pages (completions/generate.py).
 * @{
 */

/**
 * @param argc The number of arguments after `help`.
 * @param argv The arguments after `help`.
 *
 * Print the help page of the topic in argv[0] to stdout, or the `rofi help`
 * page itself with no topic, `help`, `-h` or `--help`. Reads no
 * configuration and opens no display.
 *
 * @returns EXIT_SUCCESS, or EXIT_FAILURE (with an error on stderr) for an
 * unknown topic.
 */
int rofi_help_main(int argc, char **argv);

/**
 * @param width The width to wrap to.
 * @param color TRUE to color headings, names and placeholders.
 * @param topic The topic, or NULL for the `rofi help` page.
 *
 * @returns The page of topic as a newly allocated string, or NULL when
 * there is no such topic.
 */
char *rofi_help_page(int width, gboolean color, const char *topic);

/** @} */
#endif // ROFI_HELP_H
