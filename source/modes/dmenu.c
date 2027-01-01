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

/** The log domain of this dialog. */
#define G_LOG_DOMAIN "Modes.DMenu"
#include "config.h"

#include "display.h"
#include "helper.h"
#include "keyb.h"
#include "modes/dmenu-control.h"
#include "modes/dmenu-history.h"
#include "modes/dmenu.h"
#include "rofi-icon-fetcher.h"
#include "rofi.h"
#include "settings.h"
#include "view.h"
#include "widgets/textbox.h"
#include "xrmoptions.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <gio/gio.h>
#include <gio/gunixinputstream.h>
#include <glib-unix.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "modes/dmenuscriptshared.h"

static int dmenu_mode_init(Mode *sw);
static int dmenu_token_match(const Mode *sw, rofi_int_matcher **tokens,
                             unsigned int index);
static cairo_surface_t *
dmenu_get_icon(const Mode *sw, unsigned int selected_line, unsigned int height);
static char *dmenu_get_message(const Mode *sw);

static inline unsigned int bitget(uint32_t const *const array,
                                  unsigned int index) {
  uint32_t bit = index % 32;
  uint32_t val = array[index / 32];
  return (val >> bit) & 1;
}

static inline void bittoggle(uint32_t *const array, unsigned int index) {
  uint32_t bit = index % 32;
  uint32_t *v = &array[index / 32];
  *v ^= 1 << bit;
}

typedef struct {
  /** Settings */
  // Separator.
  char separator;

  unsigned int selected_line;
  char *message;
  char *format;
  struct rofi_range_pair *urgent_list;
  unsigned int num_urgent_list;
  struct rofi_range_pair *active_list;
  unsigned int num_active_list;
  uint32_t *selected_list;
  unsigned int num_selected_list;
  unsigned int do_markup;
  // List with entries.
  DmenuScriptEntry *cmd_list;
  unsigned int cmd_list_real_length;
  unsigned int cmd_list_length;
  unsigned int only_selected;
  unsigned int selected_count;

  gchar **columns;
  gchar *column_separator;
  gboolean multi_select;

  GThread *reading_thread;
  GAsyncQueue *async_queue;
  gboolean async;
  FILE *fd_file;
  int fd;
  int pipefd[2];
  int pipefd2[2];
  guint wake_source;
  gboolean loading;

  char *ballot_selected;
  char *ballot_unselected;

  /** -persist: report accepts on stdout and keep the menu open. */
  gboolean persist;
  /** -persist: the watch for stdout's reader hanging up (0: none). */
  guint stdout_watch;
  /** Stdout's reader is gone: the menu is being closed. */
  guint reader_gone;
  /** Closed from outside (`close`, or the reader is gone): -only-match does
   * not keep it open. */
  gboolean closing;
  /** -persist-events select: report highlight changes on stdout. */
  gboolean events_select;
  /** -persist-events input: report the typed text on stdout. */
  gboolean events_input;
  /** -persist-events input: the timer writing it once typing pauses. */
  guint input_timer;
  /** -persist-events input: the text to write, and the text last written. */
  char *input_pending;
  char *input_written;
  /** The menu's view (NULL before it is created and once it is freed). An
   * error dialog can cover it: rofi_view_get_active() is then the dialog. */
  RofiViewState *view;
  /** A control `rows` set the rows: rows still read from the input are
   * dropped. */
  gboolean input_dropped;
  /** A control `rows` is placing the highlight: it reports it once. */
  gboolean rows_replacing;
  /** -history NAME: past picks, ranking the rows (NULL without). */
  DmenuHistory *history;
  /** -hotkeys-when-empty: row hotkeys on, and whether they accept. */
  gboolean hotkeys;
  gboolean hotkeys_accept;
  /** -breadcrumb-delim: separator of the -breadcrumb path. */
  char *breadcrumb_delim;
  /** -preview-cmd, -preview-delay, -preview-markup. */
  char *preview_cmd;
  unsigned int preview_delay;
  gboolean preview_markup;
  /** -control-socket listener. */
  DmenuControl *control;
  /** Message and prompt set over the control socket. */
  char *owned_message;
  char *owned_prompt;
} DmenuModePrivateData;

static void dmenu_stdout_unwatch(DmenuModePrivateData *pd);

/** Free what a row holds. */
static void dmenu_entry_clear(DmenuScriptEntry *e) {
  g_free(e->entry);
  g_strfreev(e->icon_name);
  g_free(e->display);
  g_free(e->meta);
  g_free(e->info);
  g_free(e->hotkey);
  g_free(e->details);
  g_free(e->preview);
  g_free(e->step);
}

/** -multi-select: size the checked-rows bitset for the rows there are. */
static void dmenu_selected_fit(DmenuModePrivateData *pd) {
  if (pd->num_selected_list == pd->cmd_list_length) {
    return;
  }
  size_t new_length = pd->cmd_list_length / 32 + 1;
  pd->selected_list =
      g_realloc(pd->selected_list, sizeof(uint32_t) * (new_length));
  if (pd->num_selected_list == 0) {
    memset(pd->selected_list, 0, new_length * sizeof(uint32_t));
  } else {
    size_t old_length = pd->num_selected_list / 32 + 1;
    if (new_length > old_length) {
      memset(&pd->selected_list[old_length], 0,
             (new_length - old_length) * sizeof(uint32_t));
    }
  }
  pd->num_selected_list = pd->cmd_list_length;
}

/** -multi-select: check (or uncheck) row line, keeping the count. */
static void dmenu_selected_set(DmenuModePrivateData *pd, unsigned int line,
                               gboolean on) {
  dmenu_selected_fit(pd);
  if (line >= pd->num_selected_list ||
      (bitget(pd->selected_list, line) != 0) == (on != FALSE)) {
    return;
  }
  bittoggle(pd->selected_list, line);
  if (on) {
    pd->selected_count++;
  } else {
    pd->selected_count--;
  }
}

/** -multi-select: show "checked/rows" in the overlay, nothing at 0. */
static void dmenu_selected_overlay(DmenuModePrivateData *pd,
                                   RofiViewState *state) {
  if (state == NULL) {
    return;
  }
  if (pd->selected_count > 0) {
    char *str =
        g_strdup_printf("%u/%u", pd->selected_count, pd->cmd_list_length);
    rofi_view_set_overlay(state, str);
    g_free(str);
  } else {
    rofi_view_set_overlay(state, NULL);
  }
}

/** -multi-select: check the rows from `from` on that ask for it (the
 * `selected` row option). */
static void dmenu_selected_preset(DmenuModePrivateData *pd, unsigned int from) {
  if (!pd->multi_select) {
    return;
  }
  for (unsigned int i = from; i < pd->cmd_list_length; i++) {
    if (pd->cmd_list[i].selected) {
      dmenu_selected_set(pd, i, TRUE);
    }
  }
}

/** kb-select-all/none/invert on the rows shown. */
static void dmenu_multi_select(RofiViewState *state,
                               RofiViewSelectAction action,
                               const unsigned int *lines,
                               unsigned int num_lines, void *data) {
  DmenuModePrivateData *pd = data;
  if (action == ROFI_VIEW_SELECT_NONE) {
    for (unsigned int i = 0; i < pd->cmd_list_length; i++) {
      dmenu_selected_set(pd, i, FALSE);
    }
  } else {
    dmenu_selected_fit(pd);
    for (unsigned int j = 0; j < num_lines; j++) {
      unsigned int i = lines[j];
      if (i >= pd->cmd_list_length || pd->cmd_list[i].nonselectable ||
          pd->cmd_list[i].disabled) {
        continue;
      }
      gboolean on = (action == ROFI_VIEW_SELECT_ALL)
                        ? TRUE
                        : !bitget(pd->selected_list, i);
      dmenu_selected_set(pd, i, on);
    }
  }
  dmenu_selected_overlay(pd, state);
}

/** Maximum number of lines rofi parses async before it pushes it to the main
 * thread. */
#define BLOCK_LINES_SIZE 2048
typedef struct {
  unsigned int length;
  DmenuScriptEntry values[BLOCK_LINES_SIZE];
  DmenuModePrivateData *pd;
} Block;

/** Free a block and the rows it holds. */
static void dmenu_block_free(Block *block) {
  for (unsigned int i = 0; i < block->length; i++) {
    dmenu_entry_clear(&(block->values[i]));
  }
  g_free(block);
}

