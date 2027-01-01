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

#define G_LOG_DOMAIN "Modes.Script"

/** The log domain of this dialog. */
#include "glib.h"

#include "display.h"
#include "helper.h"
#include "modes/script.h"
#include "rofi.h"
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#include "widgets/textbox.h"

#include "mode-private.h"

#include "rofi-icon-fetcher.h"

#include "modes/dmenuscriptshared.h"
#include "settings.h"
#include "view.h"

/** script-async: a script run whose output is read on the main loop. */
typedef struct {
  /** The script's stdout. */
  int fd;
  /** Its watch. */
  guint watch;
  /** Read and not parsed yet (a record without its delimiter). */
  GByteArray *buf;
  /** A refresh run: rows go to list, replacing the shown ones at the end.
   * Otherwise (the first run) they are added to the shown ones as read. */
  gboolean refresh;
  DmenuScriptEntry *list;
  unsigned int length;
  /** Entries allocated in the list being filled. */
  size_t actual_size;
  /** The prompt before the run: a `prompt` line changes it. */
  const char *prompt;
} ScriptAsyncRead;

typedef struct {
  /** ID of the current script. */
  unsigned int id;
  /** List of visible items. */
  DmenuScriptEntry *cmd_list;
  /** length list of visible items. */
  unsigned int cmd_list_length;

  /** Urgent list */
  struct rofi_range_pair *urgent_list;
  unsigned int num_urgent_list;
  /** Active list */
  struct rofi_range_pair *active_list;
  unsigned int num_active_list;
  /** Configuration settings. */
  char *message;
  char *prompt;
  char *data;
  gboolean do_markup;
  gboolean keep_selection;
  int64_t new_selection;
  char delim;
  /** no custom */
  gboolean no_custom;
  /** keep filter */
  gboolean keep_filter;

  gboolean use_hot_keys;

  int switch_mode;

  /** Rerun the script after this many ms (0: off), set by each run. */
  guint refresh_ms;
  /** The pending refresh timeout. */
  guint refresh_source;
  /** script-async: the run being read, NULL when none. */
  ScriptAsyncRead *reading;
  /** The run set a theme (applied to an open view by relayout). */
  gboolean theme_changed;

  /** preview-cmd: fills the preview-text widget; NULL for none. */
  char *preview_cmd;
  /** preview-delay: ms before running it. */
  unsigned int preview_delay;
  /** preview-markup: its output is pango markup. */
  gboolean preview_markup;
} ScriptModePrivateData;

/** ROFI_RETV for a run started by the `refresh` option. */
#define SCRIPT_RETV_REFRESH 4

static void script_mode_arm_refresh(Mode *sw);
static void script_mode_free_entry_list(DmenuScriptEntry *list,
                                        unsigned int length);

char *dmenuscript_preview_command(const char *tmpl,
                                  const DmenuScriptEntry *list,
                                  unsigned int length, unsigned int line,
                                  const char *filter) {
  if (tmpl == NULL || *tmpl == '\0' || list == NULL || line >= length) {
    return NULL;
  }
  char index[16];
  g_snprintf(index, sizeof(index), "%u", line);
  return rofi_expand_shell_placeholders(tmpl, "{s}", list[line].entry, "{i}",
                                        index, "{info}", list[line].info, "{q}",
                                        filter, NULL);
}

int dmenuscript_find_hotkey(const DmenuScriptEntry *list, unsigned int length,
                            const char *key) {
  for (unsigned int i = 0; list != NULL && i < length; i++) {
    if (list[i].hotkey != NULL && strcmp(list[i].hotkey, key) == 0) {
      return (int)i;
    }
  }
  return -1;
}

/** What tells a row from another: its info when it has one, else its text. */
static char *dmenuscript_row_id(const DmenuScriptEntry *e) {
  gboolean by_info = e->info != NULL && *e->info != '\0';
  const char *id = by_info ? e->info : e->entry;
  return g_strconcat(by_info ? "i" : "t", id != NULL ? id : "", NULL);
}

GHashTable *dmenuscript_row_ids(const DmenuScriptEntry *list,
                                unsigned int length) {
  GHashTable *ids =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  for (unsigned int i = 0; list != NULL && i < length; i++) {
    g_hash_table_add(ids, dmenuscript_row_id(&(list[i])));
  }
  return ids;
}

gboolean dmenuscript_rows_all_new(const DmenuScriptEntry *list,
                                  unsigned int length, GHashTable *old_ids) {
  for (unsigned int i = 0; list != NULL && i < length; i++) {
    char *id = dmenuscript_row_id(&(list[i]));
    gboolean known = g_hash_table_contains(old_ids, id);
    g_free(id);
    if (known) {
      return FALSE;
    }
  }
  return TRUE;
}

gboolean dmenuscript_parse_hotkeys_mode(const char *value, gboolean *accept) {
  if (g_strcmp0(value, "accept") == 0) {
    *accept = TRUE;
    return TRUE;
  }
  if (g_strcmp0(value, "select") == 0) {
    *accept = FALSE;
    return TRUE;
  }
  if (g_strcmp0(value, "off") != 0) {
    g_warning("hotkeys-when-empty: expected accept, select or off, got '%s'",
              value ? value : "");
  }
  return FALSE;
}

/**
 * Shared function between DMENU and Script mode.
 */
