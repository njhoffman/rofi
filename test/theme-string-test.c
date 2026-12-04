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

  rofi_theme_free(rofi_theme);
  rofi_theme = NULL;
  return EXIT_SUCCESS;
}