static void read_add_block(DmenuModePrivateData *pd, Block **block, char *data,
                           gsize len) {

  if ((*block) == NULL) {
    (*block) = g_malloc0(sizeof(Block));
    (*block)->pd = pd;
    (*block)->length = 0;
  }
  gsize data_len = len;
  // Init.
  (*block)->values[(*block)->length].icon_fetch_uid = 0;
  (*block)->values[(*block)->length].icon_fetch_size = 0;
  (*block)->values[(*block)->length].icon_fetch_scale = 0;
  (*block)->values[(*block)->length].icon_fallback_index = 0;
  (*block)->values[(*block)->length].icon_name = NULL;
  (*block)->values[(*block)->length].meta = NULL;
  (*block)->values[(*block)->length].info = NULL;
  (*block)->values[(*block)->length].hotkey = NULL;
  (*block)->values[(*block)->length].details = NULL;
  (*block)->values[(*block)->length].preview = NULL;
  (*block)->values[(*block)->length].step = NULL;
  (*block)->values[(*block)->length].nonselectable = FALSE;
  (*block)->values[(*block)->length].disabled = FALSE;
  (*block)->values[(*block)->length].permanent = FALSE;
  (*block)->values[(*block)->length].selected = FALSE;
  char *end = data;
  while (end < data + len && *end != '\0') {
    end++;
  }
  if (end != data + len) {
    data_len = end - data;
    dmenuscript_parse_entry_extras(NULL, &((*block)->values[(*block)->length]),
                                   end + 1, len - data_len);
  }
  char *utfstr = rofi_force_utf8(data, data_len);
  (*block)->values[(*block)->length].entry = utfstr;

  (*block)->length++;
}

static void read_add(DmenuModePrivateData *pd, char *data, gsize len) {
  gsize data_len = len;
  if ((pd->cmd_list_length + 2) > pd->cmd_list_real_length) {
    pd->cmd_list_real_length = MAX(pd->cmd_list_real_length * 2, 512);
    pd->cmd_list = g_realloc(pd->cmd_list, (pd->cmd_list_real_length) *
                                               sizeof(DmenuScriptEntry));
  }
  // Init.
  pd->cmd_list[pd->cmd_list_length].icon_fetch_uid = 0;
  pd->cmd_list[pd->cmd_list_length].icon_fetch_size = 0;
  pd->cmd_list[pd->cmd_list_length].icon_fetch_scale = 0;
  pd->cmd_list[pd->cmd_list_length].icon_fallback_index = 0;
  pd->cmd_list[pd->cmd_list_length].icon_name = NULL;
  pd->cmd_list[pd->cmd_list_length].display = NULL;
  pd->cmd_list[pd->cmd_list_length].meta = NULL;
  pd->cmd_list[pd->cmd_list_length].info = NULL;
  pd->cmd_list[pd->cmd_list_length].hotkey = NULL;
  pd->cmd_list[pd->cmd_list_length].details = NULL;
  pd->cmd_list[pd->cmd_list_length].preview = NULL;
  pd->cmd_list[pd->cmd_list_length].step = NULL;
  pd->cmd_list[pd->cmd_list_length].active = FALSE;
  pd->cmd_list[pd->cmd_list_length].urgent = FALSE;
  pd->cmd_list[pd->cmd_list_length].nonselectable = FALSE;
  pd->cmd_list[pd->cmd_list_length].disabled = FALSE;
  pd->cmd_list[pd->cmd_list_length].permanent = FALSE;
  pd->cmd_list[pd->cmd_list_length].selected = FALSE;
  char *end = data;
  while (end < data + len && *end != '\0') {
    end++;
  }
  if (end != data + len) {
    data_len = end - data;
    dmenuscript_parse_entry_extras(NULL, &(pd->cmd_list[pd->cmd_list_length]),
                                   end + 1, len - data_len);
  }
  char *utfstr = rofi_force_utf8(data, data_len);
  pd->cmd_list[pd->cmd_list_length].entry = utfstr;
  pd->cmd_list[pd->cmd_list_length + 1].entry = NULL;

  pd->cmd_list_length++;
}

/**
 * This method is called from a  GSource that responds to READ available event
 * on the file descriptor of the IPC pipe with the reading thread.
 * This method runs in the same thread as the UI and updates the dmenu mode
 * internal administratinos with new items.
 *
 * The data is copied not via the pipe, but via the Async Queue.
 * A maximal BLOCK_LINES_SIZE items are added with one block.
 */
static gboolean dmenu_async_read_proc(gint fd, GIOCondition condition,
                                      gpointer user_data) {
  DmenuModePrivateData *pd = (DmenuModePrivateData *)user_data;
  char command;
  // Only interrested in read events.
  if ((condition & G_IO_IN) != G_IO_IN) {
    return G_SOURCE_CONTINUE;
  }
  // Read the entry from the pipe that was used to signal this action.
  if (read(fd, &command, 1) == 1) {
    if (command == 'r') {
      Block *block = NULL;
      gboolean changed = FALSE;
      // Empty out the AsyncQueue (that is thread safe) from all blocks pushed
      // into it.
      while ((block = g_async_queue_try_pop(pd->async_queue)) != NULL) {
        // The reader goes on (a writer of the input never blocks or gets a
        // SIGPIPE), its rows go nowhere.
        if (pd->input_dropped) {
          dmenu_block_free(block);
          continue;
        }
        if (pd->cmd_list_real_length < (pd->cmd_list_length + block->length)) {
          pd->cmd_list_real_length = MAX(pd->cmd_list_real_length * 2, 4096);
          pd->cmd_list = g_realloc(pd->cmd_list, sizeof(DmenuScriptEntry) *
                                                     pd->cmd_list_real_length);
        }
        unsigned int from = pd->cmd_list_length;
        memcpy(&(pd->cmd_list[pd->cmd_list_length]), &(block->values[0]),
               sizeof(DmenuScriptEntry) * block->length);
        pd->cmd_list_length += block->length;
        dmenu_selected_preset(pd, from);
        g_free(block);
        changed = TRUE;
      }
      if (changed) {
        rofi_view_reload();
      }
    } else if (command == 'q') {
      if (pd->loading) {
        // Loading done: the overlay shows the checked rows, if any.
        dmenu_selected_overlay(pd, pd->view);
      }
    }
  }
  return G_SOURCE_CONTINUE;
}

static void read_input_sync(DmenuModePrivateData *pd, unsigned int pre_read) {
  ssize_t nread = 0;
  size_t len = 0;
  char *line = NULL;
  while (pre_read > 0 &&
         (nread = getdelim(&line, &len, pd->separator, pd->fd_file)) != -1) {
    if (line[nread - 1] == pd->separator) {
      nread--;
      line[nread] = '\0';
    }
    read_add(pd, line, nread);
    pre_read--;
  }
  free(line);
  dmenu_selected_preset(pd, 0);
  return;
}
static gpointer read_input_thread(gpointer userdata) {
  DmenuModePrivateData *pd = (DmenuModePrivateData *)userdata;
  ssize_t nread = 0;
  ssize_t len = 0;
  char *line = NULL;
  Block *block = NULL;

  GTimer *tim = g_timer_new();
  int fd = pd->fd;
  while (1) {
    // Wait for input from the input or from the main thread.
    fd_set rfds;
    // We wait for 0.25 seconds, before we flush what we have.
    struct timeval tv = {.tv_sec = 0, .tv_usec = 250000};

    FD_ZERO(&rfds);
    FD_SET(fd, &rfds);
    FD_SET(pd->pipefd[0], &rfds);

    int retval = select(MAX(fd, pd->pipefd[0]) + 1, &rfds, NULL, NULL, &tv);
    if (retval == -1) {
      g_warning("select failed, giving up.");
      break;
    } else if (retval) {
      // We get input from the UI thread, this is always an abort.
      if (FD_ISSET(pd->pipefd[0], &rfds)) {
        break;
      }
      //  Input data is available.
      if (FD_ISSET(fd, &rfds)) {
        ssize_t readbytes = 0;
        if ((nread + 1024) > len) {
          line = g_realloc(line, (len + 2048));
          len = len + 2048;
        }
        readbytes = read(fd, &line[nread], 1023);
        if (readbytes > 0) {
          nread += readbytes;
          line[nread] = '\0';
          ssize_t i = 0;
          while (i < nread) {
            if (line[i] == pd->separator) {
              line[i] = '\0';
              read_add_block(pd, &block, line, i);
              memmove(&line[0], &line[i + 1], nread - (i + 1));
              nread -= (i + 1);
              i = 0;
              if (block) {
                double elapsed = g_timer_elapsed(tim, NULL);
                if (elapsed >= 0.1 || block->length == BLOCK_LINES_SIZE) {
                  g_timer_start(tim);
                  g_async_queue_push(pd->async_queue, block);
                  block = NULL;
                  rofi_pipe_signal(pd->pipefd2[1], 'r');
                }
              }
            } else {
              i++;
            }
          }
        } else {
          // remainder in buffer, then quit.
          if (nread > 0) {
            line[nread] = '\0';
            read_add_block(pd, &block, line, nread);
          }
          if (block) {
            g_timer_start(tim);
            g_async_queue_push(pd->async_queue, block);
            block = NULL;
            rofi_pipe_signal(pd->pipefd2[1], 'r');
          }
          break;
        }
      }
    } else {
      // Timeout, pushout remainder data.
      if (nread > 0) {
        line[nread] = '\0';
        read_add_block(pd, &block, line, nread);
        nread = 0;
      }
      if (block) {
        g_timer_start(tim);
        g_async_queue_push(pd->async_queue, block);
        block = NULL;
        rofi_pipe_signal(pd->pipefd2[1], 'r');
      }
    }
  }
  g_timer_destroy(tim);
  free(line);
  rofi_pipe_signal(pd->pipefd2[1], 'q');
  return NULL;
}

static void dmenu_set_breadcrumb(DmenuModePrivateData *pd, const char *path);

