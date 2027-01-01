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
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
 * OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 * IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
 * CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
 * TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 * SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 *
 */

#include "widgets/scrollbar.h"
#include "widgets/icon.h"
#include "widgets/listview.h"
#include "widgets/textbox.h"
#include <glib.h>

#include "theme.h"

/** The default width of the scrollbar */
#define DEFAULT_SCROLLBAR_WIDTH 8

static void scrollbar_draw(widget *, cairo_t *);
static void scrollbar_free(widget *);

static int scrollbar_get_desired_height(widget *wid,
                                        G_GNUC_UNUSED const int width) {
  // Want height we are.
  return wid->h;
}

void scrollbar_get_handle(const scrollbar *sb, int *y, int *height) {
  const widget *wid = WIDGET(sb);
  int bar = MAX(0, widget_padding_get_remaining_height(wid));
  double length, place;
  if (sb->view_total > 0) {
    // To scale: the lines in sight among all of them
    length = bar * (double)sb->view_shown / sb->view_total;
    unsigned int hidden = sb->view_total - sb->view_shown;
    place = hidden > 0 ? sb->view_first / (double)hidden : 0.0;
  } else {
    length =
        bar * (double)sb->pos_length / ((double)sb->length + sb->pos_length);
    place = sb->length > 1 ? MIN(1.0, sb->pos / (double)(sb->length - 1)) : 0.0;
  }
  // Never too short to see and to grab: at least as long as it is wide. What is
  // left of the bar is the range it moves over, so it never leaves the bar.
  int least = MAX(2, widget_padding_get_remaining_width(wid));
  *height = MIN(bar, MAX(least, (int)(length + 0.5)));
  *y = widget_padding_get_top(wid) + (int)((bar - *height) * place + 0.5);
}

guint scrollbar_scroll_get_line(const scrollbar *sb, int y) {
  const widget *wid = WIDGET(sb);
  int bar = widget_padding_get_remaining_height(wid);
  if (bar <= 1) {
    return 0;
  }
  y = CLAMP(y - widget_padding_get_top(wid), 0, bar - 1);
  if (sb->reverse) {
    y = bar - 1 - y;
  }
  if (sb->view_total > 0) {
    // The item at the start of the line under the pointer; the last line at
    // the end of the bar
    unsigned int line = MIN((guint64)sb->view_total - 1,
                            (guint64)y * sb->view_total / (bar - 1));
    return MIN(line * MAX(1u, sb->view_unit), MAX(1u, sb->view_items) - 1);
  }
  // The place that puts the middle of the handle under the pointer
  int top, height;
  scrollbar_get_handle(sb, &top, &height);
  int range = bar - height;
  if (range <= 0) {
    return 0;
  }
  int at = CLAMP(y - height / 2, 0, range);
  return (guint)(at * (double)(sb->length - 1) / range + 0.5);
}

guint scrollbar_scroll_get_first(const scrollbar *sb, int y) {
  const widget *wid = WIDGET(sb);
  int bar = widget_padding_get_remaining_height(wid);
  int top, height;
  scrollbar_get_handle(sb, &top, &height);
  int range = bar - height;
  if (range <= 0 || sb->view_total <= sb->view_shown) {
    return 0;
  }
  int at = CLAMP(y - widget_padding_get_top(wid) - height / 2, 0, range);
  if (sb->reverse) {
    at = range - at;
  }
  unsigned int hidden = sb->view_total - sb->view_shown;
  return (guint)(at * (double)hidden / range + 0.5);
}

static void scrollbar_scroll(scrollbar *sb, int y) {
  listview *lv = (listview *)sb->widget.parent;
  if (listview_scrolls_view(lv)) {
    listview_scroll_to_line(lv, scrollbar_scroll_get_first(sb, y));
    return;
  }
  listview_set_selected(lv, scrollbar_scroll_get_line(sb, y));
}

static WidgetTriggerActionResult
scrollbar_trigger_action(widget *wid, MouseBindingMouseDefaultAction action,
                         G_GNUC_UNUSED gint x, gint y,
                         G_GNUC_UNUSED void *user_data) {
  scrollbar *sb = (scrollbar *)wid;
  switch (action) {
  case MOUSE_CLICK_DOWN:
    return WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_BEGIN;
  case MOUSE_CLICK_UP:
    scrollbar_scroll(sb, y);
    return WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_END;
  case MOUSE_DCLICK_DOWN:
  case MOUSE_DCLICK_UP:
  case MOUSE_SECONDARY_DOWN:
  case MOUSE_MIDDLE_DOWN:
  case MOUSE_SCROLL_UP:
  case MOUSE_SCROLL_DOWN:
    break;
  }
  return FALSE;
}