void dmenuscript_parse_entry_extras(G_GNUC_UNUSED Mode *sw,
                                    DmenuScriptEntry *entry, char *buffer,
                                    G_GNUC_UNUSED size_t length) {
  gchar **extras = g_strsplit(buffer, "\x1f", -1);
  gchar **extra = extras;
  for (; *extra != NULL && *(extra + 1) != NULL; extra += 2) {
    gchar *key = *extra;
    gchar *value = *(extra + 1);
    // Mark NULL
    *(extra) = NULL;
    *(extra + 1) = NULL;
    if (strcasecmp(key, "icon") == 0) {
      // Comma separated fallbacks; a color: swatch takes the rest, as its
      // gradient colors are comma separated too.
      char *swatch = strstr(value, "color:");
      if (swatch != NULL && (swatch == value || *(swatch - 1) == ',')) {
        if (swatch > value) {
          *(swatch - 1) = '\0';
        }
        char **names =
            (swatch > value) ? g_strsplit(value, ",", -1) : g_new0(char *, 1);
        guint n = g_strv_length(names);
        names = g_renew(char *, names, n + 2);
        names[n] = g_strdup(swatch);
        names[n + 1] = NULL;
        entry->icon_name = names;
      } else {
        entry->icon_name = g_strsplit(value, ",", -1);
      }
      g_free(value);
    } else if (strcasecmp(key, "display") == 0) {
      entry->display = value;
    } else if (strcasecmp(key, "meta") == 0) {
      entry->meta = value;
    } else if (strcasecmp(key, "info") == 0) {
      entry->info = value;
    } else if (strcasecmp(key, "hotkey") == 0) {
      g_free(entry->hotkey);
      entry->hotkey = value;
    } else if (strcasecmp(key, "details") == 0) {
      g_free(entry->details);
      entry->details = value;
    } else if (strcasecmp(key, "preview") == 0) {
      g_free(entry->preview);
      entry->preview = value;
    } else if (strcasecmp(key, "step") == 0) {
      g_free(entry->step);
      entry->step = value;
    } else if (strcasecmp(key, "nonselectable") == 0) {
      entry->nonselectable = g_ascii_strcasecmp(value, "true") == 0;
    } else if (strcasecmp(key, "disabled") == 0) {
      entry->disabled = g_ascii_strcasecmp(value, "true") == 0;
      g_free(value);
    } else if (strcasecmp(key, "permanent") == 0) {
      entry->permanent = g_ascii_strcasecmp(value, "true") == 0;
      g_free(value);
    } else if (strcasecmp(key, "selected") == 0) {
      entry->selected = g_ascii_strcasecmp(value, "true") == 0;
      g_free(value);
    } else if (strcasecmp(key, "urgent") == 0) {
      entry->urgent = g_ascii_strcasecmp(value, "true") == 0;
      g_free(value);
    } else if (strcasecmp(key, "active") == 0) {
      entry->active = g_ascii_strcasecmp(value, "true") == 0;
      g_free(value);
    } else {
      g_free(value);
    }
    g_free(key);
  }
  // Got an extra entry.. lets free it.
  if (*extras != NULL) {
    g_free(*extras);
  }
  g_free(extras);
}

/**
 * End of shared functions.
 */

static void script_switch_mode(Mode *sw, char *value) {
  int index = mode_lookup(value);
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;

  if (index >= 0) {
    pd->switch_mode = index;
  } else {
    g_warning("Mode \"%s\" not found, please make sure it's enabled.\n", value);
  }
}

/** Row hotkeys (hotkeys-when-empty): the row bound to key. */
static int script_hotkey_find(const char *key, void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return dmenuscript_find_hotkey(pd->cmd_list, pd->cmd_list_length, key);
}

/** Row hotkeys: the key bound to a row, for element-hotkey. */
static const char *script_hotkey_key_of(unsigned int line, void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].hotkey : NULL;
}

/** The details row option, for the details widget. */
static const char *script_details_of(unsigned int line, void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].details : NULL;
}

/** The preview row option, for the preview widget. */
static const char *script_preview_of(unsigned int line, void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].preview : NULL;
}

/** The preview-cmd option filled in for a row. */
static char *script_preview_command_of(unsigned int line, const char *filter,
                                       void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return dmenuscript_preview_command(pd->preview_cmd, pd->cmd_list,
                                     pd->cmd_list_length, line, filter);
}

/** Register (or drop) the script's preview command with the view. */
static void script_set_preview_command(Mode *sw) {
  ScriptModePrivateData *pd = sw->private_data;
  if (pd->preview_cmd == NULL) {
    rofi_view_set_preview_command(sw, NULL);
    return;
  }
  RofiViewPreviewCommand pc = {.command = script_preview_command_of,
                               .data = sw,
                               .delay_ms = pd->preview_delay,
                               .markup = pd->preview_markup};
  rofi_view_set_preview_command(sw, &pc);
}

/** The step row option: Left/Right step the row. */
static const char *script_step_of(unsigned int line, void *data) {
  const ScriptModePrivateData *pd = ((Mode *)data)->private_data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].step : NULL;
}