static unsigned int dmenu_mode_get_num_entries(const Mode *sw) {
  const DmenuModePrivateData *rmpd =
      (const DmenuModePrivateData *)mode_get_private_data(sw);
  unsigned int retv = rmpd->cmd_list_length;
  return retv;
}

static gchar *dmenu_format_output_string(const DmenuModePrivateData *pd,
                                         const char *input,
                                         const unsigned int index,
                                         gboolean multi_select) {
  if (pd->columns == NULL) {
    if (multi_select) {
      if (index < pd->num_selected_list &&
          bitget(pd->selected_list, index) == TRUE) {
        return g_strdup_printf("%s%s", pd->ballot_selected, input);
      } else {
        return g_strdup_printf("%s%s", pd->ballot_unselected, input);
      }
    }
    return g_strdup(input);
  }
  char *retv = NULL;
  char **splitted =
      g_regex_split_simple(pd->column_separator, input, G_REGEX_CASELESS, 00);
  uint32_t ns = 0;
  for (; splitted && splitted[ns]; ns++) {
    ;
  }
  GString *str_retv = g_string_new("");

  if (multi_select) {
    if (index < pd->num_selected_list &&
        bitget(pd->selected_list, index) == TRUE) {
      g_string_append(str_retv, pd->ballot_selected);
    } else {
      g_string_append(str_retv, pd->ballot_unselected);
    }
  }
  for (uint32_t i = 0; pd->columns && pd->columns[i]; i++) {
    unsigned int col_index =
        (unsigned int)g_ascii_strtoull(pd->columns[i], NULL, 10);
    if (col_index <= ns && col_index > 0) {
      if (i == 0) {
        g_string_append(str_retv, splitted[col_index - 1]);
      } else {
        g_string_append_c(str_retv, '\t');
        g_string_append(str_retv, splitted[col_index - 1]);
      }
    }
  }
  g_strfreev(splitted);
  retv = str_retv->str;
  g_string_free(str_retv, FALSE);
  return retv;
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

static char *dmenu_get_completion_data(const Mode *data, unsigned int index) {
  Mode *sw = (Mode *)data;
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);
  DmenuScriptEntry *retv = (DmenuScriptEntry *)pd->cmd_list;
  if (retv[index].display) {
    return dmenu_format_output_string(pd, retv[index].display, index, FALSE);
  } else {
    return dmenu_format_output_string(pd, retv[index].entry, index, FALSE);
  }
}

static char *get_display_data(const Mode *data, unsigned int index, int *state,
                              G_GNUC_UNUSED GList **list, int get_entry) {
  Mode *sw = (Mode *)data;
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);
  DmenuScriptEntry *retv = (DmenuScriptEntry *)pd->cmd_list;
  for (unsigned int i = 0; i < pd->num_active_list; i++) {
    unsigned int start =
        get_index(pd->cmd_list_length, pd->active_list[i].start);
    unsigned int stop = get_index(pd->cmd_list_length, pd->active_list[i].stop);
    if (index >= start && index <= stop) {
      *state |= ACTIVE;
    }
  }
  for (unsigned int i = 0; i < pd->num_urgent_list; i++) {
    unsigned int start =
        get_index(pd->cmd_list_length, pd->urgent_list[i].start);
    unsigned int stop = get_index(pd->cmd_list_length, pd->urgent_list[i].stop);
    if (index >= start && index <= stop) {
      *state |= URGENT;
    }
  }
  if (index < pd->num_selected_list &&
      bitget(pd->selected_list, index) == TRUE) {
    *state |= SELECTED;
  }
  if (pd->do_markup) {
    *state |= MARKUP;
  }
  if (pd->cmd_list[index].urgent) {
    *state |= URGENT;
  }
  if (pd->cmd_list[index].active) {
    *state |= ACTIVE;
  }
  if (pd->cmd_list[index].disabled) {
    *state |= DISABLED;
  }
  char *my_retv = NULL;
  if (retv[index].display) {
    my_retv = (get_entry ? dmenu_format_output_string(pd, retv[index].display,
                                                      index, pd->multi_select)
                         : NULL);
  } else {
    my_retv = (get_entry ? dmenu_format_output_string(pd, retv[index].entry,
                                                      index, pd->multi_select)
                         : NULL);
  }
  return my_retv;
}

static void dmenu_mode_free(Mode *sw) {
  if (mode_get_private_data(sw) == NULL) {
    return;
  }
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);
  if (pd != NULL) {

    for (size_t i = 0; i < pd->cmd_list_length; i++) {
      dmenu_entry_clear(&(pd->cmd_list[i]));
    }
    g_free(pd->cmd_list);
    g_free(pd->owned_message);
    g_free(pd->owned_prompt);
    g_free(pd->urgent_list);
    g_free(pd->active_list);
    g_free(pd->selected_list);
    dmenu_history_free(pd->history);

    g_free(pd);
    mode_set_private_data(sw, NULL);
  }
}

#include "mode-private.h"
/** dmenu Mode object. */
Mode dmenu_mode = {.name = "dmenu",
                   .cfg_name_key = "display-combi",
                   ._init = dmenu_mode_init,
                   ._get_num_entries = dmenu_mode_get_num_entries,
                   ._result = NULL,
                   ._destroy = dmenu_mode_free,
                   ._token_match = dmenu_token_match,
                   ._get_display_value = get_display_data,
                   ._get_icon = dmenu_get_icon,
                   ._get_completion = dmenu_get_completion_data,
                   ._preprocess_input = NULL,
                   ._get_message = dmenu_get_message,
                   .private_data = NULL,
                   .free = NULL,
                   .display_name = "dmenu",
                   .type = MODE_TYPE_DMENU};

static int dmenu_mode_init(Mode *sw) {
  if (mode_get_private_data(sw) != NULL) {
    return TRUE;
  }
  mode_set_private_data(sw, g_malloc0(sizeof(DmenuModePrivateData)));
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);

  pd->async = TRUE;
  pd->multi_select = FALSE;

  // For now these only work in sync mode.
  if (find_arg("-sync") >= 0 || find_arg("-dump") >= 0 ||
      find_arg("-select") >= 0 || find_arg("-no-custom") >= 0 ||
      find_arg("-only-match") >= 0 || config.auto_select ||
      find_arg("-selected-row") >= 0) {
    pd->async = FALSE;
  }
  if (find_arg("-multi-select") >= 0) {
    pd->multi_select = TRUE;
  }

  pd->separator = '\n';
  pd->selected_line = UINT32_MAX;

  find_arg_str("-mesg", &(pd->message));

  pd->persist = find_arg("-persist") >= 0;
  char *events = NULL;
  if (find_arg_str("-persist-events", &events) && events != NULL) {
    char **names = g_strsplit(events, ",", 0);
    for (char **name = names; *name != NULL; name++) {
      if (g_strcmp0(g_strstrip(*name), "select") == 0) {
        pd->events_select = TRUE;
      } else if (g_strcmp0(*name, "input") == 0) {
        pd->events_input = TRUE;
      } else {
        g_warning("Unknown -persist-events event: '%s'", *name);
      }
    }
    g_strfreev(names);
  }
  char *history = NULL;
  if (find_arg_str("-history", &history) && !config.disable_history) {
    if (dmenu_history_name_valid(history)) {
      char *name = g_strdup_printf("rofi-dmenu-history-%s", history);
      char *path = g_build_filename(cache_dir, name, NULL);
      pd->history =
          dmenu_history_open(path, g_get_real_time() / G_USEC_PER_SEC);
      g_free(path);
      g_free(name);
    } else {
      g_warning("Invalid -history name '%s': use letters, digits, '.', '_' "
                "and '-'.",
                history);
    }
  }
  pd->breadcrumb_delim = "/";
  find_arg_str("-breadcrumb-delim", &(pd->breadcrumb_delim));
  if (pd->breadcrumb_delim == NULL || *pd->breadcrumb_delim == '\0') {
    pd->breadcrumb_delim = "/";
  }
  char *breadcrumb = NULL;
  if (find_arg_str("-breadcrumb", &breadcrumb)) {
    dmenu_set_breadcrumb(pd, breadcrumb);
  }
  find_arg_str("-preview-cmd", &(pd->preview_cmd));
  pd->preview_delay = 100;
  find_arg_uint("-preview-delay", &(pd->preview_delay));
  pd->preview_markup = (find_arg("-preview-markup") >= 0);
  char *hotkeys = NULL;
  if (find_arg_str("-hotkeys-when-empty", &hotkeys)) {
    pd->hotkeys =
        dmenuscript_parse_hotkeys_mode(hotkeys, &(pd->hotkeys_accept));
  }

  // Input data separator.
  find_arg_char("-sep", &(pd->separator));

  find_arg_uint("-selected-row", &(pd->selected_line));
  // By default we print the unescaped line back.
  pd->format = "s";

  // Allow user to override the output format.
  find_arg_str("-format", &(pd->format));
  // Urgent.
  char *str = NULL;
  find_arg_str("-u", &str);
  if (str != NULL) {
    parse_ranges(str, &(pd->urgent_list), &(pd->num_urgent_list));
  }
  // Active
  str = NULL;
  find_arg_str("-a", &str);
  if (str != NULL) {
    parse_ranges(str, &(pd->active_list), &(pd->num_active_list));
  }

  // DMENU COMPATIBILITY
  unsigned int lines = DEFAULT_MENU_LINES;
  find_arg_uint("-l", &(lines));
  if (lines != DEFAULT_MENU_LINES) {
    Property *p = rofi_theme_property_create(P_INTEGER);
    p->name = g_strdup("lines");
    p->value.i = lines;
    ThemeWidget *wid = rofi_theme_find_or_create_name(rofi_theme, "listview");
    GHashTable *table =
        g_hash_table_new_full(g_str_hash, g_str_equal, NULL,
                              (GDestroyNotify)rofi_theme_property_free);

    g_hash_table_replace(table, p->name, p);
    rofi_theme_widget_add_properties(wid, table);
    g_hash_table_destroy(table);
  }

  str = NULL;
  find_arg_str("-window-title", &str);
  if (str) {
    dmenu_mode.display_name = str;
  }

  /**
   * Dmenu compatibility.
   * `-b` put on bottom.
   */
  if (find_arg("-b") >= 0) {
    config.location = 6;
  }
  /* -i case insensitive */
  config.case_sensitive = TRUE;
  if (find_arg("-i") >= 0) {
    config.case_sensitive = FALSE;
  }
  if (pd->async) {
    pd->fd = STDIN_FILENO;
    if (find_arg_str("-input", &str)) {
      char *estr = rofi_expand_path(str);
      pd->fd = open(str, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
      if (pd->fd == -1) {
        char *msg = g_markup_printf_escaped(
            "Failed to open file: <b>%s</b>:\n\t<i>%s</i>", estr,
            g_strerror(errno));
        rofi_view_error_dialog(msg, TRUE);
        g_free(msg);
        g_free(estr);
        return TRUE;
      }
      g_free(estr);
    }

    if (pipe(pd->pipefd) == -1) {
      g_error("Failed to create pipe");
    }
    if (pipe(pd->pipefd2) == -1) {
      g_error("Failed to create pipe");
    }
    pd->wake_source =
        g_unix_fd_add(pd->pipefd2[0], G_IO_IN, dmenu_async_read_proc, pd);
    // Create the message passing queue to the UI thread.
    pd->async_queue = g_async_queue_new();
    pd->reading_thread =
        g_thread_new("dmenu-read", (GThreadFunc)read_input_thread, pd);
    pd->loading = TRUE;
  } else {
    pd->fd_file = stdin;
    str = NULL;
    if (find_arg_str("-input", &str)) {
      char *estr = rofi_expand_path(str);
      pd->fd_file = fopen(str, "r");
      if (pd->fd_file == NULL) {
        char *msg = g_markup_printf_escaped(
            "Failed to open file: <b>%s</b>:\n\t<i>%s</i>", estr,
            g_strerror(errno));
        rofi_view_error_dialog(msg, TRUE);
        g_free(msg);
        g_free(estr);
        return TRUE;
      }
      g_free(estr);
    }

    read_input_sync(pd, -1);
  }
  gchar *columns = NULL;
  if (find_arg_str("-display-columns", &columns)) {
    pd->columns = g_strsplit(columns, ",", 0);
    pd->column_separator = "\t";
    find_arg_str("-display-column-separator", &pd->column_separator);
  }
  return TRUE;
}

