/*
 * rofi
 *
 * MIT/X11 License
 * Copyright © 2013-2017 Qball Cow <qball@gmpclient.org>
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
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 */

#ifndef ROFI_MODE_DMENU_CONTROL_H
#define ROFI_MODE_DMENU_CONTROL_H

#include <gio/gio.h>
#include <glib.h>

/**
 * @defgroup DMenuControl DMenu control channel
 * @ingroup DMENU
 *
 * Commands sent to an open dmenu over a unix socket (-control-socket), one
 * per line:
 *
 * - `message <markup>`: replace the message (-mesg); \\n is a newline.
 * - `prompt <text>`: replace the prompt (-p); \\n is a newline.
 * - `rows <N>`: the next N lines replace all rows, in the dmenu input
 *   format (row options after a \\0 included).
 * - `select <N>`: highlight row N (0 based).
 * - `flash <N>`: flash row N (0 based), as an accepted row does.
 * - `theme <rasi>`: parse a theme string into the live theme (taken as is,
 *   rasi escapes included).
 * - `breadcrumb <path>`: replace the breadcrumb path, crumbs split on the
 *   -breadcrumb-delim separator (default /); empty to hide it.
 * - `multi <on|off>`: turn -multi-select on or off.
 * - `close`: close the menu, as if cancelled.
 *
 * @{
 */

/** The kind of a control command. */
typedef enum {
  /** An invalid line; text holds the reason. */
  DMENU_CONTROL_ERROR,
  /** Replace the message. */
  DMENU_CONTROL_MESSAGE,
  /** Replace the prompt. */
  DMENU_CONTROL_PROMPT,
  /** Replace all rows. */
  DMENU_CONTROL_ROWS,
  /** Highlight a row. */
  DMENU_CONTROL_SELECT,
  /** Flash a row. */
  DMENU_CONTROL_FLASH,
  /** Apply a theme string. */
  DMENU_CONTROL_THEME,
  /** Replace the breadcrumb path. */
  DMENU_CONTROL_BREADCRUMB,
  /** Close the menu. */
  DMENU_CONTROL_CLOSE,
  /** Rebind keys; text holds the `name=keys` assignments. */
  DMENU_CONTROL_KEYS,
  /** Apply a theme string (possibly empty) and rebuild the widgets. */
  DMENU_CONTROL_LAYOUT,
  /** Turn multi-select on (index 1) or off (index 0). */
  DMENU_CONTROL_MULTI,
} DmenuControlType;

/** One parsed control command. */
typedef struct {
  /** What to do. */
  DmenuControlType type;
  /** Message or prompt (escapes decoded), theme string (as is) or error. */
  char *text;
  /** For rows: GBytes per row, as read (may contain \\0). */
  GPtrArray *rows;
  /** For select and flash: the row index; for multi: 1 for on, 0 for off. */
  unsigned int index;
} DmenuControlCommand;

/** Line parser state for one connection. */
typedef struct _DmenuControlParser DmenuControlParser;

/**
 * @returns a new parser, free with dmenu_control_parser_free().
 */
DmenuControlParser *dmenu_control_parser_new(void);

/**
 * @param parser The parser.
 *
 * Free the parser and any partly read command.
 */
void dmenu_control_parser_free(DmenuControlParser *parser);

/**
 * @param parser The parser.
 * @param line One line without its newline; may contain \\0.
 * @param len Length of line in bytes.
 *
 * Feed one line.
 *
 * @returns the completed command (free with dmenu_control_command_free()), or
 * NULL while the rows of a `rows` command are still being read.
 */
DmenuControlCommand *dmenu_control_parser_feed(DmenuControlParser *parser,
                                               const char *line, gsize len);

/**
 * @param cmd The command to free (NULL is fine).
 */
void dmenu_control_command_free(DmenuControlCommand *cmd);

/**
 * Called on the main loop for each command received.
 */
typedef void (*DmenuControlHandler)(DmenuControlCommand *cmd, gpointer data);

/** A listening control socket. */
typedef struct _DmenuControl DmenuControl;

/**
 * @param path The socket path to listen on.
 * @param handler Called with each command; the command is freed after it.
 * @param data Passed to handler.
 * @param error Set on failure.
 *
 * Listen on a unix socket. A stale socket file at path (no listener) is
 * replaced; a live socket or any other file at path is an error.
 *
 * @returns the listener, or NULL on error.
 */
DmenuControl *dmenu_control_start(const char *path, DmenuControlHandler handler,
                                  gpointer data, GError **error);

/**
 * @param control The listener (NULL is fine).
 *
 * Stop listening, close open connections and remove the socket file.
 */
void dmenu_control_stop(DmenuControl *control);

/** @} */
#endif // ROFI_MODE_DMENU_CONTROL_H
