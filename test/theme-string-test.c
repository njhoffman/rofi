/*
 * rofi
 *
 * MIT/X11 License
 * Copyright 2013-2023 Qball Cow <qball@gmpclient.org>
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

// Quoting and escapes in rasi strings, and the escaping used when dumping
// them. Plain asserts, so it runs without libcheck.

#include "display.h"
#include "rofi-icon-fetcher.h"
#include "rofi.h"
#include "theme.h"
#include "widgets/widget-internal.h"
#include <assert.h>
#include <glib.h>
#include <helper.h>
#include <stdio.h>
#include <string.h>

#define ROFI_TEST_WITH_THEME_PARSER
#include "mode-stubs.h"

/** Read by the lexer. */
int rofi_is_in_dmenu_mode = 0;

static unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }

/** Parse a theme string afresh; TRUE when it parsed. */
static gboolean parse(const char *str) {
  rofi_theme_free(rofi_theme);
  rofi_theme = NULL;
  return rofi_theme_parse_string(str) == FALSE;
}

static const char *get(const char *property) {
  static widget wid;
  wid.name = "w";
  wid.state = NULL;
  return rofi_theme_get_string(&wid, property, NULL);
}

/** Whether a widget's string property has this value. */
static gboolean string_equals(const char *name, const char *property,
                              const char *value) {
  Property *p = rofi_theme_find_property(
      rofi_theme_find_widget(name, NULL, TRUE), P_STRING, property, TRUE);
  return p != NULL && g_strcmp0(p->value.s, value) == 0;
}

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {
  // Two strings on one line stay two strings.
  TASSERT(parse("* { a: \"x\"; b: \"y\"; }"));
  TASSERT(g_strcmp0(get("a"), "x") == 0);
  TASSERT(g_strcmp0(get("b"), "y") == 0);
  TASSERT(parse("* { a: 'x'; b: 'y'; }"));
  TASSERT(g_strcmp0(get("a"), "x") == 0);
  TASSERT(g_strcmp0(get("b"), "y") == 0);

  // Escaped quotes and backslashes.
  TASSERT(parse("* { a: \"say \\\"hi\\\"\"; b: \"y\"; }"));
  TASSERT(g_strcmp0(get("a"), "say \"hi\"") == 0);
  TASSERT(g_strcmp0(get("b"), "y") == 0);
  TASSERT(parse("* { a: 'it\\'s'; }"));
  TASSERT(g_strcmp0(get("a"), "it's") == 0);
  TASSERT(parse("* { a: \"back\\\\slash\"; }"));
  TASSERT(g_strcmp0(get("a"), "back\\slash") == 0);
  TASSERT(parse("* { a: \"ends with \\\\\"; b: \"y\"; }"));
  TASSERT(g_strcmp0(get("a"), "ends with \\") == 0);
  TASSERT(g_strcmp0(get("b"), "y") == 0);

  // The other quote needs no escape; markup attributes work.
  TASSERT(parse("* { a: \"it's\"; b: '<span foreground=\"red\">x</span>'; }"));
  TASSERT(g_strcmp0(get("a"), "it's") == 0);
  TASSERT(g_strcmp0(get("b"), "<span foreground=\"red\">x</span>") == 0);

  // UTF-8 passes through.
  TASSERT(parse("* { a: \"blaat€ ☃\"; }"));
  TASSERT(g_strcmp0(get("a"), "blaat€ ☃") == 0);

  // An unescaped quote of the same kind ends the string.
  TASSERT(!parse("* { a: \"say \"hi\"\"; }"));

  // Strings in lists.
  TASSERT(parse("* { l: [ \"a\\\"b\", 'c' ]; }"));

  // Escaping for dumps: the dumped form parses back to the same value.
  char *esc = rofi_rasi_escape_string("a\\b\"c\nd'e");
  TASSERT(g_strcmp0(esc, "a\\\\b\\\"c\\nd'e") == 0);
  char *rasi = g_strdup_printf("* { a: \"%s\"; b: \"y\"; }", esc);
  TASSERT(parse(rasi));
  TASSERT(g_strcmp0(get("a"), "a\\b\"c\nd'e") == 0);
  TASSERT(g_strcmp0(get("b"), "y") == 0);
  g_free(rasi);
  g_free(esc);
  esc = rofi_rasi_escape_string(NULL);
  TASSERT(g_strcmp0(esc, "") == 0);
  g_free(esc);

  // url() scaling and position: cover and contain default to the center,
  // the other scalings to the top left; one or two position words.
  struct {
    const char *rasi;
    RofiScaleType scaling;
    int position;
  } urls[] = {
      {"url(\"a.png\")", ROFI_SCALE_NONE, WL_NORTH_WEST},
      {"url(\"a.png\", width)", ROFI_SCALE_WIDTH, WL_NORTH_WEST},
      {"url(\"a.png\", cover)", ROFI_SCALE_COVER, WL_CENTER},
      {"url(\"a.png\", contain)", ROFI_SCALE_CONTAIN, WL_CENTER},
      {"url(\"a.png\", cover, top)", ROFI_SCALE_COVER, WL_NORTH},
      {"url(\"a.png\", contain, bottom right)", ROFI_SCALE_CONTAIN,
       WL_SOUTH_EAST},
      {"url(\"a.png\", contain, right bottom)", ROFI_SCALE_CONTAIN,
       WL_SOUTH_EAST},
      {"url(\"a.png\", none, center)", ROFI_SCALE_NONE, WL_CENTER},
      {"url(\"a.png\", both, north west)", ROFI_SCALE_BOTH, WL_NORTH_WEST},
      {"url(\"a.png\", cover, center left)", ROFI_SCALE_COVER, WL_WEST},
  };
  for (size_t i = 0; i < G_N_ELEMENTS(urls); i++) {
    char *str = g_strdup_printf("* { i: %s; }", urls[i].rasi);
    TASSERT(parse(str));
    g_free(str);
    ThemeWidget *tw = rofi_theme_find_widget("w", NULL, FALSE);
    Property *p = rofi_theme_find_property(tw, P_IMAGE, "i", FALSE);
    TASSERT(p != NULL);
    TASSERT(p->value.image.type == ROFI_IMAGE_URL);
    TASSERT(g_strcmp0(p->value.image.url, "a.png") == 0);
    TASSERT(p->value.image.scaling == urls[i].scaling);
    TASSERT(p->value.image.position == urls[i].position);
  }
  TASSERT(!parse("* { i: url(\"a.png\", cover, sideways); }"));

  // Changing a variable after the links to it resolved (as over the control
  // socket): they follow it, also through another variable, and an unset one
  // with a default gets set.
  TASSERT(parse("* { a: \"one\"; b: var(a); }"
                "t { x: var(a); y: var(b); z: var(new, \"def\"); }"));
  rofi_theme_parse_process_links();
  TASSERT(string_equals("t", "x", "one"));
  TASSERT(string_equals("t", "y", "one"));
  TASSERT(string_equals("t", "z", "def"));
  TASSERT(rofi_theme_parse_string("* { a: \"two\"; new: \"set\"; }") == FALSE);
  TASSERT(string_equals("t", "x", "two"));
  TASSERT(string_equals("t", "y", "two"));
  TASSERT(string_equals("t", "z", "set"));

  rofi_theme_free(rofi_theme);
  rofi_theme = NULL;
  return EXIT_SUCCESS;
}