static int dmenu_token_match(const Mode *sw, rofi_int_matcher **tokens,
                             unsigned int index) {
  DmenuModePrivateData *rmpd =
      (DmenuModePrivateData *)mode_get_private_data(sw);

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
    //        int retv = helper_token_match ( tokens, esc );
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
static char *dmenu_get_message(const Mode *sw) {
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);
  if (pd->message) {
    return g_strdup(pd->message);
  }
  return NULL;
}
static cairo_surface_t *dmenu_get_icon(const Mode *sw,
                                       unsigned int selected_line,
                                       unsigned int height) {
  DmenuModePrivateData *pd = (DmenuModePrivateData *)mode_get_private_data(sw);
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

static void dmenu_finish(DmenuModePrivateData *pd, RofiViewState *state,
                         int retv) {
  rofi_view_set_selection_changed_callback(NULL, NULL);
  rofi_view_set_input_changed_callback(NULL, NULL);
  rofi_view_set_multi_select_handler(NULL, NULL);
  rofi_view_set_hotkeys(&dmenu_mode, NULL);
  rofi_view_set_keys_when_empty(FALSE);
  rofi_view_set_details_source(&dmenu_mode, NULL, NULL);
  rofi_view_set_preview_source(&dmenu_mode, NULL, NULL);
  rofi_view_set_step_source(&dmenu_mode, NULL, NULL);
  rofi_view_set_preview_command(&dmenu_mode, NULL);
  rofi_view_set_rank_source(&dmenu_mode, NULL, NULL);
  rofi_view_set_breadcrumb(&dmenu_mode, NULL);
  dmenu_control_stop(pd->control);
  pd->control = NULL;
  dmenu_stdout_unwatch(pd);

  if (pd->reading_thread) {
    // Stop listinig to new messages from reading thread.
    if (pd->wake_source > 0) {
      g_source_remove(pd->wake_source);
    }
    // signal stop.
    rofi_pipe_signal(pd->pipefd[1], 'q');
    g_thread_join(pd->reading_thread);
    pd->reading_thread = NULL;
    /* empty the queue, remove idle callbacks if still pending. */
    g_async_queue_lock(pd->async_queue);
    Block *block = NULL;
    while ((block = g_async_queue_try_pop_unlocked(pd->async_queue)) != NULL) {
      dmenu_block_free(block);
    }
    g_async_queue_unlock(pd->async_queue);
    g_async_queue_unref(pd->async_queue);
    pd->async_queue = NULL;
    close(pd->pipefd[0]);
    close(pd->pipefd[1]);
  }
  if (pd->fd_file != NULL) {
    if (pd->fd_file != stdin) {
      fclose(pd->fd_file);
    }
  }
  if (retv == FALSE) {
    rofi_set_return_code(EXIT_FAILURE);
  } else if (retv >= 10) {
    rofi_set_return_code(retv);
  } else {
    rofi_set_return_code(EXIT_SUCCESS);
  }
  // Not always the active view: a failed hook's error dialog can be.
  pd->view = NULL;
  rofi_view_remove_active(state);
  rofi_view_free(state);
  mode_destroy(&dmenu_mode);
}

/** Close the menu as cancelled, and any error dialog with it. */
static void dmenu_close(DmenuModePrivateData *pd) {
  if (pd->view == NULL) {
    return;
  }
  RofiViewState *state = pd->view;
  rofi_view_free_others(state);
  pd->closing = TRUE;
  // Closes the menu, also while filtering.
  rofi_view_set_keys_when_empty(FALSE);
  rofi_view_trigger_action(state, SCOPE_GLOBAL, CANCEL);
  rofi_view_maybe_update(state);
}

/** Close the menu as cancelled (exit 1), from the main loop. */
static gboolean dmenu_reader_gone_idle(gpointer data) {
  DmenuModePrivateData *pd = data;
  pd->reader_gone = 0;
  dmenu_close(pd);
  return G_SOURCE_REMOVE;
}

/** Stdout's reader is gone (a failed write or a hang-up): nobody hears the
 * menu any more, so close it, once. */
static void dmenu_reader_gone(DmenuModePrivateData *pd) {
  if (pd->reader_gone != 0) {
    return;
  }
  g_debug("Stdout's reader is gone: closing the menu.");
  pd->reader_gone = g_idle_add(dmenu_reader_gone_idle, pd);
}

/** -persist: stdout's reader hung up (POLLERR/POLLHUP on fd 1). */
static gboolean dmenu_stdout_hangup(G_GNUC_UNUSED gint fd,
                                    G_GNUC_UNUSED GIOCondition condition,
                                    gpointer data) {
  DmenuModePrivateData *pd = data;
  pd->stdout_watch = 0;
  dmenu_reader_gone(pd);
  return G_SOURCE_REMOVE;
}

/** Stop the stdout watch, a pending close and a pending input event. */
static void dmenu_stdout_unwatch(DmenuModePrivateData *pd) {
  if (pd->stdout_watch != 0) {
    g_source_remove(pd->stdout_watch);
    pd->stdout_watch = 0;
  }
  if (pd->input_timer != 0) {
    g_source_remove(pd->input_timer);
    pd->input_timer = 0;
  }
  g_free(pd->input_pending);
  pd->input_pending = NULL;
  g_free(pd->input_written);
  pd->input_written = NULL;
  if (pd->reader_gone != 0) {
    g_source_remove(pd->reader_gone);
    pd->reader_gone = 0;
  }
}

/** Write one event line: the event, a tab and the -format output, where a
 * newline (a row of another -sep) is written as a space: it would end the
 * event and forge another. */
static void dmenu_print_event(const DmenuModePrivateData *pd, const char *event,
                              const char *entry, unsigned int line,
                              const char *input) {
  char *str = rofi_format_line(pd->format, entry, line, input);
  g_strdelimit(str, "\n\r", ' ');
  fprintf(stdout, "%s\t%s\n", event, str);
  g_free(str);
}

/**
 * Print the result lines. With an event (-persist), each line starts with
 * the event name and a tab, and stdout is flushed so the reader sees it now.
 * With -multi-select an `accepted` line with their number ends the lines of
 * an accept (or custom input).
 */
static void dmenu_print_results(DmenuModePrivateData *pd, const char *input,
                                const char *event) {
  DmenuScriptEntry *cmd_list = pd->cmd_list;
  unsigned int seen = 0;
  for (unsigned int st = 0; st < pd->num_selected_list; st++) {
    if (bitget(pd->selected_list, st)) {
      seen++;
      if (event != NULL) {
        dmenu_print_event(pd, event, cmd_list[st].entry, st, input);
      } else {
        rofi_output_formatted_line(pd->format, cmd_list[st].entry, st, input);
      }
    }
  }
  if (seen == 0) {
    const char *cmd = input;
    if (pd->selected_line != UINT32_MAX) {
      cmd = cmd_list[pd->selected_line].entry;
    }
    if (cmd == NULL && event != NULL && g_str_has_prefix(event, "kb-custom-")) {
      // A key or button in a menu with no rows and no entry widget.
      cmd = "";
    }
    if (cmd) {
      seen++;
      if (event != NULL) {
        dmenu_print_event(pd, event, cmd, pd->selected_line, input);
      } else {
        rofi_output_formatted_line(pd->format, cmd, pd->selected_line, input);
      }
    }
  }
  if (event != NULL && pd->multi_select && seen > 0 &&
      (g_strcmp0(event, "accept") == 0 || g_strcmp0(event, "custom") == 0)) {
    fprintf(stdout, "accepted\t%u\n", seen);
  }
  if (event != NULL && (fflush(stdout) != 0 || ferror(stdout))) {
    dmenu_reader_gone(pd);
  }
}

/**
 * The -persist event name for a menu result: accept, custom (input that
 * matched no row) or kb-custom-N.
 */
static void dmenu_event_name(MenuReturn mretv, char *buf, size_t size) {
  if ((mretv & MENU_CUSTOM_COMMAND) && rofi_get_clicked_is_step()) {
    g_strlcpy(buf, "step", size);
  } else if (mretv & MENU_CUSTOM_COMMAND) {
    g_snprintf(buf, size, "kb-custom-%u", (mretv & MENU_LOWER_MASK) + 1);
  } else if (mretv & MENU_CUSTOM_INPUT) {
    g_strlcpy(buf, "custom", size);
  } else {
    g_strlcpy(buf, "accept", size);
  }
}

/** Row hotkeys (-hotkeys-when-empty): the row bound to key. */
static int dmenu_hotkey_find(const char *key, void *data) {
  DmenuModePrivateData *pd = data;
  return dmenuscript_find_hotkey(pd->cmd_list, pd->cmd_list_length, key);
}

/** Row hotkeys: the key bound to a row, for element-hotkey. */
static const char *dmenu_hotkey_key_of(unsigned int line, void *data) {
  DmenuModePrivateData *pd = data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].hotkey : NULL;
}

