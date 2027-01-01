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

/** The log domain of this mode. */
#include "config.h"
#define G_LOG_DOMAIN "Modes.DMenu.Control"

#include "modes/dmenu-control.h"

#include <errno.h>
#include <gio/gunixsocketaddress.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/un.h>

struct _DmenuControlParser {
  /** Rows command being read, or NULL. */
  DmenuControlCommand *pending;
  /** Rows still to read for pending. */
  unsigned int rows_left;
};

DmenuControlParser *dmenu_control_parser_new(void) {
  return g_new0(DmenuControlParser, 1);
}

void dmenu_control_command_free(DmenuControlCommand *cmd) {
  if (cmd == NULL) {
    return;
  }
  g_free(cmd->text);
  if (cmd->rows != NULL) {
    g_ptr_array_unref(cmd->rows);
  }
  g_free(cmd);
}

void dmenu_control_parser_free(DmenuControlParser *parser) {
  if (parser == NULL) {
    return;
  }
  dmenu_control_command_free(parser->pending);
  g_free(parser);
}

static DmenuControlCommand *command_new(DmenuControlType type) {
  DmenuControlCommand *cmd = g_new0(DmenuControlCommand, 1);
  cmd->type = type;
  return cmd;
}

static DmenuControlCommand *command_error(const char *format, ...)
    G_GNUC_PRINTF(1, 2);
static DmenuControlCommand *command_error(const char *format, ...) {
  DmenuControlCommand *cmd = command_new(DMENU_CONTROL_ERROR);
  va_list ap;
  va_start(ap, format);
  cmd->text = g_strdup_vprintf(format, ap);
  va_end(ap);
  return cmd;
}

/**
 * Parse an unsigned decimal number that makes up all of str.
 */
static gboolean parse_index(const char *str, unsigned int *out) {
  guint64 value = 0;
  if (str == NULL || *str == '\0' ||
      !g_ascii_string_to_unsigned(str, 10, 0, G_MAXUINT32, &value, NULL)) {
    return FALSE;
  }
  *out = (unsigned int)value;
  return TRUE;
}

DmenuControlCommand *dmenu_control_parser_feed(DmenuControlParser *parser,
                                               const char *line, gsize len) {
  // Inside a rows command: the line is a row, taken as is.
  if (parser->pending != NULL) {
    g_ptr_array_add(parser->pending->rows, g_bytes_new(line, len));
    parser->rows_left--;
    if (parser->rows_left > 0) {
      return NULL;
    }
    DmenuControlCommand *cmd = parser->pending;
    parser->pending = NULL;
    return cmd;
  }

  if (memchr(line, '\0', len) != NULL) {
    return command_error("Unexpected NUL in a command line.");
  }
  char *copy = g_strndup(line, len);
  // Tolerate CRLF senders.
  if (len > 0 && copy[len - 1] == '\r') {
    copy[len - 1] = '\0';
  }
  char *arg = strchr(copy, ' ');
  if (arg != NULL) {
    *arg = '\0';
    arg++;
  }
  DmenuControlCommand *cmd = NULL;
  if (g_strcmp0(copy, "message") == 0 || g_strcmp0(copy, "prompt") == 0) {
    cmd = command_new(copy[0] == 'm' ? DMENU_CONTROL_MESSAGE
                                     : DMENU_CONTROL_PROMPT);
    cmd->text = g_strcompress(arg != NULL ? arg : "");
  } else if (g_strcmp0(copy, "select") == 0 || g_strcmp0(copy, "flash") == 0) {
    cmd = command_new(copy[0] == 's' ? DMENU_CONTROL_SELECT
                                     : DMENU_CONTROL_FLASH);
    if (!parse_index(arg, &(cmd->index))) {
      dmenu_control_command_free(cmd);
      cmd = command_error("%s needs a row number, got: '%s'", copy,
                          arg != NULL ? arg : "");
    }
  } else if (g_strcmp0(copy, "breadcrumb") == 0) {
    // The path as is; dmenu splits it on its -breadcrumb-delim.
    cmd = command_new(DMENU_CONTROL_BREADCRUMB);
    cmd->text = g_strdup(arg ? arg : "");
  } else if (g_strcmp0(copy, "theme") == 0) {
    // Rasi has its own escapes: pass the string on untouched.
    if (arg == NULL || *arg == '\0') {
      cmd = command_error("theme needs a theme string.");
    } else {
      cmd = command_new(DMENU_CONTROL_THEME);
      cmd->text = g_strdup(arg);
    }
  } else if (g_strcmp0(copy, "layout") == 0) {
    // No theme: rebuild from the theme as it stands.
    cmd = command_new(DMENU_CONTROL_LAYOUT);
    cmd->text = g_strdup(arg ? arg : "");
  } else if (g_strcmp0(copy, "keys") == 0) {
    // No assignments: every binding back to its startup keys.
    cmd = command_new(DMENU_CONTROL_KEYS);
    cmd->text = g_strdup(arg ? arg : "");
  } else if (g_strcmp0(copy, "multi") == 0) {
    gboolean on = g_strcmp0(arg, "on") == 0;
    if (on || g_strcmp0(arg, "off") == 0) {
      cmd = command_new(DMENU_CONTROL_MULTI);
      cmd->index = on ? 1 : 0;
    } else {
      cmd = command_error("multi needs on or off, got: '%s'",
                          arg != NULL ? arg : "");
    }
  } else if (g_strcmp0(copy, "close") == 0) {
    cmd = command_new(DMENU_CONTROL_CLOSE);
  } else if (g_strcmp0(copy, "rows") == 0) {
    unsigned int count = 0;
    if (!parse_index(arg, &count)) {
      cmd = command_error("rows needs a row count, got: '%s'",
                          arg != NULL ? arg : "");
    } else {
      DmenuControlCommand *rows = command_new(DMENU_CONTROL_ROWS);
      rows->rows =
          g_ptr_array_new_with_free_func((GDestroyNotify)g_bytes_unref);
      if (count == 0) {
        cmd = rows;
      } else {
        parser->pending = rows;
        parser->rows_left = count;
      }
    }
  } else {
    cmd = command_error("Unknown command: '%s'", copy);
  }
  g_free(copy);
  return cmd;
}