static void parse_header_entry(Mode *sw, char *line, ssize_t length) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  ssize_t length_key = 0; // strlen ( line );
  while (length_key < length && line[length_key] != '\x1f') {
    length_key++;
  }

  if ((length_key + 1) < length) {
    line[length_key] = '\0';
    char *value = line + length_key + 1;
    if (strcasecmp(line, "message") == 0) {
      g_free(pd->message);
      pd->message = strlen(value) ? g_strdup(value) : NULL;
    } else if (strcasecmp(line, "prompt") == 0) {
      g_free(pd->prompt);
      pd->prompt = g_strdup(value);
      sw->display_name = pd->prompt;
    } else if (strcasecmp(line, "markup-rows") == 0) {
      pd->do_markup = (strcasecmp(value, "true") == 0);
    } else if (strcasecmp(line, "urgent") == 0) {
      parse_ranges(value, &(pd->urgent_list), &(pd->num_urgent_list));
    } else if (strcasecmp(line, "active") == 0) {
      parse_ranges(value, &(pd->active_list), &(pd->num_active_list));
    } else if (strcasecmp(line, "delim") == 0) {
      pd->delim = helper_parse_char(value);
    } else if (strcasecmp(line, "no-custom") == 0) {
      pd->no_custom = (strcasecmp(value, "true") == 0);
    } else if (strcasecmp(line, "use-hot-keys") == 0) {
      pd->use_hot_keys = (strcasecmp(value, "true") == 0);
    } else if (strcasecmp(line, "keep-selection") == 0) {
      pd->keep_selection = (strcasecmp(value, "true") == 0);
    } else if (strcasecmp(line, "keep-filter") == 0) {
      pd->keep_filter = (strcasecmp(value, "true") == 0);
    } else if (strcasecmp(line, "new-selection") == 0) {
      pd->new_selection = (int64_t)g_ascii_strtoll(value, NULL, 0);
    } else if (strcasecmp(line, "data") == 0) {
      g_free(pd->data);
      pd->data = g_strdup(value);
    } else if (strcasecmp(line, "theme") == 0) {
      if (rofi_theme_parse_string((const char *)value)) {
        g_warning("Failed to parse: '%s'", value);
        rofi_clear_error_messages();
      } else {
        pd->theme_changed = TRUE;
      }
    } else if (strcasecmp(line, "switch-mode") == 0) {
      script_switch_mode(sw, value);
    } else if (strcasecmp(line, "hotkeys-when-empty") == 0) {
      gboolean accept = FALSE;
      if (dmenuscript_parse_hotkeys_mode(value, &accept)) {
        RofiViewHotkeys hk = {.find = script_hotkey_find,
                              .key_of = script_hotkey_key_of,
                              .data = sw,
                              .accept = accept};
        rofi_view_set_hotkeys(sw, &hk);
      } else {
        rofi_view_set_hotkeys(sw, NULL);
      }
    } else if (strcasecmp(line, "breadcrumb") == 0) {
      // The crumbs are \x1f separated, like the option itself; a blank
      // value (an empty one is not passed on) hides the breadcrumb.
      char *trimmed = g_strstrip(g_strdup(value));
      gboolean blank = *trimmed == '\0';
      g_free(trimmed);
      char **crumbs = blank ? NULL : g_strsplit(value, "\x1f", -1);
      rofi_view_set_breadcrumb(sw, (const char *const *)crumbs);
      g_strfreev(crumbs);
    } else if (strcasecmp(line, "preview-cmd") == 0) {
      g_free(pd->preview_cmd);
      pd->preview_cmd = (*value != '\0') ? g_strdup(value) : NULL;
      script_set_preview_command(sw);
    } else if (strcasecmp(line, "preview-delay") == 0) {
      gint64 ms = g_ascii_strtoll(value, NULL, 10);
      pd->preview_delay = (ms > 0) ? (unsigned int)MIN(ms, 60000) : 0;
      script_set_preview_command(sw);
    } else if (strcasecmp(line, "preview-markup") == 0) {
      pd->preview_markup = (strcasecmp(value, "true") == 0);
      script_set_preview_command(sw);
    } else if (strcasecmp(line, "refresh") == 0) {
      gint64 ms = g_ascii_strtoll(value, NULL, 10);
      pd->refresh_ms = (ms > 0) ? (guint)MIN(ms, (gint64)G_MAXUINT) : 0;
    }
  }
}

static void script_async_cancel(ScriptModePrivateData *pd);

/**
 * Start the script with arg and the ROFI_* environment of a run.
 *
 * @returns its stdout, -1 when it failed to start.
 */
static int script_spawn(Mode *sw, char *arg, int value, DmenuScriptEntry *entry,
                        char *input) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  int fd = -1;
  GError *error = NULL;
  char **argv = NULL;
  int argc = 0;
  // Reset these between runs.
  pd->new_selection = -1;
  pd->keep_selection = 0;
  pd->keep_filter = 0;
  pd->theme_changed = FALSE;
  // Each run asks for the next refresh again, or refreshing stops.
  pd->refresh_ms = 0;
  // Environment
  char **env = g_get_environ();

  char *str_value = g_strdup_printf("%d", value);
  env = g_environ_setenv(env, "ROFI_RETV", str_value, TRUE);
  g_free(str_value);

  str_value = g_strdup_printf("%d", (int)getpid());
  env = g_environ_setenv(env, "ROFI_OUTSIDE", str_value, TRUE);
  g_free(str_value);

  if (entry && entry->info) {
    env = g_environ_setenv(env, "ROFI_INFO", entry->info, TRUE);
  }
  if (pd->data) {
    env = g_environ_setenv(env, "ROFI_DATA", pd->data, TRUE);
  }

  if (input != NULL) {
    env = g_environ_setenv(env, "ROFI_INPUT", input, TRUE);
  }
  // A progressbar click: pass the fraction on once.
  if (rofi_get_clicked_value() != NULL) {
    env = g_environ_setenv(env, "ROFI_VALUE", rofi_get_clicked_value(), TRUE);
    rofi_set_clicked_value(-1.0);
  }

  if (g_shell_parse_argv(sw->ed, &argc, &argv, &error)) {
    argv = g_realloc(argv, (argc + 2) * sizeof(char *));
    argv[argc] = g_strdup(arg);
    argv[argc + 1] = NULL;
    g_spawn_async_with_pipes(NULL, argv, env, G_SPAWN_SEARCH_PATH, NULL, NULL,
                             NULL, NULL, &fd, NULL, &error);
  }
  g_strfreev(env);
  if (error != NULL) {
    char *msg = g_strdup_printf("Failed to execute: '%s'\nError: '%s'",
                                (char *)sw->ed, error->message);
    rofi_view_error_dialog(msg, FALSE);
    g_free(msg);
    // print error.
    g_error_free(error);
    fd = -1;
  }
  g_strfreev(argv);
  return fd;
}