/** Show path, split on -breadcrumb-delim, in the breadcrumb widget. */
static void dmenu_set_breadcrumb(DmenuModePrivateData *pd, const char *path) {
  char **crumbs =
      (path && *path) ? g_strsplit(path, pd->breadcrumb_delim, -1) : NULL;
  rofi_view_set_breadcrumb(&dmenu_mode, (const char *const *)crumbs);
  g_strfreev(crumbs);
}

/** The details row option, for the details widget. */
static const char *dmenu_details_of(unsigned int line, void *data) {
  DmenuModePrivateData *pd = data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].details : NULL;
}

/** A row's history key: its info, else its text. */
static const char *dmenu_history_key(DmenuModePrivateData *pd,
                                     unsigned int line) {
  const DmenuScriptEntry *e = &(pd->cmd_list[line]);
  return (e->info != NULL && e->info[0] != '\0') ? e->info : e->entry;
}

/** -history: a row's rank, its score from past picks. */
static double dmenu_rank_of(unsigned int line, void *data) {
  DmenuModePrivateData *pd = data;
  if (line >= pd->cmd_list_length || pd->cmd_list[line].entry == NULL) {
    return 0.0;
  }
  return dmenu_history_score(pd->history, dmenu_history_key(pd, line));
}

/** -history: record the rows accepted (the multi-select marks, else the
 * highlighted row). */
static void dmenu_history_pick(DmenuModePrivateData *pd) {
  if (pd->history == NULL) {
    return;
  }
  GPtrArray *keys = g_ptr_array_new();
  for (unsigned int st = 0;
       st < pd->num_selected_list && st < pd->cmd_list_length; st++) {
    if (bitget(pd->selected_list, st)) {
      g_ptr_array_add(keys, (gpointer)dmenu_history_key(pd, st));
    }
  }
  if (keys->len == 0 && pd->selected_line < pd->cmd_list_length &&
      pd->cmd_list[pd->selected_line].entry != NULL) {
    g_ptr_array_add(keys, (gpointer)dmenu_history_key(pd, pd->selected_line));
  }
  if (keys->len > 0) {
    g_ptr_array_add(keys, NULL);
    dmenu_history_record(pd->history, (const char *const *)keys->pdata,
                         g_get_real_time() / G_USEC_PER_SEC,
                         config.max_history_size);
  }
  g_ptr_array_free(keys, TRUE);
}

/** The preview row option, for the preview widget. */
static const char *dmenu_preview_of(unsigned int line, void *data) {
  DmenuModePrivateData *pd = data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].preview : NULL;
}

/** -preview-cmd filled in for a row. */
static char *dmenu_preview_command_of(unsigned int line, const char *filter,
                                      void *data) {
  DmenuModePrivateData *pd = data;
  return dmenuscript_preview_command(pd->preview_cmd, pd->cmd_list,
                                     pd->cmd_list_length, line, filter);
}

/** The step row option: Left/Right step the row. */
static const char *dmenu_step_of(unsigned int line, void *data) {
  DmenuModePrivateData *pd = data;
  return (line < pd->cmd_list_length) ? pd->cmd_list[line].step : NULL;
}

/** -persist-events select: report the highlighted row. */
static void dmenu_selection_changed(RofiViewState *state, unsigned int line,
                                    void *data) {
  DmenuModePrivateData *pd = data;
  if (pd->rows_replacing || line >= pd->cmd_list_length ||
      pd->cmd_list[line].entry == NULL) {
    return;
  }
  dmenu_print_event(pd, "select", pd->cmd_list[line].entry, line,
                    rofi_view_get_user_input(state));
  if (fflush(stdout) != 0 || ferror(stdout)) {
    dmenu_reader_gone(pd);
  }
}

/** How long typing has to pause before -persist-events input writes. */
#define DMENU_INPUT_EVENT_DELAY_MS 50

/** -persist-events input: write the typed text, unless it was the last. */
static gboolean dmenu_input_event_write(gpointer data) {
  DmenuModePrivateData *pd = data;
  pd->input_timer = 0;
  if (pd->input_pending == NULL ||
      g_strcmp0(pd->input_pending, pd->input_written) == 0) {
    return G_SOURCE_REMOVE;
  }
  g_free(pd->input_written);
  pd->input_written = g_steal_pointer(&(pd->input_pending));
  // One event per line: a pasted newline would end it.
  fputs("input\t", stdout);
  for (const char *c = pd->input_written; *c != '\0'; c++) {
    fputc((*c == '\n' || *c == '\r') ? ' ' : *c, stdout);
  }
  fputc('\n', stdout);
  if (fflush(stdout) != 0 || ferror(stdout)) {
    dmenu_reader_gone(pd);
  }
  return G_SOURCE_REMOVE;
}

/** -persist-events input: the typed text changed; write it once typing
 * pauses. */
static void dmenu_input_changed(G_GNUC_UNUSED RofiViewState *state,
                                const char *input, void *data) {
  DmenuModePrivateData *pd = data;
  g_free(pd->input_pending);
  pd->input_pending = g_strdup(input);
  if (pd->input_timer != 0) {
    g_source_remove(pd->input_timer);
  }
  pd->input_timer =
      g_timeout_add(DMENU_INPUT_EVENT_DELAY_MS, dmenu_input_event_write, pd);
}

/** Replace all rows with the rows of a control command. */
static void dmenu_replace_rows(DmenuModePrivateData *pd, GPtrArray *rows) {
  for (size_t i = 0; i < pd->cmd_list_length; i++) {
    dmenu_entry_clear(&(pd->cmd_list[i]));
  }
  pd->cmd_list_length = 0;
  // Keep the list NULL terminated (cmd_list is NULL only while unallocated).
  if (pd->cmd_list_real_length > 0) {
    pd->cmd_list[0].entry = NULL;
  }
  for (guint i = 0; i < rows->len; i++) {
    gsize len = 0;
    const char *data = g_bytes_get_data(g_ptr_array_index(rows, i), &len);
    char *copy = g_malloc(len + 1);
    memcpy(copy, data, len);
    copy[len] = '\0';
    read_add(pd, copy, len);
    g_free(copy);
  }
  // Multi-select marks refer to the old rows; the new rows may check some.
  g_free(pd->selected_list);
  pd->selected_list = NULL;
  pd->num_selected_list = 0;
  pd->selected_count = 0;
  dmenu_selected_preset(pd, 0);
  dmenu_selected_overlay(pd, pd->view);
}

