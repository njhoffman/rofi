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

#ifndef ROFI_MODE_DMENU_HISTORY_H
#define ROFI_MODE_DMENU_HISTORY_H

#include <glib.h>

/**
 * @defgroup DMenuHistory DMenu history
 * @ingroup DMENU
 *
 * dmenu -history NAME: rows picked before rank first. Each key (a row's info,
 * else its text) has a score that grows by one per pick and halves every
 * #DMENU_HISTORY_HALF_LIFE seconds without one (frecency).
 *
 * @{
 */

/** Seconds for a score to halve without picks: 30 days. */
#define DMENU_HISTORY_HALF_LIFE (30.0 * 24 * 60 * 60)

/** Pick history of one -history NAME. */
typedef struct _DmenuHistory DmenuHistory;

/**
 * @param name The -history NAME: letters, digits, '.', '_' and '-', not
 * starting with '.'.
 *
 * @returns TRUE when name can be used as a history name.
 */
gboolean dmenu_history_name_valid(const char *name);

/**
 * @param path The history file; it need not exist.
 * @param now  The current time, in seconds since the epoch.
 *
 * Read a history file. Scores are decayed to now once; picks recorded later
 * are saved but do not change the scores this history gives.
 *
 * @returns the history, free with dmenu_history_free().
 */
DmenuHistory *dmenu_history_open(const char *path, gint64 now);

/**
 * @param h   The history.
 * @param key A row's key.
 *
 * @returns the key's score when the history was opened, 0 for none.
 */
double dmenu_history_score(const DmenuHistory *h, const char *key);

/**
 * @param h    The history.
 * @param keys The keys picked, NULL terminated.
 * @param now  The current time, in seconds since the epoch.
 * @param max  The most keys to keep (the highest scores), 0 for no limit.
 *
 * Record picks and rewrite the history file (atomically). A failure to write
 * is logged.
 */
void dmenu_history_record(DmenuHistory *h, const char *const *keys, gint64 now,
                          unsigned int max);

/**
 * @param h The history, or NULL.
 *
 * Free the history.
 */
void dmenu_history_free(DmenuHistory *h);

/** @} */
#endif // ROFI_MODE_DMENU_HISTORY_H
