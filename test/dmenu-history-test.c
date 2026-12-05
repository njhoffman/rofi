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

#include "modes/dmenu-history.h"
#include <assert.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }

#define DAY (24 * 60 * 60)

static gboolean near(double a, double b) { return fabs(a - b) < 1e-6; }

int main(void) {
  TASSERT(dmenu_history_name_valid("genres"));
  TASSERT(dmenu_history_name_valid("tag-picker_2.v1"));
  TASSERT(!dmenu_history_name_valid(""));
  TASSERT(!dmenu_history_name_valid(NULL));
  TASSERT(!dmenu_history_name_valid(".hidden"));
  TASSERT(!dmenu_history_name_valid("../escape"));
  TASSERT(!dmenu_history_name_valid("a b"));

  char *dir = g_dir_make_tmp("rofi-dmenu-history-XXXXXX", NULL);
  TASSERT(dir != NULL);
  char *path = g_build_filename(dir, "h", NULL);
  gint64 t0 = 1700000000;

  // No file yet: no scores.
  DmenuHistory *h = dmenu_history_open(path, t0);
  TASSERT(near(dmenu_history_score(h, "jazz"), 0));
  const char *const pick1[] = {"jazz", "a\nb\ttab", NULL};
  dmenu_history_record(h, pick1, t0, 0);
  const char *const pick2[] = {"jazz", NULL};
  dmenu_history_record(h, pick2, t0, 0);
  // Picks of this session do not change its scores.
  TASSERT(near(dmenu_history_score(h, "jazz"), 0));
  dmenu_history_free(h);

  // Reopened: one point a pick, halved after a half-life.
  h = dmenu_history_open(path, t0);
  TASSERT(near(dmenu_history_score(h, "jazz"), 2));
  TASSERT(near(dmenu_history_score(h, "a\nb\ttab"), 1));
  TASSERT(near(dmenu_history_score(h, "rock"), 0));
  dmenu_history_free(h);
  h = dmenu_history_open(path, t0 + 30 * DAY);
  TASSERT(near(dmenu_history_score(h, "jazz"), 1));
  TASSERT(near(dmenu_history_score(h, "a\nb\ttab"), 0.5));
  // A pick decays the old score first: 1 + 1.
  const char *const pick3[] = {"jazz", NULL};
  dmenu_history_record(h, pick3, t0 + 30 * DAY, 0);
  dmenu_history_free(h);
  h = dmenu_history_open(path, t0 + 30 * DAY);
  TASSERT(near(dmenu_history_score(h, "jazz"), 2));

  // max keeps the highest scores; recent beats old with fewer picks.
  const char *const pick4[] = {"rock", NULL};
  dmenu_history_record(h, pick4, t0 + 30 * DAY, 2);
  dmenu_history_free(h);
  h = dmenu_history_open(path, t0 + 30 * DAY);
  TASSERT(near(dmenu_history_score(h, "jazz"), 2));
  TASSERT(near(dmenu_history_score(h, "rock"), 1));
  TASSERT(near(dmenu_history_score(h, "a\nb\ttab"), 0));
  dmenu_history_free(h);

  // Broken lines are skipped, good ones kept.
  const char *bad = "x 1 nope\n-1 5 negative\n1.5 nolast\n2 100 \n"
                    "3 100 ok\n";
  TASSERT(g_file_set_contents(path, bad, -1, NULL));
  h = dmenu_history_open(path, 100);
  TASSERT(near(dmenu_history_score(h, "ok"), 3));
  TASSERT(near(dmenu_history_score(h, "nope"), 0));
  TASSERT(near(dmenu_history_score(h, "negative"), 0));
  dmenu_history_free(h);

  // A file that cannot be written: logged, no crash.
  char *missing = g_build_filename(dir, "no", "such", "dir", NULL);
  h = dmenu_history_open(missing, t0);
  const char *const pick5[] = {"x", NULL};
  dmenu_history_record(h, pick5, t0, 0);
  dmenu_history_free(h);
  dmenu_history_free(NULL);

  g_unlink(path);
  g_rmdir(dir);
  g_free(missing);
  g_free(path);
  g_free(dir);
  return 0;
}