/** What tells a row from another: its info when it has one, else its text. */
static char *dmenu_row_id(const DmenuScriptEntry *e) {
  gboolean by_info = e->info != NULL && *e->info != '\0';
  const char *id = by_info ? e->info : e->entry;
  return g_strconcat(by_info ? "i" : "t", id != NULL ? id : "", NULL);
}

/** The ids of the rows (dmenu_row_id()), to free with g_hash_table_unref(). */
static GHashTable *dmenu_row_ids(const DmenuModePrivateData *pd) {
  GHashTable *ids =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  for (unsigned int i = 0; i < pd->cmd_list_length; i++) {
    g_hash_table_add(ids, dmenu_row_id(&(pd->cmd_list[i])));
  }
  return ids;
}

/** Whether none of the rows was there before: they are another menu's. */
static gboolean dmenu_rows_all_new(const DmenuModePrivateData *pd,
                                   GHashTable *old_ids) {
  for (unsigned int i = 0; i < pd->cmd_list_length; i++) {
    char *id = dmenu_row_id(&(pd->cmd_list[i]));
    gboolean known = g_hash_table_contains(old_ids, id);
    g_free(id);
    if (known) {
      return FALSE;
    }
  }
  return TRUE;
}

/** The new row for a highlight that was on a row with this text and info:
 * the shown row with the same info, else with the same text (the one at
 * the old position first), else the old position. */
static unsigned int dmenu_rows_follow(DmenuModePrivateData *pd,
                                      RofiViewState *state, unsigned int old,
                                      const char *entry, const char *info) {
  unsigned int n = pd->cmd_list_length;
  unsigned int pos = (old == UINT32_MAX) ? 0 : MIN(old, n - 1);
  for (int pass = 0; pass < 2; pass++) {
    const char *key = pass == 0 ? info : entry;
    if (key == NULL || *key == '\0') {
      continue;
    }
    for (unsigned int k = 0; k <= n; k++) {
      // k == 0 tries the old position, then every row in order.
      unsigned int i = (k == 0) ? pos : k - 1;
      const char *value =
          pass == 0 ? pd->cmd_list[i].info : pd->cmd_list[i].entry;
      if (g_strcmp0(value, key) == 0 && rofi_view_line_is_shown(state, i)) {
        return i;
      }
    }
  }
  return pos;
}

/** The new row for one that flashes while the rows are replaced: the row
 * with the same info, or for a row without info the one with the same text,
 * else (a changed label) the old position in as many rows. UINT32_MAX when
 * it is gone: the new rows are another menu. */
static unsigned int dmenu_rows_flash(DmenuModePrivateData *pd, unsigned int old,
                                     unsigned int old_length, const char *entry,
                                     const char *info) {
  gboolean by_info = info != NULL && *info != '\0';
  for (unsigned int k = 0; k <= pd->cmd_list_length; k++) {
    // k == 0 tries the old position, then every row in order.
    unsigned int i = (k == 0) ? old : k - 1;
    if (i < pd->cmd_list_length &&
        g_strcmp0(by_info ? pd->cmd_list[i].info : pd->cmd_list[i].entry,
                  by_info ? info : entry) == 0) {
      return i;
    }
  }
  return (!by_info && pd->cmd_list_length == old_length) ? old : UINT32_MAX;
}

/** Replace the rows from a control `rows`, keeping the highlight on the
 * same row (see dmenu_rows_follow()), or starting at the first row when the
 * rows are another menu's (see dmenu_rows_all_new()), and writing a `select`
 * event when the highlighted row is another one or changed. */
static void dmenu_control_rows(DmenuModePrivateData *pd, RofiViewState *state,
                               GPtrArray *rows) {
  unsigned int old = rofi_view_get_highlighted_line(state);
  if (old == UINT32_MAX) {
    old = rofi_view_get_selected_line(state);
  }
  char *entry = NULL, *info = NULL;
  if (old < pd->cmd_list_length) {
    entry = g_strdup(pd->cmd_list[old].entry);
    info = g_strdup(pd->cmd_list[old].info);
  }
  unsigned int old_length = pd->cmd_list_length;
  unsigned int flash = rofi_view_get_flash_line(state);
  char *flash_entry = NULL, *flash_info = NULL;
  if (flash < old_length) {
    flash_entry = g_strdup(pd->cmd_list[flash].entry);
    flash_info = g_strdup(pd->cmd_list[flash].info);
  }
  pd->input_dropped = TRUE;
  GHashTable *old_ids = dmenu_row_ids(pd);
  dmenu_replace_rows(pd, rows);
  gboolean restart = dmenu_rows_all_new(pd, old_ids);
  g_hash_table_unref(old_ids);
  if (flash < old_length) {
    rofi_view_flash_moved(state, dmenu_rows_flash(pd, flash, old_length,
                                                  flash_entry, flash_info));
  }
  g_free(flash_entry);
  g_free(flash_info);
  pd->rows_replacing = TRUE;
  if (restart) {
    rofi_view_restart_list(state);
  }
  rofi_view_reload_now(state);
  if (restart && pd->cmd_list_length > 0) {
    // The first row the filter shows, or row 0 once it shows that.
    unsigned int first = rofi_view_get_highlighted_line(state);
    pd->selected_line = first == UINT32_MAX ? 0 : first;
    rofi_view_set_selected_line(state, pd->selected_line);
  } else if (pd->cmd_list_length > 0) {
    pd->selected_line = dmenu_rows_follow(pd, state, old, entry, info);
    rofi_view_set_selected_line(state, pd->selected_line);
  } else {
    pd->selected_line = UINT32_MAX;
  }
  pd->rows_replacing = FALSE;
  unsigned int now = rofi_view_get_highlighted_line(state);
  if (pd->events_select && now < pd->cmd_list_length &&
      (now != old || g_strcmp0(entry, pd->cmd_list[now].entry) != 0 ||
       g_strcmp0(info, pd->cmd_list[now].info) != 0)) {
    dmenu_selection_changed(state, now, pd);
  }
  g_free(entry);
  g_free(info);
}

/** Turn -multi-select on or off on the open menu; off unchecks the rows. */
static void dmenu_set_multi_select(DmenuModePrivateData *pd,
                                   RofiViewState *state, gboolean on) {
  if (pd->multi_select == on) {
    return;
  }
  pd->multi_select = on;
  if (on) {
    rofi_view_set_multi_select_handler(dmenu_multi_select, pd);
    dmenu_selected_preset(pd, 0);
  } else {
    rofi_view_set_multi_select_handler(NULL, NULL);
    g_free(pd->selected_list);
    pd->selected_list = NULL;
    pd->num_selected_list = 0;
    pd->selected_count = 0;
  }
  dmenu_selected_overlay(pd, state);
  // The rows gain or lose their mark.
  rofi_view_reload();
}

/** Run a command from the control socket. */
static void dmenu_control_handle(DmenuControlCommand *cmd, gpointer data) {
  DmenuModePrivateData *pd = data;
  RofiViewState *state = pd->view;
  if (state == NULL) {
    return;
  }
  switch (cmd->type) {
  case DMENU_CONTROL_MESSAGE:
    g_free(pd->owned_message);
    pd->owned_message = NULL;
    if (cmd->text != NULL && cmd->text[0] != '\0') {
      pd->owned_message = g_steal_pointer(&(cmd->text));
    }
    pd->message = pd->owned_message;
    rofi_view_reload();
    break;
  case DMENU_CONTROL_PROMPT:
    g_free(pd->owned_prompt);
    pd->owned_prompt = g_steal_pointer(&(cmd->text));
    dmenu_mode.display_name = pd->owned_prompt;
    rofi_view_switch_mode(state, &dmenu_mode);
    rofi_view_queue_redraw();
    break;
  case DMENU_CONTROL_ROWS:
    dmenu_control_rows(pd, state, cmd->rows);
    break;
  case DMENU_CONTROL_SELECT:
    if (cmd->index >= pd->cmd_list_length) {
      g_warning("Control socket: select %u: there are %u rows.", cmd->index,
                pd->cmd_list_length);
      break;
    }
    pd->selected_line = cmd->index;
    rofi_view_set_selected_line(state, cmd->index);
    rofi_view_queue_redraw();
    break;
  case DMENU_CONTROL_FLASH:
    if (cmd->index >= pd->cmd_list_length) {
      g_warning("Control socket: flash %u: there are %u rows.", cmd->index,
                pd->cmd_list_length);
      break;
    }
    rofi_view_flash_line(state, cmd->index);
    break;
  case DMENU_CONTROL_BREADCRUMB:
    dmenu_set_breadcrumb(pd, cmd->text);
    break;
  case DMENU_CONTROL_THEME:
    // Colors, images, icon filenames and textbox content follow on redraw;
    // sizes, fonts and the widget layout are fixed when the menu opens.
    if (rofi_theme_parse_string(cmd->text)) {
      g_warning("Control socket: theme: failed to parse: %s", cmd->text);
      // The parser queued its error for the startup dialog; drop it.
      rofi_clear_error_messages();
    }
    rofi_view_queue_full_redraw(state);
    break;
  case DMENU_CONTROL_LAYOUT:
    // A theme that does not parse changes nothing: no rebuild either.
    if (cmd->text[0] != '\0' && rofi_theme_parse_string(cmd->text)) {
      g_warning("Control socket: layout: failed to parse: %s", cmd->text);
      rofi_clear_error_messages();
      break;
    }
    rofi_view_relayout(state);
    break;
  case DMENU_CONTROL_KEYS: {
    char *error = NULL;
    if (keyb_bindings() == NULL ||
        !keyb_rebind(keyb_bindings(), cmd->text, &error)) {
      g_warning("Control socket: keys: %s",
                error != NULL ? error : "no key bindings");
    }
    g_free(error);
    break;
  }
  case DMENU_CONTROL_CLOSE:
    dmenu_close(pd);
    break;
  case DMENU_CONTROL_MULTI:
    dmenu_set_multi_select(pd, state, cmd->index != 0);
    break;
  case DMENU_CONTROL_ERROR:
  default:
    break;
  }
}