static gboolean scrollbar_motion_notify(widget *wid, G_GNUC_UNUSED gint x,
                                        gint y) {
  scrollbar *sb = (scrollbar *)wid;
  scrollbar_scroll(sb, y);
  return TRUE;
}

scrollbar *scrollbar_create(widget *parent, const char *name) {
  scrollbar *sb = g_malloc0(sizeof(scrollbar));
  widget_init(WIDGET(sb), parent, WIDGET_TYPE_SCROLLBAR, name);
  sb->widget.x = 0;
  sb->widget.y = 0;
  sb->width = rofi_theme_get_distance(WIDGET(sb), "handle-width",
                                      DEFAULT_SCROLLBAR_WIDTH);
  int width = distance_get_pixel(sb->width, ROFI_ORIENTATION_HORIZONTAL);
  sb->widget.w = widget_padding_get_padding_width(WIDGET(sb)) + width;
  sb->widget.h = widget_padding_get_padding_height(WIDGET(sb));

  sb->widget.draw = scrollbar_draw;
  sb->widget.free = scrollbar_free;
  sb->widget.trigger_action = scrollbar_trigger_action;
  sb->widget.motion_notify = scrollbar_motion_notify;
  sb->widget.get_desired_height = scrollbar_get_desired_height;

  sb->length = 10;
  sb->pos = 0;
  sb->pos_length = 4;

  return sb;
}

static void scrollbar_free(widget *wid) {
  scrollbar *sb = (scrollbar *)wid;
  g_free(sb);
}

void scrollbar_set_max_value(scrollbar *sb, unsigned int max) {
  if (sb != NULL) {
    sb->length = MAX(1u, max);
  }
}

void scrollbar_set_handle(scrollbar *sb, unsigned int pos) {
  if (sb != NULL) {
    sb->pos = MIN(sb->length, pos);
  }
}

void scrollbar_set_reverse(scrollbar *sb, gboolean reverse) {
  if (sb != NULL) {
    sb->reverse = reverse;
  }
}

void scrollbar_set_view(scrollbar *sb, unsigned int first, unsigned int shown,
                        unsigned int total, unsigned int unit,
                        unsigned int items) {
  if (sb != NULL) {
    sb->view_total = total;
    sb->view_shown = MIN(MAX(1u, shown), MAX(1u, total));
    sb->view_first =
        MIN(first, total > sb->view_shown ? total - sb->view_shown : 0);
    sb->view_unit = unit;
    sb->view_items = items;
  }
}

void scrollbar_set_handle_length(scrollbar *sb, unsigned int pos_length) {
  if (sb != NULL) {
    sb->pos_length = MIN(sb->length, MAX(1u, pos_length));
  }
}

static void scrollbar_draw(widget *wid, cairo_t *draw) {
  scrollbar *sb = (scrollbar *)wid;
  int y, height;
  scrollbar_get_handle(sb, &y, &height);
  rofi_theme_get_color(WIDGET(sb), "handle-color", draw);

  if (rofi_theme_get_boolean(WIDGET(sb), "handle-rounded-corners", FALSE)) {
    float x = widget_padding_get_left(wid);
    float width = widget_padding_get_remaining_width(wid);

    float radius = ((width < height) ? width : height) /
                   2; // Limit radius to prevent overlap

    // Draw rounded rectangle
    cairo_new_sub_path(draw);
    cairo_arc(draw, x + width - radius, y + radius, radius, -G_PI_2, 0);
    cairo_arc(draw, x + width - radius, y + height - radius, radius, 0, G_PI_2);
    cairo_arc(draw, x + radius, y + height - radius, radius, G_PI_2, G_PI);
    cairo_arc(draw, x + radius, y + radius, radius, G_PI, 1.5 * G_PI);
    cairo_close_path(draw);

    cairo_fill(draw);
  } else {
    cairo_rectangle(draw, widget_padding_get_left(wid), y,
                    widget_padding_get_remaining_width(wid), height);
    cairo_fill(draw);
  }
}