/**
 * Parse one record of a script's output (a row, or a \0 option line):
 * buffer holds read_length bytes, the delimiter replaced by a '\0'.
 */
static void script_parse_record(Mode *sw, char *buffer, ssize_t read_length,
                                DmenuScriptEntry **list, unsigned int *length,
                                size_t *actual_size) {
  if (buffer[0] == '\0') {
    parse_header_entry(sw, &buffer[1], read_length - 1);
    return;
  }
  if (*actual_size < ((*length) + 2)) {
    *actual_size += 256;
    *list = g_realloc(*list, (*actual_size) * sizeof(DmenuScriptEntry));
  }
  DmenuScriptEntry *retv = *list;
  size_t buf_length = strlen(buffer);
  retv[(*length)].entry = rofi_force_utf8(buffer, buf_length);
  retv[(*length)].icon_name = NULL;
  retv[(*length)].display = NULL;
  retv[(*length)].meta = NULL;
  retv[(*length)].info = NULL;
  retv[(*length)].hotkey = NULL;
  retv[(*length)].details = NULL;
  retv[(*length)].preview = NULL;
  retv[(*length)].step = NULL;
  retv[(*length)].active = FALSE;
  retv[(*length)].urgent = FALSE;
  retv[(*length)].icon_fetch_uid = 0;
  retv[(*length)].icon_fetch_size = 0;
  retv[(*length)].icon_fetch_scale = 0;
  /* The memset below only clears the next slot, leaving the
   * first entry uninitialized. */
  retv[(*length)].icon_fallback_index = 0;
  retv[(*length)].nonselectable = FALSE;
  retv[(*length)].disabled = FALSE;
  retv[(*length)].permanent = FALSE;
  retv[(*length)].selected = FALSE;

  // Skip the '\0'
  buf_length++;
  if (buf_length > 0 && (read_length > (ssize_t)buf_length)) {
    dmenuscript_parse_entry_extras(sw, &(retv[(*length)]), buffer + buf_length,
                                   read_length - buf_length);
  }
  memset(&(retv[(*length) + 1]), 0, sizeof(DmenuScriptEntry));
  (*length)++;
}

static DmenuScriptEntry *execute_executor(Mode *sw, char *arg,
                                          unsigned int *length, int value,
                                          DmenuScriptEntry *entry,
                                          char *input) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  DmenuScriptEntry *retv = NULL;
  *length = 0;
  // This run's output replaces a run still being read.
  script_async_cancel(pd);
  int fd = script_spawn(sw, arg, value, entry, input);
  if (fd >= 0) {
    FILE *inp = fdopen(fd, "r");
    if (inp) {
      char *buffer = NULL;
      size_t buffer_length = 0;
      ssize_t read_length = 0;
      size_t actual_size = 0;
      while ((read_length = getdelim(&buffer, &buffer_length, pd->delim, inp)) >
             0) {
        // Filter out line-end.
        if (buffer[read_length - 1] == pd->delim) {
          buffer[read_length - 1] = '\0';
        }
        script_parse_record(sw, buffer, read_length, &retv, length,
                            &actual_size);
      }
      if (buffer) {
        free(buffer);
      }
      if (fclose(inp) != 0) {
        g_warning("Failed to close stdout off executor script: '%s'",
                  g_strerror(errno));
      }
    } else {
      close(fd);
    }
  }
  script_mode_arm_refresh(sw);
  return retv;
}

/**
 * Show the rows of a refresh run in place of the old ones, keeping the
 * highlight (or moving it to new-selection) when this mode is shown.
 */
static void script_mode_refresh_apply(Mode *sw, DmenuScriptEntry *new_list,
                                      unsigned int new_length,
                                      const char *prompt) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  RofiViewState *state = rofi_view_get_active();
  gboolean shown = state != NULL && rofi_view_get_mode(state) == sw;
  unsigned int selected =
      shown ? rofi_view_get_selected_line(state) : UINT32_MAX;
  if (pd->switch_mode >= 0) {
    g_warning("Script refresh: switch-mode is only honored after a selection.");
    pd->switch_mode = -1;
  }
  script_mode_free_entry_list(pd->cmd_list, pd->cmd_list_length);
  pd->cmd_list = new_list;
  pd->cmd_list_length = new_length;

  if (shown && sw->display_name != prompt) {
    rofi_view_switch_mode(state, sw);
  }
  if (state != NULL) {
    rofi_view_reload();
  }
  if (shown) {
    if (pd->new_selection >= 0 && pd->new_selection < pd->cmd_list_length) {
      rofi_view_set_selected_line(state, pd->new_selection);
    } else if (pd->cmd_list_length > 0 && selected != UINT32_MAX) {
      rofi_view_set_selected_line(state,
                                  MIN(selected, pd->cmd_list_length - 1));
    }
    rofi_view_queue_redraw();
  }
}

/** script-async: stop reading the run in progress (its rows read so far
 * stay, for a first run). */
static void script_async_cancel(ScriptModePrivateData *pd) {
  ScriptAsyncRead *rd = pd->reading;
  if (rd == NULL) {
    return;
  }
  pd->reading = NULL;
  if (rd->watch != 0) {
    g_source_remove(rd->watch);
  }
  close(rd->fd);
  if (rd->refresh) {
    script_mode_free_entry_list(rd->list, rd->length);
  }
  g_byte_array_free(rd->buf, TRUE);
  g_free(rd);
}

