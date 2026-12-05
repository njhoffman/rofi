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

#include "widgets/progressbar.h"
#include "theme.h"
#include <glib.h>

/** Default bar thickness in pixels. */
#define DEFAULT_PROGRESSBAR_THICKNESS 8

static void progressbar_draw(widget *, cairo_t *);
static void progressbar_free(widget *);

static int progressbar_get_desired_height(widget *wid,
                                          G_GNUC_UNUSED const int width) {
  progressbar *pb = (progressbar *)wid;
  if (pb->orientation == ROFI_ORIENTATION_VERTICAL) {
    return wid->h;
  }
  return widget_padding_get_padding_height(wid) +
         distance_get_pixel(pb->thickness, ROFI_ORIENTATION_VERTICAL);
}

static int progressbar_get_desired_width(widget *wid,
                                         G_GNUC_UNUSED const int height) {
  progressbar *pb = (progressbar *)wid;
  if (pb->orientation == ROFI_ORIENTATION_VERTICAL) {
    return widget_padding_get_padding_width(wid) +
           distance_get_pixel(pb->thickness, ROFI_ORIENTATION_HORIZONTAL);
  }
  return wid->w;
}

double progressbar_get_value(progressbar *pb) {
  double v = rofi_theme_get_double(WIDGET(pb), "value", 0.0);
  return CLAMP(v, 0.0, 1.0);
}

double progressbar_get_fraction(progressbar *pb, int x, int y) {
  widget *wid = WIDGET(pb);
  double f;
  if (pb->orientation == ROFI_ORIENTATION_VERTICAL) {
    int h = widget_padding_get_remaining_height(wid);
    if (h <= 0) {
      return 0.0;
    }
    // Filled from the bottom.
    f = 1.0 - (y - widget_padding_get_top(wid)) / (double)h;
  } else {
    int w = widget_padding_get_remaining_width(wid);
    if (w <= 0) {
      return 0.0;
    }
    f = (x - widget_padding_get_left(wid)) / (double)w;
  }
  return CLAMP(f, 0.0, 1.0);
}

static void progressbar_draw(widget *wid, cairo_t *draw) {
  progressbar *pb = (progressbar *)wid;
  double v = progressbar_get_value(pb);
  double x = widget_padding_get_left(wid);
  double y = widget_padding_get_top(wid);
  double w = widget_padding_get_remaining_width(wid);
  double h = widget_padding_get_remaining_height(wid);
  if (pb->orientation == ROFI_ORIENTATION_VERTICAL) {
    y += h * (1.0 - v);
    h *= v;
  } else {
    w *= v;
  }
  if (w <= 0 || h <= 0) {
    return;
  }
  rofi_theme_get_color(wid, "handle-color", draw);
  if (rofi_theme_get_boolean(wid, "handle-rounded-corners", FALSE)) {
    double radius = MIN(w, h) / 2;
    cairo_new_sub_path(draw);
    cairo_arc(draw, x + w - radius, y + radius, radius, -G_PI_2, 0);
    cairo_arc(draw, x + w - radius, y + h - radius, radius, 0, G_PI_2);
    cairo_arc(draw, x + radius, y + h - radius, radius, G_PI_2, G_PI);
    cairo_arc(draw, x + radius, y + radius, radius, G_PI, 1.5 * G_PI);
    cairo_close_path(draw);
  } else {
    cairo_rectangle(draw, x, y, w, h);
  }
  cairo_fill(draw);
}

static void progressbar_free(widget *wid) { g_free(wid); }

progressbar *progressbar_create(widget *parent, const char *name) {
  progressbar *pb = g_malloc0(sizeof(progressbar));
  widget_init(WIDGET(pb), parent, WIDGET_TYPE_UNKNOWN, name);
  pb->thickness = rofi_theme_get_distance(WIDGET(pb), "handle-width",
                                          DEFAULT_PROGRESSBAR_THICKNESS);
  pb->orientation = rofi_theme_get_orientation(WIDGET(pb), "orientation",
                                               ROFI_ORIENTATION_HORIZONTAL);
  pb->widget.draw = progressbar_draw;
  pb->widget.free = progressbar_free;
  pb->widget.get_desired_height = progressbar_get_desired_height;
  pb->widget.get_desired_width = progressbar_get_desired_width;
  return pb;
}
