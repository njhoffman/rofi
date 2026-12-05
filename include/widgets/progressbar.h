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


#ifndef ROFI_PROGRESSBAR_H
#define ROFI_PROGRESSBAR_H
#include "widgets/widget-internal.h"
#include "widgets/widget.h"

/**
 * @defgroup progressbar progressbar
 * @ingroup widget
 *
 * A bar filled to the fraction given by its `value` theme property (0-1),
 * read on each draw, so a theme change at runtime moves it.
 *
 * @{
 */

/**
 * Internal structure for the progressbar.
 */
typedef struct _progressbar {
  /** Base widget. */
  widget widget;
  /** Thickness of the bar (theme `handle-width`). */
  RofiDistance thickness;
  /** Horizontal (fills left to right) or vertical (bottom to top). */
  RofiOrientation orientation;
} progressbar;

/**
 * @param parent The parent widget.
 * @param name The name of the widget (progressbar-*).
 *
 * @returns a new progressbar.
 */
progressbar *progressbar_create(widget *parent, const char *name);

/**
 * @param pb The progressbar.
 *
 * @returns the theme value, clamped to 0-1.
 */
double progressbar_get_value(progressbar *pb);

/**
 * @param pb The progressbar.
 * @param x Position relative to the widget.
 * @param y Position relative to the widget.
 *
 * @returns the fraction (0-1) of the bar at a point, e.g. a click.
 */
double progressbar_get_fraction(progressbar *pb, int x, int y);

/** @} */
#endif // ROFI_PROGRESSBAR_H
