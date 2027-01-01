#ifndef ROFI_XCB_EVENT_SOURCE_H
#define ROFI_XCB_EVENT_SOURCE_H
#include <glib.h>
#include <xcb/xcb.h>

/**
 * @defgroup XCBEVENTSOURCE XCB event source
 * @ingroup XCB
 *
 * The X server's events in the GLib main loop. Unlike libgwater's source it
 * also delivers the events xcb read while it waited for a reply or wrote its
 * requests: those are in xcb's queue, and the socket has nothing to wake up
 * for.
 * @{
 */

/** The source, see xcb_event_source_new() */
typedef struct _XcbEventSource XcbEventSource;

/**
 * @param event The event (freed by the source), or NULL when the connection
 * failed.
 * @param user_data The data given to xcb_event_source_new()
 *
 * @returns G_SOURCE_CONTINUE, or G_SOURCE_REMOVE to stop.
 */
typedef gboolean (*XcbEventCallback)(xcb_generic_event_t *event,
                                     gpointer user_data);

/**
 * @param context The main context, NULL for the default one
 * @param display The display to connect to, NULL for $DISPLAY
 * @param screen Set to the number of the screen
 * @param callback Called for each event, in order
 * @param user_data Data for callback
 *
 * Connect to the X server and watch its events.
 *
 * @returns the source (free with xcb_event_source_free()), or NULL when the
 * connection failed.
 */
XcbEventSource *xcb_event_source_new(GMainContext *context, const char *display,
                                     int *screen, XcbEventCallback callback,
                                     gpointer user_data);

/**
 * @param self The source
 *
 * @returns the connection, which the source owns.
 */
xcb_connection_t *xcb_event_source_get_connection(XcbEventSource *self);

/**
 * @param self The source
 *
 * Stop watching and disconnect.
 */
void xcb_event_source_free(XcbEventSource *self);

/**@}*/
#endif // ROFI_XCB_EVENT_SOURCE_H