static void dmenu_finalize(RofiViewState *state) {
  int retv = FALSE;
  DmenuModePrivateData *pd =
      (DmenuModePrivateData *)rofi_view_get_mode(state)->private_data;

  unsigned int cmd_list_length = pd->cmd_list_length;
  DmenuScriptEntry *cmd_list = pd->cmd_list;

  char *input = g_strdup(rofi_view_get_user_input(state));
  pd->selected_line = rofi_view_get_selected_line(state);
  ;
  MenuReturn mretv = rofi_view_get_return_value(state);
  unsigned int next_pos = rofi_view_get_next_position(state);
  int restart = 0;
  // -persist: results are reported as events and the menu stays open.
  char event_buf[32];
  dmenu_event_name(mretv, event_buf, sizeof(event_buf));
  const char *event = pd->persist ? event_buf : NULL;
  // A disabled row is refused: no accept, custom key or step; the menu
  // stays as it is.
  if ((mretv & (MENU_OK | MENU_CUSTOM_COMMAND)) &&
      !(mretv & MENU_CUSTOM_INPUT) && pd->selected_line != UINT32_MAX &&
      pd->selected_line < cmd_list_length &&
      cmd_list[pd->selected_line].disabled) {
    g_free(input);
    rofi_view_restart(state);
    rofi_view_set_selected_line(state, pd->selected_line);
    return;
  }
  // Special behavior.
  if (pd->only_selected) {
    /**
     * Select item mode.
     */
    restart = 1;
    // Skip if no valid item is selected.
    if ((mretv & MENU_CANCEL) == MENU_CANCEL) {
      // In no custom mode we allow canceling.
      restart = !pd->closing && (find_arg("-only-match") >= 0);
    } else if (pd->selected_line != UINT32_MAX) {
      if ((mretv & MENU_CUSTOM_ACTION) && pd->multi_select) {
        restart = TRUE;
        pd->loading = FALSE;
        dmenu_selected_fit(pd);
        dmenu_selected_set(pd, pd->selected_line,
                           !bitget(pd->selected_list, pd->selected_line));
        // Move to next line.
        pd->selected_line = MIN(next_pos, cmd_list_length - 1);
        dmenu_selected_overlay(pd, state);
      } else if ((mretv & (MENU_OK | MENU_CUSTOM_COMMAND)) &&
                 cmd_list[pd->selected_line].entry != NULL) {
        if (cmd_list[pd->selected_line].nonselectable == TRUE) {
          g_free(input);
          return;
        }
        if (!(mretv & MENU_CUSTOM_COMMAND)) {
          dmenu_history_pick(pd);
        }
        dmenu_print_results(pd, input, event);
        if (pd->persist && !(mretv & MENU_CUSTOM_COMMAND)) {
          rofi_view_flash_line(state, pd->selected_line);
        }
        retv = TRUE;
        if ((mretv & MENU_CUSTOM_COMMAND)) {
          retv = 10 + (mretv & MENU_LOWER_MASK);
        }
        g_free(input);
        if (pd->persist) {
          rofi_view_restart(state);
          rofi_view_set_selected_line(state, pd->selected_line);
        } else {
          dmenu_finish(pd, state, retv);
        }
        return;
      } else {
        pd->selected_line = next_pos - 1;
      }
    }
    if (!restart) {
      dmenu_finish(pd, state, retv);
    } else {
      // Restart
      rofi_view_restart(state);
      rofi_view_set_selected_line(state, pd->selected_line);
    }
    return;
  }
  // We normally do not want to restart the loop.
  restart = FALSE;
  // Normal mode
  if ((mretv & MENU_OK) && pd->selected_line != UINT32_MAX &&
      cmd_list[pd->selected_line].entry != NULL) {
    // Check if entry is non-selectable.
    if (cmd_list[pd->selected_line].nonselectable == TRUE) {
      g_free(input);
      return;
    }
    if ((mretv & MENU_CUSTOM_ACTION) && pd->multi_select) {
      restart = TRUE;
      dmenu_selected_fit(pd);
      dmenu_selected_set(pd, pd->selected_line,
                         !bitget(pd->selected_list, pd->selected_line));
      // Move to next line.
      pd->selected_line = MIN(next_pos, cmd_list_length - 1);
      dmenu_selected_overlay(pd, state);
    } else {
      dmenu_history_pick(pd);
      dmenu_print_results(pd, input, event);
      if (pd->persist) {
        rofi_view_flash_line(state, pd->selected_line);
      }
    }
    retv = TRUE;
  }
  // Custom input
  else if ((mretv & (MENU_CUSTOM_INPUT))) {
    dmenu_print_results(pd, input, event);

    retv = TRUE;
  }
  // Quick switch with entry selected.
  else if ((mretv & MENU_CUSTOM_COMMAND)) {
    dmenu_print_results(pd, input, event);

    restart = FALSE;
    retv = 10 + (mretv & MENU_LOWER_MASK);
  }
  g_free(input);
  // -persist: anything but cancel keeps the menu open.
  if (pd->persist && retv != FALSE) {
    restart = TRUE;
  }
  if (restart) {
    rofi_view_restart(state);
    rofi_view_set_selected_line(state, pd->selected_line);
  } else {
    dmenu_finish(pd, state, retv);
  }
}

void dmenu_mode_cleanup(void) {
  DmenuModePrivateData *pd =
      (DmenuModePrivateData *)mode_get_private_data(&dmenu_mode);
  if (pd != NULL && pd->control != NULL) {
    dmenu_control_stop(pd->control);
    pd->control = NULL;
  }
  if (pd != NULL) {
    dmenu_stdout_unwatch(pd);
  }
}