/** script-async: one record of the run being read. */
static void script_async_record(Mode *sw, ScriptAsyncRead *rd, char *record,
                                ssize_t length) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  if (rd->refresh) {
    script_parse_record(sw, record, length, &(rd->list), &(rd->length),
                        &(rd->actual_size));
  } else {
    script_parse_record(sw, record, length, &(pd->cmd_list),
                        &(pd->cmd_list_length), &(rd->actual_size));
  }
}

/** script-async: the run ended (its stdout closed). */
static void script_async_finish(Mode *sw) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  ScriptAsyncRead *rd = pd->reading;
  pd->reading = NULL;
  close(rd->fd);
  if (rd->refresh) {
    script_mode_refresh_apply(sw, rd->list, rd->length, rd->prompt);
  } else {
    RofiViewState *state = rofi_view_get_active();
    if (state != NULL) {
      // A theme line read after the window was built: build it again.
      if (pd->theme_changed) {
        rofi_view_relayout(state);
      }
      rofi_view_reload();
    }
  }
  pd->theme_changed = FALSE;
  g_byte_array_free(rd->buf, TRUE);
  g_free(rd);
  script_mode_arm_refresh(sw);
}

/** script-async: read what the script wrote, parse its whole records. */
static gboolean script_async_read(G_GNUC_UNUSED gint fd,
                                  G_GNUC_UNUSED GIOCondition condition,
                                  gpointer data) {
  Mode *sw = data;
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  ScriptAsyncRead *rd = pd->reading;
  gboolean eof = FALSE;
  guint8 chunk[65536];
  ssize_t n = read(rd->fd, chunk, sizeof(chunk));
  if (n > 0) {
    g_byte_array_append(rd->buf, chunk, (guint)n);
  } else if (n == 0 || (errno != EAGAIN && errno != EINTR)) {
    eof = TRUE;
  }
  gboolean changed = FALSE;
  guint start = 0;
  // A delim option changes the delimiter for the records after it.
  for (;;) {
    guint8 *at = memchr(rd->buf->data + start, pd->delim, rd->buf->len - start);
    if (at == NULL) {
      break;
    }
    guint rlen = (guint)(at - (rd->buf->data + start));
    *at = '\0';
    script_async_record(sw, rd, (char *)(rd->buf->data + start), rlen + 1);
    start += rlen + 1;
    changed = TRUE;
  }
  if (eof && start < rd->buf->len) {
    // The last record, without a delimiter.
    guint rlen = rd->buf->len - start;
    g_byte_array_append(rd->buf, (const guint8 *)"", 1);
    script_async_record(sw, rd, (char *)(rd->buf->data + start), rlen);
    start = rd->buf->len;
    changed = TRUE;
  }
  g_byte_array_remove_range(rd->buf, 0, start);
  if (eof) {
    rd->watch = 0;
    script_async_finish(sw);
    return G_SOURCE_REMOVE;
  }
  if (changed && !rd->refresh) {
    // A first run: show its rows (and prompt) as they come.
    RofiViewState *state = rofi_view_get_active();
    if (state != NULL) {
      if (rofi_view_get_mode(state) == sw && sw->display_name != rd->prompt) {
        rofi_view_switch_mode(state, sw);
      }
      rofi_view_reload();
    }
    rd->prompt = sw->display_name;
  }
  return G_SOURCE_CONTINUE;
}

/**
 * script-async: run the script, reading its output on the main loop.
 *
 * @returns FALSE when it failed to start.
 */
static gboolean script_async_start(Mode *sw, gboolean refresh, int value,
                                   char *input) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  script_async_cancel(pd);
  const char *prompt = sw->display_name;
  int fd = script_spawn(sw, NULL, value, NULL, input);
  if (fd < 0) {
    return FALSE;
  }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  ScriptAsyncRead *rd = g_malloc0(sizeof(*rd));
  rd->fd = fd;
  rd->buf = g_byte_array_new();
  rd->refresh = refresh;
  rd->prompt = prompt;
  pd->reading = rd;
  rd->watch =
      g_unix_fd_add(fd, G_IO_IN | G_IO_HUP | G_IO_ERR, script_async_read, sw);
  return TRUE;
}

/** Rerun the script for the `refresh` option, keeping filter and highlight. */
static gboolean script_mode_refresh(gpointer data) {
  Mode *sw = data;
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  pd->refresh_source = 0;
  RofiViewState *state = rofi_view_get_active();
  if (state == NULL || rofi_view_get_mode(state) != sw || pd->reading != NULL) {
    // Another mode is shown (or combi), or a run is still being read: try
    // again later.
    script_mode_arm_refresh(sw);
    return G_SOURCE_REMOVE;
  }
  char *input = g_strdup(rofi_view_get_user_input(state));
  if (config.script_async) {
    if (!script_async_start(sw, TRUE, SCRIPT_RETV_REFRESH, input)) {
      script_mode_arm_refresh(sw);
    }
    g_free(input);
    return G_SOURCE_REMOVE;
  }
  const char *prompt = sw->display_name;
  unsigned int new_length = 0;
  DmenuScriptEntry *new_list =
      execute_executor(sw, NULL, &new_length, SCRIPT_RETV_REFRESH, NULL, input);
  g_free(input);
  script_mode_refresh_apply(sw, new_list, new_length, prompt);
  return G_SOURCE_REMOVE;
}

static void script_mode_arm_refresh(Mode *sw) {
  ScriptModePrivateData *pd = (ScriptModePrivateData *)sw->private_data;
  if (pd->refresh_source > 0) {
    g_source_remove(pd->refresh_source);
    pd->refresh_source = 0;
  }
  if (pd->refresh_ms > 0) {
    pd->refresh_source = g_timeout_add(pd->refresh_ms, script_mode_refresh, sw);
  }
}

static void script_switcher_free(Mode *sw) {
  if (sw == NULL) {
    return;
  }
  g_free(sw->name);
  g_free(sw->ed);
  g_free(sw);
}