/** One client connection. */
typedef struct {
  DmenuControl *control;
  GSocketConnection *connection;
  GDataInputStream *input;
  GCancellable *cancellable;
  DmenuControlParser *parser;
} ControlClient;

struct _DmenuControl {
  char *path;
  GSocketService *service;
  DmenuControlHandler handler;
  gpointer data;
  /** Open ControlClient connections. */
  GList *clients;
};

static void client_free(ControlClient *client) {
  g_cancellable_cancel(client->cancellable);
  g_object_unref(client->cancellable);
  g_object_unref(client->input);
  g_io_stream_close(G_IO_STREAM(client->connection), NULL, NULL);
  g_object_unref(client->connection);
  dmenu_control_parser_free(client->parser);
  g_free(client);
}

static void client_read_next(ControlClient *client);

/** The next line when all of it was received already, else NULL. */
static char *client_buffered_line(ControlClient *client, gsize *len) {
  gsize count = 0;
  const void *buffer = g_buffered_input_stream_peek_buffer(
      G_BUFFERED_INPUT_STREAM(client->input), &count);
  if (count == 0 || memchr(buffer, '\n', count) == NULL) {
    return NULL;
  }
  return g_data_input_stream_read_line(client->input, len, NULL, NULL);
}

static void client_line_read(GObject *source, GAsyncResult *res,
                             gpointer user_data) {
  gsize len = 0;
  GError *error = NULL;
  char *line = g_data_input_stream_read_line_finish(G_DATA_INPUT_STREAM(source),
                                                    res, &len, &error);
  if (g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED)) {
    // The client was freed by dmenu_control_stop().
    g_error_free(error);
    return;
  }
  ControlClient *client = user_data;
  if (line == NULL) {
    // End of stream or error: drop the client.
    if (error != NULL) {
      g_debug("Control connection error: %s", error->message);
      g_error_free(error);
    }
    client->control->clients = g_list_remove(client->control->clients, client);
    client_free(client);
    return;
  }
  // The handler may close the menu, which stops the control channel and
  // frees the client: its cancellable then says so.
  DmenuControl *control = client->control;
  GCancellable *alive = g_object_ref(client->cancellable);
  // All lines received so far in one go, with no other event in between: the
  // commands sent together then show together.
  while (line != NULL) {
    DmenuControlCommand *cmd =
        dmenu_control_parser_feed(client->parser, line, len);
    g_free(line);
    if (cmd != NULL) {
      if (cmd->type == DMENU_CONTROL_ERROR) {
        g_warning("Control socket: %s", cmd->text);
      } else {
        control->handler(cmd, control->data);
      }
      dmenu_control_command_free(cmd);
    }
    line = g_cancellable_is_cancelled(alive)
               ? NULL
               : client_buffered_line(client, &len);
  }
  if (!g_cancellable_is_cancelled(alive)) {
    client_read_next(client);
  }
  g_object_unref(alive);
}