int dmenu_mode_dialog(void) {
  mode_init(&dmenu_mode);
  MenuFlags menu_flags = MENU_NORMAL;
  DmenuModePrivateData *pd = (DmenuModePrivateData *)dmenu_mode.private_data;

  char *input = NULL;
  unsigned int cmd_list_length = pd->cmd_list_length;
  DmenuScriptEntry *cmd_list = pd->cmd_list;

  pd->only_selected = FALSE;
  pd->ballot_selected = "☑ ";
  pd->ballot_unselected = "☐ ";
  find_arg_str("-ballot-selected-str", &(pd->ballot_selected));
  find_arg_str("-ballot-unselected-str", &(pd->ballot_unselected));

  if (find_arg("-markup-rows") >= 0) {
    pd->do_markup = TRUE;
  }
  if (find_arg("-only-match") >= 0 || find_arg("-no-custom") >= 0) {
    pd->only_selected = TRUE;
    // Without rows there is nothing to pick, unless rows can still arrive
    // over the control socket.
    if (cmd_list_length == 0 && find_arg("-control-socket") < 0) {
      return TRUE;
    }
  }
  if (config.auto_select && cmd_list_length == 1) {
    rofi_output_formatted_line(pd->format, cmd_list[0].entry, 0, config.filter);
    return TRUE;
  }
  if (find_arg("-password") >= 0) {
    menu_flags |= MENU_PASSWORD;
  }
  /* copy filter string */
  input = g_strdup(config.filter);

  char *select = NULL;
  find_arg_str("-select", &select);
  if (select != NULL) {
    rofi_int_matcher **tokens =
        helper_tokenize(select, parse_case_sensitivity(select));
    unsigned int i = 0;
    for (i = 0; i < cmd_list_length; i++) {
      if (helper_token_match(tokens, cmd_list[i].entry)) {
        pd->selected_line = i;
        break;
      }
    }
    helper_tokenize_free(tokens);
  }
  // -no-filter: rofi does no matching, the typed text hides no rows.
  gboolean no_filter = find_arg("-no-filter") >= 0;
  if (find_arg("-dump") >= 0) {
    char *filter = config.filter ? config.filter : "";
    rofi_int_matcher **tokens =
        helper_tokenize(filter, parse_case_sensitivity(filter));
    unsigned int i = 0;
    for (i = 0; i < cmd_list_length; i++) {
      if (tokens == NULL || no_filter ||
          helper_token_match(tokens, cmd_list[i].entry)) {
        rofi_output_formatted_line(pd->format, cmd_list[i].entry, i,
                                   config.filter);
      }
    }
    helper_tokenize_free(tokens);
    dmenu_mode_free(&dmenu_mode);
    g_free(input);
    return TRUE;
  }
  find_arg_str("-p", &(dmenu_mode.display_name));

  char *control_path = NULL;
  if (find_arg_str("-control-socket", &control_path) && control_path != NULL) {
    GError *error = NULL;
    char *path = rofi_expand_path(control_path);
    pd->control = dmenu_control_start(path, dmenu_control_handle, pd, &error);
    g_free(path);
    if (pd->control == NULL) {
      fprintf(stderr, "rofi: %s\n", error->message);
      g_error_free(error);
      dmenu_mode_free(&dmenu_mode);
      g_free(input);
      return -1;
    }
  }
  // -persist: a reader that exits (or is killed) closes the menu, instead of
  // leaving it open with nobody to hear its events.
  if (pd->persist) {
    pd->stdout_watch = g_unix_fd_add(STDOUT_FILENO, G_IO_ERR | G_IO_HUP,
                                     dmenu_stdout_hangup, pd);
  }
  if (pd->events_select) {
    rofi_view_set_selection_changed_callback(dmenu_selection_changed, pd);
  }
  if (pd->events_input) {
    rofi_view_set_input_changed_callback(dmenu_input_changed, pd);
  }
  if (pd->multi_select) {
    rofi_view_set_multi_select_handler(dmenu_multi_select, pd);
  }
  rofi_view_set_details_source(&dmenu_mode, dmenu_details_of, pd);
  if (pd->history != NULL) {
    rofi_view_set_rank_source(&dmenu_mode, dmenu_rank_of, pd);
  }
  rofi_view_set_preview_source(&dmenu_mode, dmenu_preview_of, pd);
  rofi_view_set_step_source(&dmenu_mode, dmenu_step_of, pd);
  if (pd->preview_cmd != NULL && *pd->preview_cmd != '\0') {
    RofiViewPreviewCommand pc = {.command = dmenu_preview_command_of,
                                 .data = pd,
                                 .delay_ms = pd->preview_delay,
                                 .markup = pd->preview_markup};
    rofi_view_set_preview_command(&dmenu_mode, &pc);
  }
  rofi_view_set_keys_when_empty(find_arg("-keys-when-empty") >= 0);
  if (pd->hotkeys) {
    RofiViewHotkeys hk = {.find = dmenu_hotkey_find,
                          .key_of = dmenu_hotkey_key_of,
                          .data = pd,
                          .accept = pd->hotkeys_accept};
    rofi_view_set_hotkeys(&dmenu_mode, &hk);
  }

  RofiViewState *state =
      rofi_view_create(&dmenu_mode, input, menu_flags, dmenu_finalize);
  pd->view = state;

  if (find_arg("-keep-right") >= 0) {
    rofi_view_ellipsize_listview(state, PANGO_ELLIPSIZE_START);
  }
  char *ellipsize_mode = NULL;
  if (find_arg_str("-ellipsize-mode", &ellipsize_mode) >= 0) {
    if (ellipsize_mode) {
      if (g_ascii_strcasecmp(ellipsize_mode, "start") == 0) {
        rofi_view_ellipsize_listview(state, PANGO_ELLIPSIZE_START);
      } else if (g_ascii_strcasecmp(ellipsize_mode, "middle") == 0) {
        rofi_view_ellipsize_listview(state, PANGO_ELLIPSIZE_MIDDLE);
      } else if (g_ascii_strcasecmp(ellipsize_mode, "end") == 0) {
        rofi_view_ellipsize_listview(state, PANGO_ELLIPSIZE_END);
      } else {
        g_warning("Unrecognized ellipsize mode: '%s'", ellipsize_mode);
      }
    }
  }
  if (no_filter) {
    rofi_view_set_no_filter(state, TRUE);
  }
  rofi_view_set_selected_line(state, pd->selected_line);
  rofi_view_set_active(state);
  if (pd->loading) {
    rofi_view_set_overlay(state, "Loading.. ");
  } else {
    dmenu_selected_overlay(pd, state);
  }

  return FALSE;
}

void print_dmenu_options(void) {
  int is_term = isatty(fileno(stdout));
  print_help_msg(
      "-mesg", "[string]",
      "Print a small user message under the prompt (uses pango markup)", NULL,
      is_term);
  print_help_msg("-p", "[string]", "Prompt to display left of entry field",
                 NULL, is_term);
  print_help_msg("-selected-row", "[integer]", "Select row", NULL, is_term);
  print_help_msg("-format", "[string]", "Output format string", "s", is_term);
  print_help_msg("-u", "[list]", "List of row indexes to mark urgent", NULL,
                 is_term);
  print_help_msg("-a", "[list]", "List of row indexes to mark active", NULL,
                 is_term);
  print_help_msg("-l", "[integer] ", "Number of rows to display", NULL,
                 is_term);
  print_help_msg("-window-title", "[string] ", "Set the dmenu window title",
                 NULL, is_term);
  print_help_msg("-i", "", "Set filter to be case insensitive", NULL, is_term);
  print_help_msg("-only-match", "",
                 "Force selection to be given entry, disallow no match", NULL,
                 is_term);
  print_help_msg("-persist", "",
                 "Report accepts and kb-custom keys on stdout (event, tab, "
                 "-format output) and keep the menu open",
                 NULL, is_term);
  print_help_msg("-persist-events", "[select,input]",
                 "Also report highlight changes (select, tab, -format output) "
                 "or the typed text (input, tab, text) on stdout",
                 NULL, is_term);
  print_help_msg("-no-filter", "",
                 "Show every row whatever is typed (rofi does no matching)",
                 NULL, is_term);
  print_help_msg("-history", "[name]",
                 "Rank rows picked before (by info, else text) first; picks "
                 "are kept under name in the cache directory",
                 NULL, is_term);
  print_help_msg("-breadcrumb", "[path]",
                 "Show path (e.g. Music/Genres/Jazz) in the breadcrumb widget",
                 NULL, is_term);
  print_help_msg("-breadcrumb-delim", "[string]",
                 "Separator of the -breadcrumb path", "/", is_term);
  print_help_msg("-preview-cmd", "[command]",
                 "Fill the preview-text widget with the output of command for "
                 "the highlighted row: {s} row, {i} index, {info}, {q} filter",
                 NULL, is_term);
  print_help_msg("-preview-delay", "[ms]",
                 "Wait this long after the highlight settles before running "
                 "-preview-cmd",
                 "100", is_term);
  print_help_msg("-preview-markup", "",
                 "-preview-cmd writes pango markup, not terminal text", NULL,
                 is_term);
  print_help_msg("-hotkeys-when-empty", "[accept|select]",
                 "While the filter is empty, a row's hotkey (\\0hotkey\\x1fk) "
                 "accepts or highlights it; / starts filtering",
                 NULL, is_term);
  print_help_msg("-keys-when-empty", "",
                 "Key bindings on plain characters act while the filter is "
                 "empty; / starts filtering",
                 NULL, is_term);
  print_help_msg("-control-socket", "[path]",
                 "Unix socket to update the open menu: message, prompt, rows "
                 "N, select N, multi on|off, close",
                 NULL, is_term);
  print_help_msg("-no-custom", "", "Don't accept custom entry, allow no match",
                 NULL, is_term);
  print_help_msg("-select", "[string]", "Select the first row that matches",
                 NULL, is_term);
  print_help_msg("-password", "",
                 "Do not show what the user inputs. Show '*' instead.", NULL,
                 is_term);
  print_help_msg("-markup-rows", "",
                 "Allow and render pango markup as input data.", NULL, is_term);
  print_help_msg("-sep", "[char]", "Element separator.", "'\\n'", is_term);
  print_help_msg("-input", "[filename]",
                 "Read input from file instead from standard input.", NULL,
                 is_term);
  print_help_msg("-sync", "",
                 "Force dmenu to first read all input data, then show dialog.",
                 NULL, is_term);
  print_help_msg("-w", "windowid", "Position over window with X11 windowid.",
                 NULL, is_term);
  print_help_msg("-keep-right", "", "Set ellipsize to end.", NULL, is_term);
  print_help_msg("-display-columns", "", "Only show the selected columns", NULL,
                 is_term);
  print_help_msg("-display-column-separator", "\t",
                 "Separator to use to split columns (regex)", NULL, is_term);
  print_help_msg("-ballot-selected-str", "\t",
                 "When multi-select is enabled prefix this string when element "
                 "is selected.",
                 NULL, is_term);
  print_help_msg("-ballot-unselected-str", "\t",
                 "When multi-select is enabled prefix this string when element "
                 "is not selected.",
                 NULL, is_term);
  print_help_msg("-ellipsize-mode", "end",
                 "Set ellipsize mode(start | middle | end).", NULL, is_term);
}