static int script_mode_init(Mode *sw) {
  if (sw->private_data == NULL) {
    ScriptModePrivateData *pd = g_malloc0(sizeof(*pd));
    pd->delim = '\n';
    pd->preview_delay = 100;
    sw->private_data = (void *)pd;
    // script-async: the window does not wait for the first run (a script
    // that fails to start has shown its error either way).
    if (config.script_async) {
      script_async_start(sw, FALSE, 0, NULL);
    } else {
      pd->cmd_list =
          execute_executor(sw, NULL, &(pd->cmd_list_length), 0, NULL, NULL);
    }
    rofi_view_set_details_source(sw, script_details_of, sw);
    rofi_view_set_preview_source(sw, script_preview_of, sw);
    rofi_view_set_step_source(sw, script_step_of, sw);
    pd->switch_mode = -1;
  }
  return TRUE;
}
static unsigned int script_mode_get_num_entries(const Mode *sw) {
  const ScriptModePrivateData *rmpd =
      (const ScriptModePrivateData *)sw->private_data;
  return rmpd->cmd_list_length;
}

static void script_mode_reset_highlight(Mode *sw) {
  ScriptModePrivateData *rmpd = (ScriptModePrivateData *)sw->private_data;

  rmpd->num_urgent_list = 0;
  g_free(rmpd->urgent_list);
  rmpd->urgent_list = NULL;
  rmpd->num_active_list = 0;
  g_free(rmpd->active_list);
  rmpd->active_list = NULL;
}

static void script_mode_free_entry_list(DmenuScriptEntry *list,
                                        unsigned int length) {
  for (unsigned int i = 0; i < length; i++) {
    g_free(list[i].entry);
    g_strfreev(list[i].icon_name);
    g_free(list[i].display);
    g_free(list[i].meta);
    g_free(list[i].info);
    g_free(list[i].hotkey);
    g_free(list[i].details);
    g_free(list[i].preview);
    g_free(list[i].step);
  }
  g_free(list);
}
static ModeMode script_mode_result(Mode *sw, int mretv, char **input,
                                   unsigned int selected_line) {
  ScriptModePrivateData *rmpd = (ScriptModePrivateData *)sw->private_data;
  ModeMode retv = MODE_EXIT;
  DmenuScriptEntry *new_list = NULL;
  unsigned int new_length = 0;
  // store them as they might be different on next executor and reset.
  gboolean keep_filter = rmpd->keep_filter;
  gboolean keep_selection = rmpd->keep_selection;

  // A disabled row is refused: no accept, custom key or step.
  if ((mretv & (MENU_OK | MENU_CUSTOM_COMMAND)) &&
      !(mretv & MENU_CUSTOM_INPUT) && selected_line != UINT32_MAX &&
      selected_line < rmpd->cmd_list_length &&
      rmpd->cmd_list[selected_line].disabled) {
    return RELOAD_DIALOG;
  }
  if ((mretv & MENU_CUSTOM_COMMAND)) {
    // A row step (its row opted in) reaches the script without use-hot-keys.
    if (rmpd->use_hot_keys || rofi_get_clicked_is_step()) {
      script_mode_reset_highlight(sw);
      if (selected_line != UINT32_MAX) {
        new_list = execute_executor(sw, rmpd->cmd_list[selected_line].entry,
                                    &new_length, 10 + (mretv & MENU_LOWER_MASK),
                                    &(rmpd->cmd_list[selected_line]), *input);
      } else {
        if (rmpd->no_custom == FALSE) {
          new_list =
              execute_executor(sw, *input, &new_length,
                               10 + (mretv & MENU_LOWER_MASK), NULL, *input);
        } else {
          return RELOAD_DIALOG;
        }
      }
    } else {
      retv = (mretv & MENU_LOWER_MASK);
      return retv;
    }
  } else if ((mretv & MENU_ENTRY_DELETE) && selected_line != UINT32_MAX) {
    script_mode_reset_highlight(sw);
    new_list =
        execute_executor(sw, rmpd->cmd_list[selected_line].entry, &new_length,
                         3, &(rmpd->cmd_list[selected_line]), *input);
  } else if ((mretv & MENU_OK) && rmpd->cmd_list[selected_line].entry != NULL) {
    if (rmpd->cmd_list[selected_line].nonselectable) {
      return RELOAD_DIALOG;
    }
    script_mode_reset_highlight(sw);
    new_list =
        execute_executor(sw, rmpd->cmd_list[selected_line].entry, &new_length,
                         1, &(rmpd->cmd_list[selected_line]), *input);
  } else if ((mretv & MENU_CUSTOM_INPUT) && *input != NULL) {
    if (rmpd->no_custom == FALSE) {
      script_mode_reset_highlight(sw);
      new_list = execute_executor(sw, *input, &new_length, 2, NULL, *input);
    } else {
      return RELOAD_DIALOG;
    }
  }

  if (rmpd->switch_mode >= 0) {
    script_mode_free_entry_list(new_list, new_length);
    retv = rmpd->switch_mode;
    free(*input);
    *input = NULL;
    rmpd->switch_mode = -1;
    return retv;
  }

  // If a new list was generated, use that an loop around.
  if (new_list != NULL) {
    GHashTable *old_ids =
        dmenuscript_row_ids(rmpd->cmd_list, rmpd->cmd_list_length);
    script_mode_free_entry_list(rmpd->cmd_list, rmpd->cmd_list_length);
    rmpd->cmd_list = new_list;
    rmpd->cmd_list_length = new_length;
    gboolean restart = dmenuscript_rows_all_new(rmpd->cmd_list,
                                                rmpd->cmd_list_length, old_ids);
    g_hash_table_unref(old_ids);
    if (keep_selection) {
      if (rmpd->new_selection >= 0 &&
          rmpd->new_selection < rmpd->cmd_list_length) {
        // Another menu: scrolled from its first row, not from where the old
        // one was.
        if (restart && rofi_view_get_mode(rofi_view_get_active()) == sw) {
          rofi_view_restart_list(rofi_view_get_active());
        }
        rofi_view_set_selected_line(rofi_view_get_active(),
                                    rmpd->new_selection);
      } else {
        rofi_view_set_selected_line(rofi_view_get_active(), selected_line);
      }
    } else {
      rofi_view_set_selected_line(rofi_view_get_active(), 0);
    }
    if (keep_filter == FALSE) {
      g_free(*input);
      *input = NULL;
    }
    retv = RELOAD_DIALOG;
  }
  return retv;
}

