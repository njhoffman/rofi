/*
 * rofi
 *
 * MIT/X11 License
 * Copyright 2013-2023 Qball Cow <qball@gmpclient.org>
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

// The dmenu control channel: line parser and unix socket listener.

#include "modes/dmenu-control.h"
#include <assert.h>
#include <gio/gio.h>
#include <gio/gunixsocketaddress.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>

static unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }

static DmenuControlCommand *feed(DmenuControlParser *p, const char *line) {
  return dmenu_control_parser_feed(p, line, strlen(line));
}

static gboolean row_is(DmenuControlCommand *cmd, guint i, const char *data,
                       gsize len) {
  gsize got = 0;
  const char *bytes = g_bytes_get_data(g_ptr_array_index(cmd->rows, i), &got);
  return got == len && (len == 0 || memcmp(bytes, data, len) == 0);
}

static void test_parser(void) {
  DmenuControlParser *p = dmenu_control_parser_new();
  DmenuControlCommand *cmd = feed(p, "message line one\\nline <b>two</b>");
  TASSERT(cmd->type == DMENU_CONTROL_MESSAGE);
  TASSERT(g_strcmp0(cmd->text, "line one\nline <b>two</b>") == 0);
  dmenu_control_command_free(cmd);

  cmd = feed(p, "message");
  TASSERT(cmd->type == DMENU_CONTROL_MESSAGE && g_strcmp0(cmd->text, "") == 0);
  dmenu_control_command_free(cmd);

  cmd = feed(p, "prompt Pick one\r");
  TASSERT(cmd->type == DMENU_CONTROL_PROMPT);
  TASSERT(g_strcmp0(cmd->text, "Pick one") == 0);
  dmenu_control_command_free(cmd);

  cmd = feed(p, "flash 3");
  TASSERT(cmd != NULL && cmd->type == DMENU_CONTROL_FLASH && cmd->index == 3);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "select 12");
  TASSERT(cmd->type == DMENU_CONTROL_SELECT && cmd->index == 12);
  dmenu_control_command_free(cmd);
  const char *bad_selects[] = {
      "flash",      "flash x",           "select", "select x", "select -1",
      "select 1 2", "select 99999999999"};
  for (unsigned int i = 0; i < G_N_ELEMENTS(bad_selects); i++) {
    cmd = feed(p, bad_selects[i]);
    TASSERT(cmd->type == DMENU_CONTROL_ERROR);
    dmenu_control_command_free(cmd);
  }

  // Theme strings keep their rasi escapes.
  cmd = feed(p, "theme textbox-x { content: \"a \\\"b\\\"\"; }");
  TASSERT(cmd->type == DMENU_CONTROL_THEME);
  TASSERT(g_strcmp0(cmd->text, "textbox-x { content: \"a \\\"b\\\"\"; }") == 0);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "theme");
  TASSERT(cmd->type == DMENU_CONTROL_ERROR);
  dmenu_control_command_free(cmd);

  // Breadcrumb paths are passed as is; empty hides it.
  cmd = feed(p, "breadcrumb Music/Genres");
  TASSERT(cmd->type == DMENU_CONTROL_BREADCRUMB);
  TASSERT(g_strcmp0(cmd->text, "Music/Genres") == 0);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "breadcrumb");
  TASSERT(cmd->type == DMENU_CONTROL_BREADCRUMB);
  TASSERT(g_strcmp0(cmd->text, "") == 0);
  dmenu_control_command_free(cmd);

  cmd = feed(p, "close");
  TASSERT(cmd->type == DMENU_CONTROL_CLOSE);
  dmenu_control_command_free(cmd);

  cmd = feed(p, "multi on");
  TASSERT(cmd->type == DMENU_CONTROL_MULTI && cmd->index == 1);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "multi off");
  TASSERT(cmd->type == DMENU_CONTROL_MULTI && cmd->index == 0);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "multi");
  TASSERT(cmd->type == DMENU_CONTROL_ERROR);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "multi yes");
  TASSERT(cmd->type == DMENU_CONTROL_ERROR && strstr(cmd->text, "yes"));
  dmenu_control_command_free(cmd);

  cmd = feed(p, "bogus arg");
  TASSERT(cmd->type == DMENU_CONTROL_ERROR && strstr(cmd->text, "bogus"));
  dmenu_control_command_free(cmd);

  // Rows: counted lines, taken verbatim, NUL and all.
  TASSERT(feed(p, "rows 3") == NULL);
  TASSERT(feed(p, "close") == NULL);
  const char row[] = "b\0icon\x1f"
                     "folder";
  TASSERT(dmenu_control_parser_feed(p, row, sizeof(row) - 1) == NULL);
  cmd = feed(p, "");
  TASSERT(cmd != NULL && cmd->type == DMENU_CONTROL_ROWS);
  TASSERT(cmd->rows->len == 3);
  TASSERT(row_is(cmd, 0, "close", 5));
  TASSERT(row_is(cmd, 1, row, sizeof(row) - 1));
  TASSERT(row_is(cmd, 2, "", 0));
  dmenu_control_command_free(cmd);

  cmd = feed(p, "rows 0");
  TASSERT(cmd->type == DMENU_CONTROL_ROWS && cmd->rows->len == 0);
  dmenu_control_command_free(cmd);
  cmd = feed(p, "rows many");
  TASSERT(cmd->type == DMENU_CONTROL_ERROR);
  dmenu_control_command_free(cmd);

  // A NUL outside rows is rejected.
  cmd = dmenu_control_parser_feed(p, "close\0x", 7);
  TASSERT(cmd->type == DMENU_CONTROL_ERROR);
  dmenu_control_command_free(cmd);

  // Freeing with a partly read rows command does not leak or crash.
  TASSERT(feed(p, "rows 2") == NULL);
  dmenu_control_parser_free(p);
}

typedef struct {
  GMainLoop *loop;
  GPtrArray *seen;
  unsigned int expect;
} SocketTest;

static void on_command(DmenuControlCommand *cmd, gpointer data) {
  SocketTest *t = data;
  char *desc = NULL;
  switch (cmd->type) {
  case DMENU_CONTROL_MESSAGE:
    desc = g_strdup_printf("message:%s", cmd->text);
    break;
  case DMENU_CONTROL_ROWS:
    desc = g_strdup_printf("rows:%u", cmd->rows->len);
    break;
  case DMENU_CONTROL_SELECT:
    desc = g_strdup_printf("select:%u", cmd->index);
    break;
  case DMENU_CONTROL_CLOSE:
    desc = g_strdup("close");
    break;
  default:
    desc = g_strdup("other");
    break;
  }
  g_ptr_array_add(t->seen, desc);
  if (t->seen->len == t->expect) {
    g_main_loop_quit(t->loop);
  }
}

static gboolean on_timeout(gpointer data) {
  g_main_loop_quit(((SocketTest *)data)->loop);
  return G_SOURCE_REMOVE;
}

static void send_to(const char *path, const char *data, gsize len) {
  GSocketClient *client = g_socket_client_new();
  GSocketAddress *address = g_unix_socket_address_new(path);
  GSocketConnection *conn = g_socket_client_connect(
      client, G_SOCKET_CONNECTABLE(address), NULL, NULL);
  assert(conn != NULL);
  GOutputStream *out = g_io_stream_get_output_stream(G_IO_STREAM(conn));
  assert(g_output_stream_write_all(out, data, len, NULL, NULL, NULL));
  g_io_stream_close(G_IO_STREAM(conn), NULL, NULL);
  g_object_unref(conn);
  g_object_unref(address);
  g_object_unref(client);
}

static void test_socket(void) {
  char *dir = g_dir_make_tmp("rofi-dmenu-control-XXXXXX", NULL);
  char *path = g_build_filename(dir, "sock", NULL);
  SocketTest t = {g_main_loop_new(NULL, FALSE),
                  g_ptr_array_new_with_free_func(g_free), 4};
  GError *error = NULL;

  DmenuControl *control = dmenu_control_start(path, on_command, &t, &error);
  TASSERT(control != NULL && error == NULL);
  GStatBuf st;
  TASSERT(g_stat(path, &st) == 0 && (st.st_mode & 0777) == 0600);

  // A second listener on a live socket is refused.
  DmenuControl *second = dmenu_control_start(path, on_command, &t, &error);
  TASSERT(second == NULL && error != NULL);
  TASSERT(g_error_matches(error, G_IO_ERROR, G_IO_ERROR_ADDRESS_IN_USE));
  g_clear_error(&error);

  const char msg[] = "message hi\nrows 2\na\nb\0meta\x1fx\nbogus\nselect 1\n";
  send_to(path, msg, sizeof(msg) - 1);
  send_to(path, "close\n", 6);
  guint timeout = g_timeout_add_seconds(5, on_timeout, &t);
  g_main_loop_run(t.loop);
  g_source_remove(timeout);
  TASSERT(t.seen->len == 4);
  // Commands of one connection keep their order; connections may interleave.
  int pos_message = -1, pos_rows = -1, pos_select = -1, pos_close = -1;
  for (guint i = 0; i < t.seen->len; i++) {
    const char *d = g_ptr_array_index(t.seen, i);
    if (g_strcmp0(d, "message:hi") == 0) {
      pos_message = (int)i;
    } else if (g_strcmp0(d, "rows:2") == 0) {
      pos_rows = (int)i;
    } else if (g_strcmp0(d, "select:1") == 0) {
      pos_select = (int)i;
    } else if (g_strcmp0(d, "close") == 0) {
      pos_close = (int)i;
    }
  }
  TASSERT(pos_message >= 0 && pos_close >= 0);
  TASSERT(pos_message < pos_rows && pos_rows < pos_select);

  dmenu_control_stop(control);
  TASSERT(!g_file_test(path, G_FILE_TEST_EXISTS));

  // A regular file at the path is left alone.
  assert(g_file_set_contents(path, "keep", -1, NULL));
  control = dmenu_control_start(path, on_command, &t, &error);
  TASSERT(control == NULL && error != NULL);
  g_clear_error(&error);
  char *content = NULL;
  TASSERT(g_file_get_contents(path, &content, NULL, NULL) &&
          g_strcmp0(content, "keep") == 0);
  g_free(content);
  g_unlink(path);

  // A path over 107 bytes is refused, and leaves nothing behind.
  char *name = g_strnfill(120, 'x');
  char *long_path = g_build_filename(dir, name, NULL);
  control = dmenu_control_start(long_path, on_command, &t, &error);
  TASSERT(control == NULL);
  TASSERT(g_error_matches(error, G_IO_ERROR, G_IO_ERROR_FILENAME_TOO_LONG));
  g_clear_error(&error);
  g_free(long_path);
  g_free(name);
  // The longest one works.
  name = g_strnfill(107 - strlen(dir) - 1, 'y');
  long_path = g_build_filename(dir, name, NULL);
  assert(strlen(long_path) == 107);
  control = dmenu_control_start(long_path, on_command, &t, &error);
  TASSERT(control != NULL && error == NULL);
  TASSERT(g_file_test(long_path, G_FILE_TEST_EXISTS));
  dmenu_control_stop(control);
  TASSERT(!g_file_test(long_path, G_FILE_TEST_EXISTS));
  g_free(long_path);
  g_free(name);

  g_ptr_array_unref(t.seen);
  g_main_loop_unref(t.loop);
  // Empty: no shortened socket was left.
  TASSERT(g_rmdir(dir) == 0);
  g_free(path);
  g_free(dir);
}

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {
  test_parser();
  test_socket();
  return EXIT_SUCCESS;
}
