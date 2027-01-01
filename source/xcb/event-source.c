/*
 * rofi
 *
 * MIT/X11 License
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

#include "xcb-event-source.h"
#include <stdlib.h>

struct _XcbEventSource {
  GSource source;
  xcb_connection_t *connection;
  gpointer fd;
  /** Events read and not dispatched yet. */
  GQueue *events;
};

static gboolean event_source_prepare(GSource *source, gint *timeout) {
  XcbEventSource *self = (XcbEventSource *)source;
  // Flushing reads too when the server has something to say, as does any wait
  // for a reply since the last round: take what that left in xcb's queue now,
  // the poll that follows only wakes up for what is still to be read.
  xcb_flush(self->connection);
  xcb_generic_event_t *event;
  while ((event = xcb_poll_for_queued_event(self->connection)) != NULL) {
    g_queue_push_tail(self->events, event);
  }
  *timeout = -1;
  return !g_queue_is_empty(self->events);
}

static gboolean event_source_check(GSource *source) {
  XcbEventSource *self = (XcbEventSource *)source;
  if (g_source_query_unix_fd(source, self->fd) != 0) {
    xcb_generic_event_t *event;
    while ((event = xcb_poll_for_event(self->connection)) != NULL) {
      g_queue_push_tail(self->events, event);
    }
    if (xcb_connection_has_error(self->connection)) {
      return TRUE;
    }
  }
  return !g_queue_is_empty(self->events);
}

static gboolean event_source_dispatch(GSource *source, GSourceFunc callback,
                                      gpointer user_data) {
  XcbEventSource *self = (XcbEventSource *)source;
  xcb_generic_event_t *event = g_queue_pop_head(self->events);
  gboolean ret = ((XcbEventCallback)(void (*)(void))callback)(event, user_data);
  free(event);
  return ret;
}

static void event_source_finalize(GSource *source) {
  XcbEventSource *self = (XcbEventSource *)source;
  g_queue_free_full(self->events, free);
  xcb_disconnect(self->connection);
}

static GSourceFuncs event_source_funcs = {
    .prepare = event_source_prepare,
    .check = event_source_check,
    .dispatch = event_source_dispatch,
    .finalize = event_source_finalize,
};

XcbEventSource *xcb_event_source_new(GMainContext *context, const char *display,
                                     int *screen, XcbEventCallback callback,
                                     gpointer user_data) {
  xcb_connection_t *connection = xcb_connect(display, screen);
  if (xcb_connection_has_error(connection)) {
    xcb_disconnect(connection);
    return NULL;
  }
  GSource *source = g_source_new(&event_source_funcs, sizeof(XcbEventSource));
  XcbEventSource *self = (XcbEventSource *)source;
  self->connection = connection;
  self->events = g_queue_new();
  self->fd = g_source_add_unix_fd(source, xcb_get_file_descriptor(connection),
                                  G_IO_IN);
  g_source_set_callback(source, G_SOURCE_FUNC(callback), user_data, NULL);
  g_source_attach(source, context);
  return self;
}

xcb_connection_t *xcb_event_source_get_connection(XcbEventSource *self) {
  return self->connection;
}

void xcb_event_source_free(XcbEventSource *self) {
  GSource *source = (GSource *)self;
  g_source_destroy(source);
  g_source_unref(source);
}