static void script_mode_destroy(Mode *sw) {
  ScriptModePrivateData *rmpd = (ScriptModePrivateData *)sw->private_data;
  if (rmpd != NULL) {
    rofi_view_set_hotkeys(sw, NULL);
    rofi_view_set_details_source(sw, NULL, NULL);
    rofi_view_set_preview_source(sw, NULL, NULL);
    rofi_view_set_step_source(sw, NULL, NULL);
    rofi_view_set_preview_command(sw, NULL);
    g_free(rmpd->preview_cmd);
    rofi_view_set_breadcrumb(sw, NULL);
    if (rmpd->refresh_source > 0) {
      g_source_remove(rmpd->refresh_source);
    }
    script_async_cancel(rmpd);
    script_mode_free_entry_list(rmpd->cmd_list, rmpd->cmd_list_length);
    g_free(rmpd->message);
    g_free(rmpd->prompt);
    g_free(rmpd->data);
    g_free(rmpd->urgent_list);
    g_free(rmpd->active_list);
    g_free(rmpd);
    sw->private_data = NULL;
  }
}
static inline unsigned int get_index(unsigned int length, int index) {
  if (index >= 0) {
    return index;
  }
  if (((unsigned int)-index) <= length) {
    return length + index;
  }
  // Out of range.
  return UINT_MAX;
}
static char *_get_display_value(const Mode *sw, unsigned int selected_line,
                                G_GNUC_UNUSED int *state,
                                G_GNUC_UNUSED GList **list, int get_entry) {
  ScriptModePrivateData *pd = sw->private_data;
  for (unsigned int i = 0; i < pd->num_active_list; i++) {
    unsigned int start =
        get_index(pd->cmd_list_length, pd->active_list[i].start);
    unsigned int stop = get_index(pd->cmd_list_length, pd->active_list[i].stop);
    if (selected_line >= start && selected_line <= stop) {
      *state |= ACTIVE;
    }
  }
  for (unsigned int i = 0; i < pd->num_urgent_list; i++) {
    unsigned int start =
        get_index(pd->cmd_list_length, pd->urgent_list[i].start);
    unsigned int stop = get_index(pd->cmd_list_length, pd->urgent_list[i].stop);
    if (selected_line >= start && selected_line <= stop) {
      *state |= URGENT;
    }
  }
  if (pd->cmd_list[selected_line].urgent) {
    *state |= URGENT;
  }
  if (pd->cmd_list[selected_line].active) {
    *state |= ACTIVE;
  }
  if (pd->cmd_list[selected_line].disabled) {
    *state |= DISABLED;
  }
  if (pd->do_markup) {
    *state |= MARKUP;
  }
  if (pd->cmd_list[selected_line].display) {
    return get_entry ? g_strdup(pd->cmd_list[selected_line].display) : NULL;
  } else {
    return get_entry ? g_strdup(pd->cmd_list[selected_line].entry) : NULL;
  }
}

static int script_token_match(const Mode *sw, rofi_int_matcher **tokens,
                              unsigned int index) {
  ScriptModePrivateData *rmpd = sw->private_data;
  /** Strip out the markup when matching. */
  char *esc = NULL;

  if (rmpd->cmd_list[index].permanent == TRUE) {
    // Always match
    return 1;
  }

  if (rmpd->do_markup) {
    pango_parse_markup(rmpd->cmd_list[index].entry, -1, 0, NULL, &esc, NULL,
                       NULL);
  } else {
    esc = rmpd->cmd_list[index].entry;
  }
  if (esc) {
    int match = 1;
    if (tokens) {
      for (int j = 0; match && tokens[j] != NULL; j++) {
        rofi_int_matcher *ftokens[2] = {tokens[j], NULL};
        int test = 0;
        test = helper_token_match(ftokens, esc);
        if (test == tokens[j]->invert && rmpd->cmd_list[index].meta) {
          test = helper_token_match(ftokens, rmpd->cmd_list[index].meta);
        }

        if (test == 0) {
          match = 0;
        }
      }
    }
    if (rmpd->do_markup) {
      g_free(esc);
    }
    return match;
  }
  return FALSE;
}
static char *script_get_message(const Mode *sw) {
  ScriptModePrivateData *pd = sw->private_data;
  return g_strdup(pd->message);
}
static cairo_surface_t *script_get_icon(const Mode *sw,
                                        unsigned int selected_line,
                                        unsigned int height) {
  ScriptModePrivateData *pd =
      (ScriptModePrivateData *)mode_get_private_data(sw);

  const guint scale = display_scale();

  g_return_val_if_fail(pd->cmd_list != NULL, NULL);
  DmenuScriptEntry *dr = &(pd->cmd_list[selected_line]);
  if (dr->icon_name == NULL) {
    return NULL;
  }

  /* A row icon and icon-current-entry ask for the same entry at different
   * sizes; one cached uid cannot serve both. */
  cairo_surface_t *surface = NULL;
  if (dr->icon_fetch_uid > 0 && dr->icon_fetch_size == height &&
      dr->icon_fetch_scale == scale) {
    gboolean query_done =
        rofi_icon_fetcher_get_ex(dr->icon_fetch_uid, &surface);

    if (surface != NULL) {
      return surface;
    } else if (query_done) {
      dr->icon_fallback_index++;
      dr->icon_fetch_uid = 0;
    } else {
      return NULL;
    }
  }

  char *current_icon = NULL;
  if (dr->icon_name && dr->icon_fallback_index >= 0) {
    int icon_count = g_strv_length(dr->icon_name);
    if (dr->icon_fallback_index < icon_count) {
      current_icon = dr->icon_name[dr->icon_fallback_index];
    }
  }
  if (current_icon) {
    dr->icon_fetch_uid = rofi_icon_fetcher_query(current_icon, height);
    dr->icon_fetch_size = height;
    dr->icon_fetch_scale = scale;
    /* The sizes alternate, so returning NULL would blank the icon on every
     * frame, not just the first. */
    rofi_icon_fetcher_get_ex(dr->icon_fetch_uid, &surface);
    return surface;
  }

  dr->icon_fetch_uid = 0;
  return NULL;
}

