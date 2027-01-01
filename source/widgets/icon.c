/*
 * rofi
 *
 * MIT/X11 License
 * Copyright © 2013-2018 Qball Cow <qball@gmpclient.org>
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

/** The log domain of this widget. */
#include "cairo.h"
#define G_LOG_DOMAIN "Widgets.Icon"
#include "config.h"

#include "theme.h"
#include "widgets/icon.h"
#include "widgets/widget-internal.h"
#include "widgets/widget.h"
#include <stdio.h>

#include "rofi-icon-fetcher.h"

struct _icon {
  widget widget;

  // Size of the icon.
  int size;

  int squared;

  uint32_t icon_fetch_id;

  /** The theme's filename this icon was loaded from, to follow changes. */
  char *filename;
  /** Set by icon_set_filename(): ignore the theme's filename. */
  gboolean filename_fixed;

  double yalign, xalign;

  // Source surface.
  cairo_surface_t *icon;
  // The last image's size: an icon shown by filename keeps its shape while the
  // next one loads.
  int shape_w, shape_h;
};

/**
 * Take the image once the fetcher has it. Asked for when the widget is sized,
 * not only when it is drawn: the load ends in a resize of the window, which
 * would else be for the shape of an image not there yet.
 */
static void icon_take_image(icon *b) {
  if (b->icon == NULL && b->icon_fetch_id > 0) {
    b->icon = rofi_icon_fetcher_get(b->icon_fetch_id);
    if (b->icon) {
      cairo_surface_reference(b->icon);
    }
  }
  if (b->icon) {
    b->shape_w = cairo_image_surface_get_width(b->icon);
    b->shape_h = cairo_image_surface_get_height(b->icon);
  }
}

/** One side of an image shown with size as its longer side; size itself for a
 * squared widget, and before the first image. */
static int icon_get_side(icon *b, gboolean vertical) {
  if (b->squared) {
    return b->size;
  }
  icon_take_image(b);
  int longer = MAX(b->shape_w, b->shape_h);
  if (longer <= 0) {
    return b->size;
  }
  return (vertical ? b->shape_h : b->shape_w) * ((double)b->size / longer);
}

static int icon_get_desired_height(widget *wid, G_GNUC_UNUSED const int width) {
  icon *b = (icon *)wid;
  int height = icon_get_side(b, TRUE);
  height += widget_padding_get_padding_height(wid);
  return height;
}
static int icon_get_desired_width(widget *wid, G_GNUC_UNUSED const int height) {
  icon *b = (icon *)wid;
  int width = icon_get_side(b, FALSE);
  width += widget_padding_get_padding_width(wid);
  return width;
}

/**
 * Follow a change of the theme's filename at runtime (e.g. a theme string
 * sent over the dmenu control socket).
 */
static void icon_load_filename(icon *b, const char *filename) {
  char *copy = g_strdup(filename);
  g_free(b->filename);
  b->filename = copy;
  if (b->icon) {
    cairo_surface_destroy(b->icon);
    b->icon = NULL;
  }
  b->icon_fetch_id =
      (copy != NULL) ? rofi_icon_fetcher_query(copy, b->size) : 0;
}

static void icon_update_filename(icon *b) {
  if (b->filename_fixed) {
    return;
  }
  const char *filename = rofi_theme_get_string(WIDGET(b), "filename", NULL);
  if (g_strcmp0(filename, b->filename) != 0) {
    icon_load_filename(b, filename);
  }
}

void icon_set_filename(icon *icon_widget, const char *filename) {
  if (icon_widget == NULL) {
    return;
  }
  icon_widget->filename_fixed = TRUE;
  if (g_strcmp0(filename, icon_widget->filename) != 0) {
    icon_load_filename(icon_widget, filename);
    widget_queue_redraw(WIDGET(icon_widget));
  }
}