static void client_read_next(ControlClient *client) {
  g_data_input_stream_read_line_async(client->input, G_PRIORITY_DEFAULT,
                                      client->cancellable, client_line_read,
                                      client);
}

static gboolean control_incoming(G_GNUC_UNUSED GSocketService *service,
                                 GSocketConnection *connection,
                                 G_GNUC_UNUSED GObject *source_object,
                                 gpointer user_data) {
  DmenuControl *control = user_data;
  ControlClient *client = g_new0(ControlClient, 1);
  client->control = control;
  client->connection = g_object_ref(connection);
  client->input = g_data_input_stream_new(
      g_io_stream_get_input_stream(G_IO_STREAM(connection)));
  g_data_input_stream_set_newline_type(client->input,
                                       G_DATA_STREAM_NEWLINE_TYPE_LF);
  client->cancellable = g_cancellable_new();
  client->parser = dmenu_control_parser_new();
  control->clients = g_list_prepend(control->clients, client);
  client_read_next(client);
  return TRUE;
}

/**
 * Make room for the socket at path: remove a stale socket, refuse anything
 * else.
 */
static gboolean control_clear_path(const char *path, GError **error) {
  GStatBuf st;
  if (g_lstat(path, &st) != 0) {
    if (errno == ENOENT) {
      return TRUE;
    }
    g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                "Cannot use control socket %s: %s", path, g_strerror(errno));
    return FALSE;
  }
  if (!S_ISSOCK(st.st_mode)) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_EXISTS,
                "Control socket path %s exists and is not a socket.", path);
    return FALSE;
  }
  // A socket: in use if something accepts a connection on it.
  GSocketClient *probe = g_socket_client_new();
  GSocketAddress *address = g_unix_socket_address_new(path);
  GSocketConnection *conn =
      g_socket_client_connect(probe, G_SOCKET_CONNECTABLE(address), NULL, NULL);
  g_object_unref(address);
  g_object_unref(probe);
  if (conn != NULL) {
    g_io_stream_close(G_IO_STREAM(conn), NULL, NULL);
    g_object_unref(conn);
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_ADDRESS_IN_USE,
                "Control socket %s is in use by another rofi.", path);
    return FALSE;
  }
  if (g_unlink(path) != 0) {
    g_set_error(error, G_IO_ERROR, g_io_error_from_errno(errno),
                "Cannot remove stale control socket %s: %s", path,
                g_strerror(errno));
    return FALSE;
  }
  return TRUE;
}

DmenuControl *dmenu_control_start(const char *path, DmenuControlHandler handler,
                                  gpointer data, GError **error) {
  // GLib cuts a longer path short: the socket would get another name.
  const gsize max_path = sizeof(((struct sockaddr_un *)0)->sun_path) - 1;
  if (strlen(path) > max_path) {
    g_set_error(error, G_IO_ERROR, G_IO_ERROR_FILENAME_TOO_LONG,
                "Control socket path too long (%" G_GSIZE_FORMAT
                " bytes, at most %" G_GSIZE_FORMAT "): %s",
                strlen(path), max_path, path);
    return NULL;
  }
  if (!control_clear_path(path, error)) {
    return NULL;
  }
  GSocketService *service = g_socket_service_new();
  GSocketAddress *address = g_unix_socket_address_new(path);
  // Only the user may connect, from the start.
  mode_t mask = umask(077);
  gboolean ok = g_socket_listener_add_address(
      G_SOCKET_LISTENER(service), address, G_SOCKET_TYPE_STREAM,
      G_SOCKET_PROTOCOL_DEFAULT, NULL, NULL, error);
  umask(mask);
  g_object_unref(address);
  if (!ok) {
    g_object_unref(service);
    return NULL;
  }
  g_chmod(path, 0600);

  DmenuControl *control = g_new0(DmenuControl, 1);
  control->path = g_strdup(path);
  control->service = service;
  control->handler = handler;
  control->data = data;
  g_signal_connect(service, "incoming", G_CALLBACK(control_incoming), control);
  g_socket_service_start(service);
  return control;
}

void dmenu_control_stop(DmenuControl *control) {
  if (control == NULL) {
    return;
  }
  g_socket_service_stop(control->service);
  g_socket_listener_close(G_SOCKET_LISTENER(control->service));
  g_object_unref(control->service);
  g_list_free_full(control->clients, (GDestroyNotify)client_free);
  g_unlink(control->path);
  g_free(control->path);
  g_free(control);
}