#include "mode-private.h"

/** Structure that holds a user script
 * found in $config/rofi/scripts/
 */
typedef struct ScriptUser {
  /** name of the script */
  char *name;
  /** path to the script. */
  char *path;
} ScriptUser;

/** list of user_scripts. */
ScriptUser *user_scripts = NULL;
/** number of user scripts collected */
size_t num_scripts = 0;

void script_mode_cleanup(void) {
  for (size_t i = 0; i < num_scripts; i++) {
    g_free(user_scripts[i].name);
    g_free(user_scripts[i].path);
  }
  g_free(user_scripts);
}
void script_mode_gather_user_scripts(void) {
  const char *cpath = g_get_user_config_dir();
  char *script_dir = g_build_filename(cpath, "rofi", "scripts", NULL);
  if (g_file_test(script_dir, G_FILE_TEST_EXISTS | G_FILE_TEST_IS_DIR) ==
      FALSE) {
    g_free(script_dir);
    return;
  }
  GDir *sd = g_dir_open(script_dir, 0, NULL);
  if (sd) {
    const char *file = NULL;
    while ((file = g_dir_read_name(sd)) != NULL) {
      char *sp = g_build_filename(cpath, "rofi", "scripts", file, NULL);
      user_scripts =
          g_realloc(user_scripts, sizeof(ScriptUser) * (num_scripts + 1));
      user_scripts[num_scripts].path = sp;
      user_scripts[num_scripts].name = g_strdup(file);
      char *dot = strrchr(user_scripts[num_scripts].name, '.');
      if (dot) {
        *dot = '\0';
      }
      num_scripts++;
    }
    g_dir_close(sd);
  }

  g_free(script_dir);
}

static int script_mode_has_user_script(char const *const user) {

  for (size_t i = 0; i < num_scripts; i++) {
    if (g_strcmp0(user_scripts[i].name, user) == 0) {
      return i;
    }
  }
  return -1;
}

Mode *script_mode_parse_setup(const char *str) {
  int ui = 0;
  if ((ui = script_mode_has_user_script(str)) >= 0) {
    Mode *sw = g_malloc0(sizeof(*sw));
    sw->name = g_strdup(user_scripts[ui].name);
    sw->ed = g_strdup(user_scripts[ui].path);
    sw->free = script_switcher_free;
    sw->_init = script_mode_init;
    sw->_get_num_entries = script_mode_get_num_entries;
    sw->_result = script_mode_result;
    sw->_destroy = script_mode_destroy;
    sw->_token_match = script_token_match;
    sw->_get_message = script_get_message;
    sw->_get_icon = script_get_icon;
    sw->_get_completion = NULL, sw->_preprocess_input = NULL,
    sw->_get_display_value = _get_display_value;
    sw->type = MODE_TYPE_SWITCHER;
    return sw;
  }
  Mode *sw = g_malloc0(sizeof(*sw));
  unsigned int index = 0;
  const char *const sep = ":";
  char **tokens = g_strsplit(str, sep, 2);
  if (tokens) {
    index = g_strv_length(tokens);
    sw->name = g_strdup(tokens[0]);
    sw->ed = (void *)rofi_expand_path(tokens[1]);
    g_strfreev(tokens);
  }
  if (index == 2) {
    sw->free = script_switcher_free;
    sw->_init = script_mode_init;
    sw->_get_num_entries = script_mode_get_num_entries;
    sw->_result = script_mode_result;
    sw->_destroy = script_mode_destroy;
    sw->_token_match = script_token_match;
    sw->_get_message = script_get_message;
    sw->_get_icon = script_get_icon;
    sw->_get_completion = NULL, sw->_preprocess_input = NULL,
    sw->_get_display_value = _get_display_value;
    sw->type = MODE_TYPE_SWITCHER;

    return sw;
  }
  fprintf(
      stderr,
      "The script command '%s' has %u options, but needs 2: <name>:<script>.",
      str, index);
  script_switcher_free(sw);
  return NULL;
}

gboolean script_mode_is_valid(const char *token) {
  if (script_mode_has_user_script(token) >= 0) {
    return TRUE;
  }
  return strchr(token, ':') != NULL;
}

void script_user_list(gboolean is_term) {

  for (unsigned int i = 0; i < num_scripts; i++) {
    printf("        • %s%s%s (%s)\n", is_term ? (color_bold) : "",
           user_scripts[i].name, is_term ? color_reset : "",
           user_scripts[i].path);
  }
}
