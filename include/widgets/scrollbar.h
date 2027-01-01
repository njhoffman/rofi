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

#ifndef ROFI_SCROLLBAR_H
#define ROFI_SCROLLBAR_H
#include "widgets/widget-internal.h"
#include "widgets/widget.h"
#include <cairo.h>

/**
 * @defgroup Scrollbar Scrollbar
 * @ingroup widget
 *
 * @{
 */
/**
 * Internal structure for the scrollbar.
 */
typedef struct _scrollbar {
  widget widget;
  unsigned int length;
  unsigned int pos;
  unsigned int pos_length;
  RofiDistance width;
  /** Lines in all, set by scrollbar_set_view; 0 draws the handle by pos */
  unsigned int view_total;
  /** Lines in sight */
  unsigned int view_shown;
  /** The first line in sight */
  unsigned int view_first;
  /** Items to a line */
  unsigned int view_unit;
  /** Items in all */
  unsigned int view_items;
  /** The list runs from the bottom up: clicks are counted from there */
  gboolean reverse;
} scrollbar;

/**
 * @param parent The parent widget.
 * @param name  The name of the widget.
 *
 * Create a new scrollbar
 *
 * @returns the scrollbar object.
 */
scrollbar *scrollbar_create(widget *parent, const char *name);

/**
 * @param sb scrollbar object
 * @param pos_length new length
 *
 * set the length of the handle relative to the max value of bar.
 */
void scrollbar_set_handle_length(scrollbar *sb, unsigned int pos_length);

/**
 * @param sb scrollbar object
 * @param first The first line in sight
 * @param shown How many lines are in sight
 * @param total How many lines there are; 0 goes back to the handle set by
 * scrollbar_set_handle
 * @param unit Items to a line
 * @param items Items in all
 *
 * Draws the handle as the lines in sight among all of them, to scale, and
 * makes a click on the bar select the first item of the line under it.
 */
void scrollbar_set_view(scrollbar *sb, unsigned int first, unsigned int shown,
                        unsigned int total, unsigned int unit,
                        unsigned int items);

/**
 * @param sb scrollbar object
 * @param pos new position
 *
 * set the position of the handle relative to the set max value of bar.
 */
void scrollbar_set_handle(scrollbar *sb, unsigned int pos);

/**
 * @param sb scrollbar object
 * @param max the new max
 *
 * set the max value of the bar.
 */
void scrollbar_set_max_value(scrollbar *sb, unsigned int max);

/**
 * @param sb scrollbar object
 * @param reverse TRUE when the list's first item is at the bottom
 *
 * Count clicks from the bottom of the bar. The handle is drawn where the
 * caller puts it.
 */
void scrollbar_set_reverse(scrollbar *sb, gboolean reverse);

/**
 * @param sb scrollbar object
 * @param y the top of the handle, in the widget
 * @param height the length of the handle
 *
 * Where the handle is drawn: inside the bar's padding, at least as long as it
 * is wide.
 */
void scrollbar_get_handle(const scrollbar *sb, int *y, int *height);

/**
 * @param sb scrollbar object
 * @param y  clicked position
 *
 * Calculate the position of the click relative to the max value of bar
 */
guint scrollbar_scroll_get_line(const scrollbar *sb, int y);

/**
 * @param sb scrollbar object, its handle set by scrollbar_set_view()
 * @param y clicked position
 *
 * @returns the line to show first, which puts the middle of the handle at y.
 */
guint scrollbar_scroll_get_first(const scrollbar *sb, int y);

/**@}*/
#endif // ROFI_SCROLLBAR_H
