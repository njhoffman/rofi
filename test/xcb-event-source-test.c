/*
 * The X events that xcb reads while it waits for a reply reach the main loop,
 * at once and in order (source/xcb/event-source.c). Run in a virtual X server.
 */
#include "xcb-event-source.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned int got = 0;
static unsigned int out_of_order = 0;

static gboolean on_event(xcb_generic_event_t *event,
                         G_GNUC_UNUSED gpointer user_data) {
  if (event != NULL && (event->response_type & ~0x80) == XCB_CLIENT_MESSAGE) {
    xcb_client_message_event_t *message = (xcb_client_message_event_t *)event;
    if (message->data.data32[0] != got) {
      out_of_order++;
    }
    got++;
  }
  return G_SOURCE_CONTINUE;
}

static void send(xcb_connection_t *c, xcb_window_t window, uint32_t number) {
  xcb_client_message_event_t message = {.response_type = XCB_CLIENT_MESSAGE,
                                        .format = 32,
                                        .window = window,
                                        .type = XCB_ATOM_STRING};
  message.data.data32[0] = number;
  xcb_send_event(c, 0, window, XCB_EVENT_MASK_NO_EVENT, (const char *)&message);
}

static void wait_for_reply(xcb_connection_t *c) {
  free(xcb_get_input_focus_reply(c, xcb_get_input_focus(c), NULL));
}

static void expect(const char *what, unsigned int number) {
  // Without blocking: nothing else will arrive to wake the loop up.
  for (int i = 0; i < 20; i++) {
    g_main_context_iteration(NULL, FALSE);
  }
  if (got != number || out_of_order > 0) {
    printf("FAIL: %s: %u events of %u, %u out of order\n", what, got, number,
           out_of_order);
    exit(EXIT_FAILURE);
  }
  printf("ok: %s\n", what);
}

int main(void) {
  int screen = 0;
  XcbEventSource *source =
      xcb_event_source_new(NULL, NULL, &screen, on_event, NULL);
  if (source == NULL) {
    printf("skip: no X server\n");
    return 77;
  }
  xcb_connection_t *c = xcb_event_source_get_connection(source);
  xcb_screen_t *root = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
  xcb_window_t window = xcb_generate_id(c);
  xcb_create_window(c, XCB_COPY_FROM_PARENT, window, root->root, 0, 0, 1, 1, 0,
                    XCB_WINDOW_CLASS_INPUT_OUTPUT, root->root_visual, 0, NULL);
  wait_for_reply(c);
  expect("nothing to start with", 0);

  for (uint32_t i = 0; i < 3; i++) {
    send(c, window, i);
  }
  // The server handles requests in order: the events come before this reply.
  wait_for_reply(c);
  expect("events read while waiting for a reply", 3);

  send(c, window, 3);
  xcb_flush(c);
  g_usleep(100000);
  expect("an event read from the socket", 4);

  xcb_event_source_free(source);
  return EXIT_SUCCESS;
}
