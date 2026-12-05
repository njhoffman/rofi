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
#define G_LOG_DOMAIN "PreviewCommand"

#include "preview-command.h"
#include <gio/gio.h>
#include <signal.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

struct PreviewCommand {
  GSubprocess *proc;
  GInputStream *out;
  GCancellable *cancel;
  GByteArray *buf;
  gboolean truncated;
  PreviewCommandDone done;
  void *data;
  /** The error to report when the command could not start. */
  char *error;
};

/** Kill the command with everything it started (its process group). */
static void preview_command_kill(PreviewCommand *pc) {
  const char *id =
      pc->proc != NULL ? g_subprocess_get_identifier(pc->proc) : NULL;
  if (id != NULL) {
    pid_t pid = (pid_t)strtol(id, NULL, 10);
    if (pid > 0) {
      kill(-pid, SIGKILL);
    }
  }
}

/** In the child: lead a new process group, so it can be killed whole. */
static void preview_command_child_setup(G_GNUC_UNUSED gpointer data) {
  setpgid(0, 0);
}

static void preview_command_free(PreviewCommand *pc) {
  if (pc->proc != NULL) {
    // Still running (cancelled, or stopped at the output cap).
    preview_command_kill(pc);
    g_object_unref(pc->proc);
  }
  g_free(pc->error);
  g_clear_object(&(pc->cancel));
  if (pc->buf != NULL) {
    g_byte_array_free(pc->buf, TRUE);
  }
  g_free(pc);
}

static void preview_command_finish(PreviewCommand *pc) {
  g_byte_array_append(pc->buf, (const guint8 *)"", 1);
  pc->done((const char *)pc->buf->data, pc->buf->len - 1, pc->truncated,
           pc->data);
  preview_command_free(pc);
}

static void preview_command_read_cb(GObject *source, GAsyncResult *res,
                                    gpointer user_data) {
  PreviewCommand *pc = user_data;
  GError *error = NULL;
  GBytes *bytes =
      g_input_stream_read_bytes_finish(G_INPUT_STREAM(source), res, &error);
  if (g_cancellable_is_cancelled(pc->cancel)) {
    // preview_command_cancel() handed pc over to be freed here, even when
    // this read finished before the cancellation.
    g_clear_error(&error);
    if (bytes != NULL) {
      g_bytes_unref(bytes);
    }
    preview_command_free(pc);
    return;
  }
  if (bytes == NULL || g_bytes_get_size(bytes) == 0) {
    if (error != NULL) {
      g_debug("read failed: %s", error->message);
      g_error_free(error);
    }
    if (bytes != NULL) {
      g_bytes_unref(bytes);
    }
    preview_command_finish(pc);
    return;
  }
  gsize len = 0;
  const guint8 *d = g_bytes_get_data(bytes, &len);
  gsize room = PREVIEW_COMMAND_MAX_OUTPUT - pc->buf->len;
  g_byte_array_append(pc->buf, d, MIN(len, room));
  g_bytes_unref(bytes);
  if (len >= room) {
    pc->truncated = TRUE;
    preview_command_finish(pc);
    return;
  }
  g_input_stream_read_bytes_async(pc->out, 8192, G_PRIORITY_DEFAULT,
                                  pc->cancel, preview_command_read_cb, pc);
}

static gboolean preview_command_error_cb(gpointer user_data) {
  PreviewCommand *pc = user_data;
  if (g_cancellable_is_cancelled(pc->cancel)) {
    preview_command_free(pc);
    return G_SOURCE_REMOVE;
  }
  g_byte_array_append(pc->buf, (const guint8 *)pc->error, strlen(pc->error));
  preview_command_finish(pc);
  return G_SOURCE_REMOVE;
}

PreviewCommand *preview_command_run(const char *cmd, PreviewCommandDone done,
                                    void *data) {
  PreviewCommand *pc = g_new0(PreviewCommand, 1);
  pc->done = done;
  pc->data = data;
  pc->cancel = g_cancellable_new();
  pc->buf = g_byte_array_new();
  GError *error = NULL;
  GSubprocessLauncher *launcher = g_subprocess_launcher_new(
      G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_MERGE);
  g_subprocess_launcher_set_child_setup(
      launcher, preview_command_child_setup, NULL, NULL);
  pc->proc = g_subprocess_launcher_spawn(launcher, &error, "sh", "-c", cmd,
                                         NULL);
  g_object_unref(launcher);
  if (pc->proc == NULL) {
    pc->error = g_strdup_printf("Failed to run the preview command: %s",
                                error ? error->message : "unknown error");
    g_clear_error(&error);
    g_idle_add(preview_command_error_cb, pc);
    return pc;
  }
  // Reap the child whenever it exits; nothing waits on its status.
  g_subprocess_wait_async(pc->proc, NULL, NULL, NULL);
  pc->out = g_subprocess_get_stdout_pipe(pc->proc);
  g_input_stream_read_bytes_async(pc->out, 8192, G_PRIORITY_DEFAULT,
                                  pc->cancel, preview_command_read_cb, pc);
  return pc;
}

void preview_command_cancel(PreviewCommand *pc) {
  if (pc == NULL) {
    return;
  }
  // The pending read (or error idle) sees the cancellation and frees pc.
  preview_command_kill(pc);
  g_cancellable_cancel(pc->cancel);
}
