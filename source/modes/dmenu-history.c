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

/** The log domain of this dialog. */
#define G_LOG_DOMAIN "Modes.DMenu"

#include "modes/dmenu-history.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** A key's stored score and when it was last picked. */
typedef struct {
  double score;
  gint64 last;
} HistoryEntry;

struct _DmenuHistory {
  /** The history file. */
  char *path;
  /** Key to HistoryEntry, as stored (picks of this session included). */
  GHashTable *entries;
  /** Key to its score when opened (a double in a pointer-sized box). */
  GHashTable *scores;
};

gboolean dmenu_history_name_valid(const char *name) {
  if (name == NULL || name[0] == '\0' || name[0] == '.') {
    return FALSE;
  }
  for (const char *c = name; *c != '\0'; c++) {
    if (!g_ascii_isalnum(*c) && *c != '.' && *c != '_' && *c != '-') {
      return FALSE;
    }
  }
  return TRUE;
}

/** A score decayed from when it was last picked to now. */
static double history_decay(const HistoryEntry *e, gint64 now) {
  double age = (now > e->last) ? (double)(now - e->last) : 0.0;
  return e->score * pow(0.5, age / DMENU_HISTORY_HALF_LIFE);
}

DmenuHistory *dmenu_history_open(const char *path, gint64 now) {
  DmenuHistory *h = g_new0(DmenuHistory, 1);
  h->path = g_strdup(path);
  h->entries = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  h->scores = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  char *contents = NULL;
  if (!g_file_get_contents(path, &contents, NULL, NULL)) {
    return h;
  }
  // One key a line: "<score> <last pick> <key, C-escaped>".
  char **lines = g_strsplit(contents, "\n", -1);
  for (char **line = lines; *line != NULL; line++) {
    char *end = NULL;
    double score = g_ascii_strtod(*line, &end);
    if (end == *line || *end != ' ' || !isfinite(score) || score <= 0) {
      continue;
    }
    char *rest = end + 1;
    gint64 last = g_ascii_strtoll(rest, &end, 10);
    if (end == rest || *end != ' ' || end[1] == '\0') {
      continue;
    }
    char *key = g_strcompress(end + 1);
    HistoryEntry *e = g_new(HistoryEntry, 1);
    e->score = score;
    e->last = last;
    double *now_score = g_new(double, 1);
    *now_score = history_decay(e, now);
    g_hash_table_replace(h->scores, g_strdup(key), now_score);
    g_hash_table_replace(h->entries, key, e);
  }
  g_strfreev(lines);
  g_free(contents);
  return h;
}

double dmenu_history_score(const DmenuHistory *h, const char *key) {
  if (h == NULL || key == NULL) {
    return 0.0;
  }
  const double *s = g_hash_table_lookup(h->scores, key);
  return s ? *s : 0.0;
}

/** A key and its score now, for sorting before a save. */
typedef struct {
  const char *key;
  const HistoryEntry *e;
  double now;
} HistoryRank;

static int history_rank_cmp(const void *a, const void *b) {
  const HistoryRank *ra = a, *rb = b;
  if (ra->now != rb->now) {
    return ra->now > rb->now ? -1 : 1;
  }
  return strcmp(ra->key, rb->key);
}

void dmenu_history_record(DmenuHistory *h, const char *const *keys, gint64 now,
                          unsigned int max) {
  if (h == NULL || keys == NULL) {
    return;
  }
  for (const char *const *k = keys; *k != NULL; k++) {
    HistoryEntry *e = g_hash_table_lookup(h->entries, *k);
    if (e == NULL) {
      e = g_new0(HistoryEntry, 1);
      g_hash_table_replace(h->entries, g_strdup(*k), e);
    } else {
      e->score = history_decay(e, now);
    }
    e->score += 1.0;
    e->last = now;
  }
  guint n = g_hash_table_size(h->entries);
  HistoryRank *ranks = g_new(HistoryRank, n);
  GHashTableIter iter;
  gpointer key, value;
  guint i = 0;
  g_hash_table_iter_init(&iter, h->entries);
  while (g_hash_table_iter_next(&iter, &key, &value)) {
    ranks[i].key = key;
    ranks[i].e = value;
    ranks[i].now = history_decay(value, now);
    i++;
  }
  qsort(ranks, n, sizeof(HistoryRank), history_rank_cmp);
  guint keep = (max > 0 && max < n) ? max : n;
  GString *out = g_string_new(NULL);
  char num[G_ASCII_DTOSTR_BUF_SIZE];
  for (i = 0; i < keep; i++) {
    char *escaped = g_strescape(ranks[i].key, NULL);
    g_string_append_printf(
        out, "%s %" G_GINT64_FORMAT " %s\n",
        g_ascii_formatd(num, sizeof(num), "%.6f", ranks[i].e->score),
        ranks[i].e->last, escaped);
    g_free(escaped);
  }
  // Dropped keys go from memory too, so the next save matches the file.
  for (i = keep; i < n; i++) {
    g_hash_table_remove(h->entries, ranks[i].key);
  }
  g_free(ranks);
  GError *error = NULL;
  if (!g_file_set_contents(h->path, out->str, out->len, &error)) {
    g_warning("Failed to save the dmenu history %s: %s", h->path,
              error->message);
    g_error_free(error);
  }
  g_string_free(out, TRUE);
}

void dmenu_history_free(DmenuHistory *h) {
  if (h == NULL) {
    return;
  }
  g_hash_table_destroy(h->entries);
  g_hash_table_destroy(h->scores);
  g_free(h->path);
  g_free(h);
}
