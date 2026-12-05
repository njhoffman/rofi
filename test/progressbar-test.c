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

#include "display.h"
#include "helper.h"
#include "rofi-icon-fetcher.h"
#include "rofi.h"
#include "xrmoptions.h"
#include <assert.h>
#include <glib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <widgets/icon.h>
#include <widgets/listview.h>
#include <widgets/progressbar.h>
#include <widgets/textbox.h>
#include <widgets/widget-internal.h>
#include <widgets/widget.h>
unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %3u passed (%s)\n", ++test, #a);                              \
  }

#define TASSERTE(a, b)                                                         \
  {                                                                            \
    if ((a) == (b)) {                                                          \
      printf("Test %u passed (%s == %s) (%u == %u)\n", ++test, #a, #b, a, b);  \
    } else {                                                                   \
      printf("Test %u failed (%s == %s) (%u != %u)\n", ++test, #a, #b, a, b);  \
      abort();                                                                 \
    }                                                                          \
  }

int rofi_is_in_dmenu_mode = 0;
ThemeWidget *rofi_configuration = NULL;

uint32_t rofi_icon_fetcher_query(G_GNUC_UNUSED const char *name,
                                 G_GNUC_UNUSED const int size) {
  return 0;
}
uint32_t rofi_icon_fetcher_query_advanced(G_GNUC_UNUSED const char *name,
                                          G_GNUC_UNUSED const int wsize,
                                          G_GNUC_UNUSED const int hsize) {
  return 0;
}

cairo_surface_t *rofi_icon_fetcher_get(G_GNUC_UNUSED const uint32_t uid) {
  return NULL;
}

int monitor_active(G_GNUC_UNUSED workarea *mon) { return 0; }

char *helper_get_theme_path(const char *file, G_GNUC_UNUSED const char **ext,
                            G_GNUC_UNUSED const char *parent_file) {
  return g_strdup(file);
}
gboolean config_parse_set_property(G_GNUC_UNUSED const Property *p,
                                   G_GNUC_UNUSED char **error) {
  return FALSE;
}
void rofi_add_error_message(G_GNUC_UNUSED GString *msg) {}
void rofi_add_warning_message(G_GNUC_UNUSED GString *msg) {}

char *rofi_expand_path(G_GNUC_UNUSED const char *path) { return NULL; }
double textbox_get_estimated_char_height(void) { return 16; }
double textbox_get_estimated_ch(void) { return 8.0; }

void rofi_view_get_current_monitor(G_GNUC_UNUSED int *width,
                                   G_GNUC_UNUSED int *height) {}

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {
  // value from the theme, clamped; padding narrows the bar.
  TASSERT(rofi_theme_parse_string(
              "progressbar-a { value: 0.25; handle-width: 10px; "
              "padding: 0px 10px; } "
              "progressbar-v { value: 2; orientation: vertical; }") == FALSE);

  progressbar *pb = progressbar_create(NULL, "progressbar-a");
  TASSERT(pb != NULL);
  TASSERT(progressbar_get_value(pb) == 0.25);
  widget_resize(WIDGET(pb), 120, 10);
  // Horizontal: wants its thickness as height.
  TASSERTE(widget_get_desired_height(WIDGET(pb), 120), 10);
  // The inner bar spans x 10..110.
  TASSERT(progressbar_get_fraction(pb, 10, 5) == 0.0);
  TASSERT(progressbar_get_fraction(pb, 60, 5) == 0.5);
  TASSERT(progressbar_get_fraction(pb, 110, 5) == 1.0);
  TASSERT(progressbar_get_fraction(pb, 0, 5) == 0.0);
  TASSERT(progressbar_get_fraction(pb, 500, 5) == 1.0);

  // A runtime theme change moves the value.
  TASSERT(rofi_theme_parse_string("progressbar-a { value: 0.75; }") == FALSE);
  TASSERT(progressbar_get_value(pb) == 0.75);
  widget_free(WIDGET(pb));

  // Vertical fills from the bottom; an integer value is clamped.
  pb = progressbar_create(NULL, "progressbar-v");
  TASSERT(progressbar_get_value(pb) == 1.0);
  widget_resize(WIDGET(pb), 8, 100);
  TASSERTE(widget_get_desired_width(WIDGET(pb), 100), 8);
  TASSERT(progressbar_get_fraction(pb, 4, 100) == 0.0);
  TASSERT(progressbar_get_fraction(pb, 4, 25) == 0.75);
  widget_free(WIDGET(pb));

  // No value set: empty.
  pb = progressbar_create(NULL, "progressbar-none");
  TASSERT(progressbar_get_value(pb) == 0.0);
  widget_free(WIDGET(pb));
  return EXIT_SUCCESS;
}