static void icon_draw(widget *wid, cairo_t *draw) {
  icon *b = (icon *)wid;
  icon_update_filename(b);
  // If no icon is loaded. quit.
  icon_take_image(b);
  if (b->icon == NULL) {
    return;
  }
  int iconh = cairo_image_surface_get_height(b->icon);
  int iconw = cairo_image_surface_get_width(b->icon);
  int lpad = widget_padding_get_left(WIDGET(b));
  int rpad = widget_padding_get_right(WIDGET(b));
  int tpad = widget_padding_get_top(WIDGET(b));
  int bpad = widget_padding_get_bottom(WIDGET(b));
  double scalex = (double)(b->widget.w - lpad - rpad) / iconw;
  double scaley = (double)(b->widget.h - tpad - bpad) / iconh;
  double scale = MIN(scalex, scaley);

  cairo_save(draw);

  cairo_translate(
      draw, lpad + (b->widget.w - iconw * scale - lpad - rpad) * b->xalign,
      tpad + (b->widget.h - iconh * scale - tpad - bpad) * b->yalign);
  cairo_scale(draw, scale, scale);
  if (rofi_icon_fetcher_is_swatch(b->icon) &&
      g_strcmp0(rofi_theme_get_string(WIDGET(b), "swatch-shape", "square"),
                "circle") == 0) {
    // A circle in the swatch (an ellipse for a gradient strip).
    cairo_save(draw);
    cairo_translate(draw, iconw / 2.0, iconh / 2.0);
    cairo_scale(draw, iconw / 2.0, iconh / 2.0);
    cairo_arc(draw, 0, 0, 1, 0, 2 * G_PI);
    cairo_restore(draw);
    cairo_clip(draw);
  }
  if (rofi_theme_has_property(WIDGET(wid), P_COLOR, "tint")) {
    cairo_pattern_t *pat = cairo_pattern_create_for_surface(b->icon);
    cairo_set_source_rgb(draw, 0, 0, 0);
    rofi_theme_get_color(WIDGET(wid), "tint", draw);
    cairo_mask(draw, pat);
    cairo_set_operator(draw, CAIRO_OPERATOR_HSL_LUMINOSITY);
    cairo_pattern_destroy(pat);
  }
  cairo_set_source_surface(draw, b->icon, 0, 0);
  cairo_paint(draw);
  cairo_restore(draw);
}

static void icon_free(widget *wid) {
  icon *b = (icon *)wid;

  if (b->icon) {
    cairo_surface_destroy(b->icon);
  }
  g_free(b->filename);

  g_free(b);
}

static void icon_resize(widget *wid, short w, short h) {
  icon *b = (icon *)wid;
  if (b->widget.w != w || b->widget.h != h) {
    b->widget.w = w;
    b->widget.h = h;
    widget_update(wid);
  }
}

void icon_set_surface(icon *icon_widget, cairo_surface_t *surf) {
  icon_widget->icon_fetch_id = 0;
  if (icon_widget->icon) {
    cairo_surface_destroy(icon_widget->icon);
    icon_widget->icon = NULL;
  }
  if (surf) {
    cairo_surface_reference(surf);
    icon_widget->icon = surf;
  } else {
    // A row's icon: the widget is used for other rows, whose shape is theirs.
    icon_widget->shape_w = icon_widget->shape_h = 0;
  }
  widget_queue_redraw(WIDGET(icon_widget));
}

icon *icon_create(widget *parent, const char *name) {
  icon *b = g_malloc0(sizeof(icon));

  b->size = 16;
  // Initialize widget.
  widget_init(WIDGET(b), parent, WIDGET_TYPE_UNKNOWN, name);
  b->widget.draw = icon_draw;
  b->widget.free = icon_free;
  b->widget.resize = icon_resize;
  b->widget.get_desired_height = icon_get_desired_height;
  b->widget.get_desired_width = icon_get_desired_width;

  RofiDistance d = rofi_theme_get_distance(WIDGET(b), "size", b->size);
  b->size = distance_get_pixel(d, ROFI_ORIENTATION_VERTICAL);

  b->squared = rofi_theme_get_boolean(WIDGET(b), "squared", TRUE);

  const char *filename = rofi_theme_get_string(WIDGET(b), "filename", NULL);
  if (filename) {
    b->filename = g_strdup(filename);
    b->icon_fetch_id = rofi_icon_fetcher_query(filename, b->size);
  }
  b->yalign = rofi_theme_get_double(WIDGET(b), "vertical-align", 0.5);
  b->yalign = MAX(0, MIN(1.0, b->yalign));
  b->xalign = rofi_theme_get_double(WIDGET(b), "horizontal-align", 0.5);
  b->xalign = MAX(0, MIN(1.0, b->xalign));

  return b;
}
