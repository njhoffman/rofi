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

/** The Rofi View log domain */
#define G_LOG_DOMAIN "View"

#include <config.h>
#include <locale.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <glib.h>

#include "rofi.h"

#include "settings.h"
#include "timings.h"

#include "display.h"
#include "helper-theme.h"
#include "helper.h"
#include "mode.h"

#include "preview-command.h"
#include "view-internal.h"
#include "view.h"
#include "widgets/progressbar.h"

#include "theme.h"

#ifdef ENABLE_XCB
#include "xcb-internal.h"
#include "xcb.h"
#else
#include "xcb-dummy.h"
#endif

static const view_proxy *proxy;

void view_init(const view_proxy *view_in) { proxy = view_in; }

/** Thread pool used for filtering */
GThreadPool *tpool = NULL;

/** Global pointer to the currently active RofiViewState */
RofiViewState *current_active_menu = NULL;

struct _rofi_view_cache_state CacheState = {
    .main_window = XCB_WINDOW_NONE,
    .flags = MENU_NORMAL,
    .views = G_QUEUE_INIT,
    .refilter_timeout = 0,
    .refilter_timeout_count = 0,
    .max_refilter_time = 0.0,
    .delayed_mode = FALSE,
    .user_timeout = 0,
    .overlay_timeout = 0,
    .entry_history_enable = TRUE,
    .entry_history = NULL,
    .entry_history_length = 0,
    .entry_history_index = 0,
};

static char *get_matching_state(RofiViewState *state) {
  if (state->case_sensitive) {
    if (config.sort) {
      return "±";
    } else {
      return "-";
    }
  } else {
    if (config.sort) {
      return "+";
    }
  }
  return " ";
}

/**
 * Levenshtein Sorting.
 */
static int lev_sort(const void *p1, const void *p2, void *arg) {
  const int *a = p1;
  const int *b = p2;
  int *distances = arg;

  return distances[*a] - distances[*b];
}

/**
 * fzf-v2 sorting: by key, then by input position, which is what fzf compares
 * last (compareRanks in src/result_others.go). The sort cannot be relied on
 * for that, being stable only from glib 2.82. Kept out of lev_sort() so the
 * other methods resolve their ties as before. The values sorted are indices
 * into the unfiltered list, hence already the input positions.
 */
/** What rank_sort() compares rows by. */
typedef struct {
  /** Match distance by row, or NULL to compare by rank only. */
  const int *distance;
  /** Rank by row (dmenu -history), higher first. */
  const double *rank;
} RankSortData;

/**
 * Sort for a mode with a rank source: by match distance (when sorting a
 * filtered list), then by rank, then by input position.
 */
static int rank_sort(const void *p1, const void *p2, void *arg) {
  const unsigned int a = *(const unsigned int *)p1;
  const unsigned int b = *(const unsigned int *)p2;
  const RankSortData *d = arg;
  if (d->distance != NULL && d->distance[a] != d->distance[b]) {
    return d->distance[a] < d->distance[b] ? -1 : 1;
  }
  if (d->rank[a] != d->rank[b]) {
    return d->rank[a] > d->rank[b] ? -1 : 1;
  }
  if (a != b) {
    return a < b ? -1 : 1;
  }
  return 0;
}

static int fzf_v2_sort(const void *p1, const void *p2, void *arg) {
  const unsigned int *a = p1;
  const unsigned int *b = p2;
  int *distances = arg;
  int d = distances[*a] - distances[*b];

  if (d != 0) {
    return d;
  }
  if (*a != *b) {
    return *a < *b ? -1 : 1;
  }
  return 0;
}

static void screenshot_taken_user_callback(const char *path) {
  if (config.on_screenshot_taken == NULL)
    return;

  char **args = NULL;
  int argv = 0;
  helper_parse_setup_args(config.on_screenshot_taken, &args, &argv, "{path}",
                          path, (char *)0);
  if (args != NULL)
    helper_execute(NULL, args, "", config.on_screenshot_taken, NULL);
}

/**
 * Stores a screenshot of Rofi at that point in time.
 */
/** Frames of the window drawn, see rofi_view_frame_drawn(). */
static unsigned int view_frames_drawn = 0;

void rofi_view_frame_drawn(void) { view_frames_drawn++; }

unsigned int rofi_view_get_frames_drawn(void) { return view_frames_drawn; }

void rofi_capture_screenshot(void) {
  RofiViewState *state = current_active_menu;
  if (state == NULL || state->main_window == NULL) {
    g_warning("Nothing to screenshot.");
    return;
  }
  const char *outp = g_getenv("ROFI_PNG_OUTPUT");
  const char *xdg_pict_dir = g_get_user_special_dir(G_USER_DIRECTORY_PICTURES);
  if (outp == NULL && xdg_pict_dir == NULL) {
    g_warning("XDG user picture directory or ROFI_PNG_OUTPUT is not set. "
              "Cannot store screenshot.");
    return;
  }
  // Get current time.
  GDateTime *now = g_date_time_new_now_local();
  // Format filename.
  char *timestmp = g_date_time_format(now, "rofi-%Y-%m-%d-%H%M");
  char *filename = g_strdup_printf("%s-%05d.png", timestmp, 0);
  // Build full path
  char *fpath = NULL;
  if (outp == NULL) {
    int index = 0;
    fpath = g_build_filename(xdg_pict_dir, filename, NULL);
    while (g_file_test(fpath, G_FILE_TEST_EXISTS) && index < 99999) {
      g_free(fpath);
      g_free(filename);
      // Try the next index.
      index++;
      // Format filename.
      filename = g_strdup_printf("%s-%05d.png", timestmp, index);
      // Build full path
      fpath = g_build_filename(xdg_pict_dir, filename, NULL);
    }
  } else {
    fpath = g_strdup(outp);
  }
  fprintf(stderr, color_green "Storing screenshot %s\n" color_reset, fpath);
  cairo_surface_t *surf = cairo_image_surface_create(
      CAIRO_FORMAT_ARGB32, state->width, state->height);
  cairo_status_t status = cairo_surface_status(surf);
  if (status != CAIRO_STATUS_SUCCESS) {
    g_warning("Failed to produce screenshot '%s', got error: '%s'", fpath,
              cairo_status_to_string(status));
  } else {
    cairo_t *draw = cairo_create(surf);
    status = cairo_status(draw);
    if (status != CAIRO_STATUS_SUCCESS) {
      g_warning("Failed to produce screenshot '%s', got error: '%s'", fpath,
                cairo_status_to_string(status));
    } else {
      widget_draw(WIDGET(state->main_window), draw);
      status = cairo_surface_write_to_png(surf, fpath);
      if (status != CAIRO_STATUS_SUCCESS) {
        g_warning("Failed to produce screenshot '%s', got error: '%s'", fpath,
                  cairo_status_to_string(status));
      }
      screenshot_taken_user_callback(fpath);
    }
    cairo_destroy(draw);
  }
  // Cleanup
  cairo_surface_destroy(surf);
  g_free(fpath);
  g_free(filename);
  g_free(timestmp);
  g_date_time_unref(now);
}

static void rofi_view_update_prompt(RofiViewState *state) {
  if (state->prompt) {
    const char *str = mode_get_display_name(state->sw);
    textbox_text(state->prompt, str);
  }
}

extern GList *list_of_warning_msgs;
static void rofi_view_reload_message_bar(RofiViewState *state) {
  if (state->mesg_box == NULL) {
    return;
  }
  char *msg = mode_get_message(state->sw);
  if (msg || list_of_warning_msgs) {
    /** we want to popin warning here. */

    GString *emesg = g_string_new(msg);
    if (list_of_warning_msgs) {
      if (msg) {
        g_string_append_c(emesg, '\n');
      }
      g_string_append(
          emesg, "The following warnings were detected when starting rofi:\n");
      GList *iter = g_list_first(list_of_warning_msgs);
      int index = 0;
      for (; iter != NULL && index < 2; iter = g_list_next(iter)) {
        GString *in_msg = (GString *)(iter->data);
        g_string_append(emesg, "\n\n");
        g_string_append(emesg, in_msg->str);
        index++;
      }
      if (g_list_length(iter) > 1) {
        g_string_append_printf(emesg, "\nThere are <b>%u</b> more errors.",
                               g_list_length(iter) - 1);
      }
    }
    textbox_text(state->mesg_tb, emesg->str);
    widget_enable(WIDGET(state->mesg_box));
    g_string_free(emesg, TRUE);
    g_free(msg);
  } else {
    widget_disable(WIDGET(state->mesg_box));
  }
}

static void rofi_view_take_action(const char *name) {
  ThemeWidget *wid = rofi_config_find_widget(name, NULL, TRUE);
  if (wid) {
    /** Check string property */
    Property *p = rofi_theme_find_property(wid, P_STRING, "action", TRUE);
    if (p != NULL && p->type == P_STRING) {
      const char *action = p->value.s;
      guint id = key_binding_get_action_from_name(action);
      if (id != UINT32_MAX) {
        rofi_view_trigger_action(rofi_view_get_active(), SCOPE_GLOBAL, id);
      } else {
        g_warning("Failed to parse keybinding: %s\r\n", action);
      }
    }
  }
}
static gboolean rofi_view_user_timeout(G_GNUC_UNUSED gpointer data) {
  CacheState.user_timeout = 0;
  rofi_view_take_action("timeout");
  return G_SOURCE_REMOVE;
}

static void rofi_view_set_user_timeout(G_GNUC_UNUSED gpointer data) {
  if (CacheState.user_timeout > 0) {
    g_source_remove(CacheState.user_timeout);
    CacheState.user_timeout = 0;
  }
  {
    /** Find the widget */
    ThemeWidget *wid = rofi_config_find_widget("timeout", NULL, TRUE);
    if (wid) {
      /** Check string property */
      Property *p = rofi_theme_find_property(wid, P_INTEGER, "delay", TRUE);
      if (p != NULL && p->type == P_INTEGER && p->value.i > 0) {
        int delay = p->value.i;
        CacheState.user_timeout =
            g_timeout_add(delay * 1000, rofi_view_user_timeout, NULL);
      } else {
        Property *prop = rofi_theme_find_property(wid, P_DOUBLE, "delay", TRUE);
        if (prop != NULL && prop->type == P_DOUBLE && prop->value.f > 0.01) {
          double delay = prop->value.f;
          CacheState.user_timeout =
              g_timeout_add(delay * 1000, rofi_view_user_timeout, NULL);
        }
      }
    }
  }
}

/** -on-menu-closed: the command for how the menu was last left, run by
 * rofi.c once the window is gone (see rofi_view_take_closed_command()). */
static char **view_closed_argv = NULL;

void rofi_view_restart(RofiViewState *state) {
  // The menu stays open: however it was left is not how it closes.
  g_strfreev(view_closed_argv);
  view_closed_argv = NULL;
  state->quit = FALSE;
  state->retv = MENU_CANCEL;
}

RofiViewState *rofi_view_get_active(void) { return current_active_menu; }

textbox *rofi_view_get_active_text(void) {
  RofiViewState *state = rofi_view_get_active();
  if (state) {
    return state->text;
  }
  return NULL;
}

void rofi_view_cancel(RofiViewState *state) {
  if (state == NULL) {
    return;
  }

  state->retv = MENU_CANCEL;
  state->quit = TRUE;
}

/** Whether another view (an error dialog) covers this one: nothing it
 * draws may reach the window. */
static gboolean rofi_view_is_covered(RofiViewState *state) {
  return state != NULL && state != current_active_menu &&
         g_queue_find(&(CacheState.views), state) != NULL;
}

void rofi_view_free_others(RofiViewState *state) {
  gboolean covered = rofi_view_is_covered(state);
  RofiViewState *other = NULL;
  while ((other = g_queue_pop_head(&(CacheState.views))) != NULL) {
    if (other != state) {
      rofi_view_free(other);
    }
  }
  if (covered) {
    other = current_active_menu;
    current_active_menu = state;
    rofi_view_free(other);
    rofi_view_window_update_size(state);
    rofi_view_queue_redraw();
  }
}

static void rofi_view_breadcrumb_refresh(RofiViewState *state);

void rofi_view_remove_active(RofiViewState *state) {
  if (state == current_active_menu) {
    rofi_view_set_active(NULL);
  } else if (state) {
    g_queue_remove(&(CacheState.views), state);
  }
}
void rofi_view_set_active(RofiViewState *state) {
  if (current_active_menu != NULL && state != NULL) {
    g_queue_push_head(&(CacheState.views), current_active_menu);
    // TODO check.
    current_active_menu = state;
    g_debug("stack view.");
    rofi_view_window_update_size(current_active_menu);
    rofi_view_queue_redraw();
    return;
  } else if (state == NULL && !g_queue_is_empty(&(CacheState.views))) {
    g_debug("pop view.");
    current_active_menu = g_queue_pop_head(&(CacheState.views));
    // What changed while another view (an error dialog) covered it.
    current_active_menu->reload = TRUE;
    current_active_menu->refilter = TRUE;
    rofi_view_breadcrumb_refresh(current_active_menu);
    rofi_view_window_update_size(current_active_menu);
    rofi_view_queue_redraw();
    return;
  }
  g_assert((current_active_menu == NULL && state != NULL) ||
           (current_active_menu != NULL && state == NULL));
  current_active_menu = state;
  rofi_view_queue_redraw();
}

/** Set while rofi moves the highlight itself (a requested selection, a
 * refilter): selection_changed_callback() then keeps the request. */
static gboolean view_selecting = FALSE;

/**
 * @param state The view.
 * @param line  The line (in the unfiltered list) to highlight.
 *
 * Highlights `line` when the rows shown (line_map) hold it.
 *
 * @returns TRUE when the line was found.
 */
static gboolean rofi_view_select_line(RofiViewState *state, unsigned int line) {
  if (line == UINT32_MAX) {
    return FALSE;
  }
  for (unsigned int i = 0; i < state->filtered_lines; i++) {
    if (state->line_map[i] == line) {
      view_selecting = TRUE;
      listview_set_selected(state->list_view, i);
      view_selecting = FALSE;
      return TRUE;
    }
  }
  return FALSE;
}

void rofi_view_set_selected_line(RofiViewState *state,
                                 unsigned int selected_line) {
  state->selected_line = selected_line;
  // line_map holds the rows shown now. A line they do not hold (a script's
  // new-selection asked before its new rows are loaded, a row the filter
  // hides) is kept for the refilter that shows it, instead of falling back
  // to row 0.
  state->pending_selected_line = UINT32_MAX;
  if (!rofi_view_select_line(state, selected_line)) {
    state->pending_selected_line = selected_line;
  }
#ifdef ENABLE_XCB
  if (config.backend == DISPLAY_XCB) {
    // Clear the window and force an expose event resulting in a redraw.
    xcb_clear_area(xcb->connection, 1, CacheState.main_window, 0, 0, 1, 1);
    xcb_flush(xcb->connection);
  }
#endif
}

/** `flash-duration` of the listview when the theme sets none, in ms. */
#define FLASH_DURATION_MS 350
/** Time between two frames of a flash, in ms. */
#define FLASH_FRAME_MS 16
/** The strength a flash starts with: the row stays readable under it. */
#define FLASH_STRENGTH 0.5

static void rofi_view_flash_stop(RofiViewState *state) {
  if (state->flash_source > 0) {
    g_source_remove(state->flash_source);
    state->flash_source = 0;
  }
}

static gboolean rofi_view_flash_frame(gpointer data) {
  RofiViewState *state = data;
  gboolean done =
      g_get_monotonic_time() - state->flash_start >= state->flash_length;
  if (done) {
    state->flash_source = 0;
  }
  // Also once done: the frame without the flash.
  if (state->list_view != NULL) {
    widget_queue_redraw(WIDGET(state->list_view));
  }
  rofi_view_queue_redraw();
  return done ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
}

/** The listview asks how strongly a row flashes now. */
static double flash_callback(G_GNUC_UNUSED listview *lv, unsigned int index,
                             void *udata) {
  const RofiViewState *state = udata;
  if (state->flash_source == 0 || index >= state->filtered_lines ||
      state->line_map[index] != state->flash_line) {
    return 0;
  }
  double t = (double)(g_get_monotonic_time() - state->flash_start) /
             (double)state->flash_length;
  // Fades slowly first, so that a short flash is seen.
  return t < 1 ? FLASH_STRENGTH * (1 - t * t) : 0;
}

void rofi_view_flash_line(RofiViewState *state, unsigned int line) {
  if (state == NULL || state->list_view == NULL) {
    return;
  }
  int duration = rofi_theme_get_integer(WIDGET(state->list_view),
                                        "flash-duration", FLASH_DURATION_MS);
  rofi_view_flash_stop(state);
  if (duration > 0) {
    state->flash_line = line;
    state->flash_start = g_get_monotonic_time();
    state->flash_length = (gint64)duration * 1000;
    state->flash_source =
        g_timeout_add(FLASH_FRAME_MS, rofi_view_flash_frame, state);
  }
  widget_queue_redraw(WIDGET(state->list_view));
  rofi_view_queue_redraw();
}

unsigned int rofi_view_get_flash_line(const RofiViewState *state) {
  return state != NULL && state->flash_source > 0 ? state->flash_line
                                                  : UINT32_MAX;
}

void rofi_view_flash_moved(RofiViewState *state, unsigned int line) {
  if (state == NULL || state->flash_source == 0) {
    return;
  }
  if (line == UINT32_MAX) {
    rofi_view_flash_stop(state);
  } else {
    state->flash_line = line;
  }
}

static void preview_text_stop(RofiViewState *state);

void rofi_view_free(RofiViewState *state) {
  rofi_view_flash_stop(state);
  if (state->tokens) {
    helper_tokenize_free(state->tokens);
    state->tokens = NULL;
  }
  g_free(state->details_text);
  state->details_text = NULL;
  g_free(state->preview_name);
  state->preview_name = NULL;
  preview_text_stop(state);
  g_free(state->preview_text_cmd);
  state->preview_text_cmd = NULL;
  g_strfreev(state->preview_text_lines);
  state->preview_text_lines = NULL;
  if (state->preview_text_cache != NULL) {
    g_hash_table_destroy(state->preview_text_cache);
    state->preview_text_cache = NULL;
  }
  state->details_hover = NULL;
  g_strfreev(state->breadcrumb_shown);
  state->breadcrumb_shown = NULL;
  if (state->breadcrumb_crumbs != NULL) {
    g_ptr_array_free(state->breadcrumb_crumbs, TRUE);
    state->breadcrumb_crumbs = NULL;
  }
  // Do this here?
  // Wait for final release?
  widget_free(WIDGET(state->main_window));

  g_free(state->line_map);
  g_free(state->distance);
  // Free the switcher boxes.
  // When state is free'ed we should no longer need these.
  g_free(state->modes);
  state->num_modes = 0;
  g_free(state);
}

MenuReturn rofi_view_get_return_value(const RofiViewState *state) {
  return state->retv;
}

unsigned int rofi_view_get_selected_line(const RofiViewState *state) {
  return state->selected_line;
}

unsigned int rofi_view_get_highlighted_line(const RofiViewState *state) {
  if (state == NULL || state->list_view == NULL) {
    return UINT32_MAX;
  }
  unsigned int pos = listview_get_selected(state->list_view);
  return pos < state->filtered_lines ? state->line_map[pos] : UINT32_MAX;
}

gboolean rofi_view_line_is_shown(const RofiViewState *state,
                                 unsigned int line) {
  if (state == NULL) {
    return FALSE;
  }
  for (unsigned int i = 0; i < state->filtered_lines; i++) {
    if ((unsigned int)state->line_map[i] == line) {
      return TRUE;
    }
  }
  return FALSE;
}

unsigned int rofi_view_get_element_pitch(const RofiViewState *state,
                                         RofiOrientation orientation) {
  if (state == NULL) {
    return 0;
  }
  return listview_get_element_pitch(state->list_view, orientation);
}

unsigned int rofi_view_get_next_position(const RofiViewState *state) {
  unsigned int next_pos = state->selected_line;
  unsigned int selected = listview_get_selected(state->list_view);
  if ((selected + 1) < state->num_lines) {
    (next_pos) = state->line_map[selected + 1];
  }
  return next_pos;
}

unsigned int rofi_view_get_completed(const RofiViewState *state) {
  return state->quit;
}

const char *rofi_view_get_user_input(const RofiViewState *state) {
  if (state->text) {
    return state->text->text;
  }
  return NULL;
}

/**
 * Create a new, 0 initialized RofiViewState structure.
 *
 * @returns a new 0 initialized RofiViewState
 */
static RofiViewState *__rofi_view_state_create(void) {
  RofiViewState *state = g_malloc0(sizeof(RofiViewState));
  // 0 is a line, so "none" has to be set.
  state->pending_selected_line = UINT32_MAX;
  return state;
}

/**
 * Thread state for workers started for the view.
 */
typedef struct _thread_state_view {
  /** Generic thread state. */
  thread_state st;

  /** Condition. */
  GCond *cond;
  /** Lock for condition. */
  GMutex *mutex;
  /** Count that is protected by lock. */
  unsigned int *acount;

  /** Current state. */
  RofiViewState *state;
  /** Start row for this worker. */
  unsigned int start;
  /** Stop row for this worker. */
  unsigned int stop;
  /** Rows processed. */
  unsigned int count;

  /** Pattern input to filter. */
  const char *pattern;
  /** Length of pattern. */
  glong plen;
} thread_state_view;
/**
 * @param data A thread_state object.
 * @param user_data User data to pass to thread_state callback
 *
 * Small wrapper function that is internally used to pass a job to a worker.
 */
static void rofi_view_call_thread(gpointer data, gpointer user_data) {
  thread_state *t = (thread_state *)data;
  t->callback(t, user_data);
}

/**
 * @returns whether str starts with prefix, ignoring case unless
 * case_sensitive (sorting-method prefix).
 */
static gboolean view_has_prefix(const char *str, const char *prefix,
                                int case_sensitive) {
  if (str == NULL || prefix == NULL) {
    return FALSE;
  }
  if (case_sensitive) {
    return g_str_has_prefix(str, prefix);
  }
  char *s = g_utf8_casefold(str, -1);
  char *p = g_utf8_casefold(prefix, -1);
  gboolean retv = g_str_has_prefix(s, p);
  g_free(s);
  g_free(p);
  return retv;
}

static void filter_elements(thread_state *ts,
                            G_GNUC_UNUSED gpointer user_data) {
  thread_state_view *t = (thread_state_view *)ts;
  for (unsigned int i = t->start; i < t->stop; i++) {
    int match = mode_token_match(t->state->sw, t->state->tokens, i);
    // If each token was matched, add it to list.
    if (match) {
      t->state->line_map[t->start + t->count] = i;
      if (config.sort) {
        char *str = mode_get_completion(t->state->sw, i);
        glong slen = g_utf8_strlen(str, -1);
        switch (config.sorting_method_enum) {
        case SORT_FZF:
          t->state->distance[i] = rofi_scorer_fuzzy_evaluate(
              t->pattern, t->plen, str, slen, t->state->case_sensitive);
          break;
        case SORT_FZF_V2: {
          /* Scores tie constantly, so sort on fzf's key (inverted score plus
           * a length tiebreak) rather than on the score alone. */
          int score = rofi_scorer_fzf_v2_evaluate(
              t->pattern, t->plen, str, slen, t->state->case_sensitive);
          t->state->distance[i] = rofi_scorer_fzf_v2_sort_key(score, str);
          break;
        }
        case SORT_PREFIX:
          // 0 for a row starting with the typed text, 1 for the others; the
          // stable sort keeps the input order within each.
          t->state->distance[i] =
              view_has_prefix(str, t->pattern, t->state->case_sensitive) ? 0
                                                                         : 1;
          break;
        case SORT_NORMAL:
        default:
          t->state->distance[i] = levenshtein(t->pattern, t->plen, str, slen,
                                              t->state->case_sensitive);
          break;
        }
        g_free(str);
      }
      t->count++;
    }
  }
  if (t->acount != NULL) {
    g_mutex_lock(t->mutex);
    (*(t->acount))--;
    g_cond_signal(t->cond);
    g_mutex_unlock(t->mutex);
  }
}

void input_history_initialize(void) {
  if (CacheState.entry_history_enable == FALSE) {
    return;
  }
  CacheState.entry_history = NULL;
  CacheState.entry_history_index = 0;
  CacheState.entry_history_length = 0;

  gchar *path = g_build_filename(cache_dir, "rofi-entry-history.txt", NULL);
  if (g_file_test(path, G_FILE_TEST_EXISTS)) {
    FILE *fp = fopen(path, "r");
    if (fp) {
      char *line = NULL;
      size_t len = 0;
      ssize_t nread;
      while ((nread = getline(&line, &len, fp)) != -1) {
        CacheState.entry_history = g_realloc(
            CacheState.entry_history,
            sizeof(EntryHistoryIndex) * (CacheState.entry_history_length + 1));
        if (line[nread - 1] == '\n') {
          line[nread - 1] = '\0';
          nread--;
        }
        CacheState.entry_history[CacheState.entry_history_length].string =
            g_strdup(line);
        CacheState.entry_history[CacheState.entry_history_length].index =
            strlen(line);
        CacheState.entry_history_length++;
        CacheState.entry_history_index++;
      }
      free(line);
      fclose(fp);
    }
  }
  g_free(path);
  CacheState.entry_history = g_realloc(
      CacheState.entry_history,
      sizeof(EntryHistoryIndex) * (CacheState.entry_history_length + 1));
  CacheState.entry_history[CacheState.entry_history_length].string =
      g_strdup("");
  CacheState.entry_history[CacheState.entry_history_length].index = 0;
  CacheState.entry_history_length++;
}
void input_history_save(void) {
  if (CacheState.entry_history_enable == FALSE) {
    return;
  }
  if (CacheState.entry_history_length > 0) {
    // History max.
    int max_history = 20;
    ThemeWidget *wid = rofi_config_find_widget("entry", NULL, TRUE);
    if (wid) {
      Property *p =
          rofi_theme_find_property(wid, P_INTEGER, "max-history", TRUE);
      if (p != NULL && p->type == P_INTEGER) {
        max_history = p->value.i;
      }
    }
    gchar *path = g_build_filename(cache_dir, "rofi-entry-history.txt", NULL);
    g_debug("Entry filename output: '%s'", path);
    FILE *fp = fopen(path, "w");
    if (fp) {
      gssize start = MAX(0, (CacheState.entry_history_length - max_history));
      for (gssize i = start; i < CacheState.entry_history_length; i++) {
        if (strlen(CacheState.entry_history[i].string) > 0) {
          fprintf(fp, "%s\n", CacheState.entry_history[i].string);
        }
      }
      fclose(fp);
    }
    g_free(path);
  }
  // Cleanups.
  if (CacheState.entry_history != NULL) {
    for (ssize_t i = 0; i < CacheState.entry_history_length; i++) {
      g_free(CacheState.entry_history[i].string);
    }
    g_free(CacheState.entry_history);
    CacheState.entry_history = NULL;
    CacheState.entry_history_length = 0;
    CacheState.entry_history_index = 0;
  }
}

/**
 * Nav helper functions, to avoid duplicate code.
 */

/**
 * @param state The current RofiViewState
 *
 * Tab handling.
 */
static void rofi_view_nav_row_tab(RofiViewState *state) {
  if (state->filtered_lines == 1) {
    state->retv = MENU_OK;
    (state->selected_line) =
        state->line_map[listview_get_selected(state->list_view)];
    state->quit = 1;
    return;
  }

  // Double tab!
  if (state->filtered_lines == 0 && ROW_TAB == state->prev_action) {
    state->retv = MENU_NEXT;
    (state->selected_line) = 0;
    state->quit = TRUE;
  } else {
    listview_nav_down(state->list_view);
  }
  state->prev_action = ROW_TAB;
}
/**
 * @param state The current RofiViewState
 *
 * complete current row.
 */
inline static void rofi_view_nav_row_select(RofiViewState *state) {
  if (state->list_view == NULL) {
    return;
  }
  unsigned int selected = listview_get_selected(state->list_view);
  // If a valid item is selected, return that..
  if (selected < state->filtered_lines) {
    char *str = mode_get_completion(state->sw, state->line_map[selected]);
    textbox_text(state->text, str);
    g_free(str);
    textbox_keybinding(state->text, MOVE_END);
    state->refilter = TRUE;
  }
}

/**
 * @param state The current RofiViewState
 *
 * Move the selection to first row.
 */
inline static void rofi_view_nav_first(RofiViewState *state) {
  //    state->selected = 0;
  listview_set_selected(state->list_view, 0);
}

/**
 * @param state The current RofiViewState
 *
 * Move the selection to last row.
 */
inline static void rofi_view_nav_last(RofiViewState *state) {
  // If no lines, do nothing.
  if (state->filtered_lines == 0) {
    return;
  }
  // state->selected = state->filtered_lines - 1;
  listview_set_selected(state->list_view, -1);
}
static void selection_changed_user_callback(unsigned int index,
                                            RofiViewState *state) {
  if (config.on_selection_changed == NULL)
    return;

  int fstate = 0;
  char *text = mode_get_display_value(state->sw, state->line_map[index],
                                      &fstate, NULL, TRUE);
  char **args = NULL;
  int argv = 0;
  helper_parse_setup_args(config.on_selection_changed, &args, &argv, "{entry}",
                          text, (char *)0);
  if (args != NULL)
    helper_execute(NULL, args, "", config.on_selection_changed, NULL);
  g_free(text);
}
/** Internal listener for highlight changes, see
 * rofi_view_set_selection_changed_callback(). */
static RofiViewSelectionChanged selection_changed_listener = NULL;
static void *selection_changed_listener_data = NULL;

void rofi_view_set_selection_changed_callback(RofiViewSelectionChanged callback,
                                              void *data) {
  selection_changed_listener = callback;
  selection_changed_listener_data = data;
}

/** kb-select-all/none/invert: the handler, see
 * rofi_view_set_multi_select_handler(). */
static RofiViewMultiSelect view_multi_select = NULL;
static void *view_multi_select_data = NULL;

void rofi_view_set_multi_select_handler(RofiViewMultiSelect handler,
                                        void *data) {
  view_multi_select = handler;
  view_multi_select_data = data;
}

/** Internal listener for changes of the typed text, see
 * rofi_view_set_input_changed_callback(). */
static RofiViewInputChanged input_changed_listener = NULL;
static void *input_changed_listener_data = NULL;
/** The typed text input_changed_listener last heard of. */
static char *input_changed_last = NULL;

void rofi_view_set_input_changed_callback(RofiViewInputChanged callback,
                                          void *data) {
  input_changed_listener = callback;
  input_changed_listener_data = data;
  g_free(input_changed_last);
  input_changed_last = NULL;
}

/** Tell input_changed_listener when the typed text is not what it last heard
 * (nothing typed counts as heard at the start). */
static void rofi_view_input_report(RofiViewState *state) {
  if (input_changed_listener == NULL) {
    return;
  }
  const char *input = (state->text != NULL && state->text->text != NULL)
                          ? state->text->text
                          : "";
  if (g_strcmp0(input, input_changed_last != NULL ? input_changed_last : "") ==
      0) {
    return;
  }
  g_free(input_changed_last);
  input_changed_last = g_strdup(input);
  input_changed_listener(state, input, input_changed_listener_data);
}

void rofi_view_set_no_filter(RofiViewState *state, gboolean no_filter) {
  state->no_filter = no_filter;
  state->refilter = TRUE;
}

/** Row hotkeys by mode, see rofi_view_set_hotkeys(). */
static GHashTable *view_hotkeys = NULL;
/** `/` was pressed: type into the filter until it is emptied again. */
static gboolean view_hotkeys_suspended = FALSE;
/** Text was typed since view_hotkeys_suspended was set. */
static gboolean view_hotkeys_typed = FALSE;

void rofi_view_set_hotkeys(const Mode *mode, const RofiViewHotkeys *hotkeys) {
  if (hotkeys != NULL) {
    if (view_hotkeys == NULL) {
      view_hotkeys =
          g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
    }
    g_hash_table_replace(view_hotkeys, (gpointer)mode,
                         g_memdup2(hotkeys, sizeof(*hotkeys)));
  } else if (view_hotkeys != NULL) {
    g_hash_table_remove(view_hotkeys, mode);
    if (g_hash_table_size(view_hotkeys) == 0) {
      g_hash_table_destroy(view_hotkeys);
      view_hotkeys = NULL;
    }
  }
  view_hotkeys_suspended = FALSE;
  view_hotkeys_typed = FALSE;
}

/** Plain keys act while the filter is empty, see
 * rofi_view_set_keys_when_empty(). */
static gboolean view_keys_when_empty = FALSE;
/** `/` started filtering, with nothing typed yet. */
static gboolean view_keys_filtering = FALSE;

void rofi_view_set_keys_when_empty(gboolean on) {
  view_keys_when_empty = on;
  view_keys_filtering = FALSE;
}

gboolean rofi_view_keys_type(const RofiViewState *state) {
  if (!view_keys_when_empty || state == NULL || state->text == NULL) {
    return FALSE;
  }
  const char *input = state->text->text;
  return view_keys_filtering || (input != NULL && input[0] != '\0');
}

/** The hotkeys of the mode the view shows, or NULL. */
static const RofiViewHotkeys *rofi_view_get_hotkeys(RofiViewState *state) {
  if (view_hotkeys == NULL || state == NULL) {
    return NULL;
  }
  return g_hash_table_lookup(view_hotkeys, state->sw);
}

/** A mode's details source, see rofi_view_set_details_source(). */
typedef struct {
  RofiViewDetailsSource source;
  void *data;
} ViewDetailsSource;
/** Details and preview sources by mode. */
static GHashTable *view_details_sources = NULL;
static GHashTable *view_preview_sources = NULL;

static void view_set_source(GHashTable **table, const Mode *mode,
                            RofiViewDetailsSource source, void *data) {
  if (source != NULL) {
    if (*table == NULL) {
      *table =
          g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
    }
    ViewDetailsSource *s = g_new0(ViewDetailsSource, 1);
    s->source = source;
    s->data = data;
    g_hash_table_replace(*table, (gpointer)mode, s);
  } else if (*table != NULL) {
    g_hash_table_remove(*table, mode);
    if (g_hash_table_size(*table) == 0) {
      g_hash_table_destroy(*table);
      *table = NULL;
    }
  }
}

void rofi_view_set_details_source(const Mode *mode,
                                  RofiViewDetailsSource source, void *data) {
  view_set_source(&view_details_sources, mode, source, data);
}

void rofi_view_set_preview_source(const Mode *mode,
                                  RofiViewDetailsSource source, void *data) {
  view_set_source(&view_preview_sources, mode, source, data);
}

/** A mode's rank source, see rofi_view_set_rank_source(). */
typedef struct {
  RofiViewRankSource source;
  void *data;
} ViewRankSource;
/** Rank sources by mode. */
static GHashTable *view_rank_sources = NULL;

void rofi_view_set_rank_source(const Mode *mode, RofiViewRankSource source,
                               void *data) {
  if (source != NULL) {
    if (view_rank_sources == NULL) {
      view_rank_sources =
          g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
    }
    ViewRankSource *r = g_new0(ViewRankSource, 1);
    r->source = source;
    r->data = data;
    g_hash_table_replace(view_rank_sources, (gpointer)mode, r);
  } else if (view_rank_sources != NULL) {
    g_hash_table_remove(view_rank_sources, mode);
    if (g_hash_table_size(view_rank_sources) == 0) {
      g_hash_table_destroy(view_rank_sources);
      view_rank_sources = NULL;
    }
  }
}

/**
 * Order the n rows in line_map by the mode's rank source, if it has one.
 * by_distance: a sorted filtered list, ranked by match distance first.
 *
 * @returns TRUE when the rows were ordered.
 */
static gboolean rofi_view_rank_lines(RofiViewState *state, unsigned int n,
                                     gboolean by_distance) {
  ViewRankSource *r = view_rank_sources
                          ? g_hash_table_lookup(view_rank_sources, state->sw)
                          : NULL;
  if (r == NULL) {
    return FALSE;
  }
  double *rank = g_new0(double, state->num_lines);
  gboolean any = FALSE;
  for (unsigned int i = 0; i < n; i++) {
    unsigned int line = state->line_map[i];
    rank[line] = r->source(line, r->data);
    any = any || rank[line] != 0.0;
  }
  if (any || by_distance) {
    RankSortData d = {.distance = by_distance ? state->distance : NULL,
                      .rank = rank};
    g_qsort_with_data(state->line_map, n, sizeof(int), rank_sort, &d);
  }
  g_free(rank);
  return TRUE;
}

/** Preview commands by mode. */
static GHashTable *view_preview_commands = NULL;

void rofi_view_set_preview_command(const Mode *mode,
                                   const RofiViewPreviewCommand *pc) {
  if (pc != NULL && pc->command != NULL) {
    if (view_preview_commands == NULL) {
      view_preview_commands =
          g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, g_free);
    }
    g_hash_table_replace(view_preview_commands, (gpointer)mode,
                         g_memdup2(pc, sizeof(*pc)));
  } else if (view_preview_commands != NULL) {
    g_hash_table_remove(view_preview_commands, mode);
    if (g_hash_table_size(view_preview_commands) == 0) {
      g_hash_table_destroy(view_preview_commands);
      view_preview_commands = NULL;
    }
  }
}

/** Step sources by mode. */
static GHashTable *view_step_sources = NULL;

void rofi_view_set_step_source(const Mode *mode, RofiViewDetailsSource source,
                               void *data) {
  view_set_source(&view_step_sources, mode, source, data);
}

/**
 * Step the row at listview position pos (up: +step, else -step), if it has
 * a step: report it as kb-custom-19 or kb-custom-18 with the signed step.
 *
 * @returns TRUE when the row steps.
 */
static gboolean rofi_view_step_row(RofiViewState *state, unsigned int pos,
                                   gboolean up) {
  if (view_step_sources == NULL || pos >= state->filtered_lines) {
    return FALSE;
  }
  ViewDetailsSource *s = g_hash_table_lookup(view_step_sources, state->sw);
  if (s == NULL) {
    return FALSE;
  }
  const char *step = s->source(state->line_map[pos], s->data);
  if (step == NULL || *step == '\0') {
    return FALSE;
  }
  // A signed step: "+1"/"-1"; a step given with a sign keeps it flipped.
  const char *mag = (*step == '+' || *step == '-') ? step + 1 : step;
  gboolean neg = (*step == '-') != (!up);
  char *value = g_strdup_printf("%s%s", neg ? "-" : "+", mag);
  listview_set_selected(state->list_view, pos);
  rofi_set_clicked_step(value);
  g_free(value);
  state->selected_line = state->line_map[pos];
  state->retv = MENU_CUSTOM_COMMAND | ((up ? 18 : 17) & MENU_LOWER_MASK);
  state->quit = TRUE;
  return TRUE;
}

/** Left/Right with an empty entry: step the highlighted row. */
static gboolean rofi_view_step_selected(RofiViewState *state, gboolean up) {
  // The entry's own text: the visible text may be the placeholder.
  if (state->text != NULL && state->text->text != NULL &&
      *state->text->text != '\0') {
    return FALSE;
  }
  return rofi_view_step_row(state, listview_get_selected(state->list_view), up);
}

/** The wheel over a row with a step steps it. */
static gboolean listview_wheel_cb(G_GNUC_UNUSED listview *lv,
                                  unsigned int entry, gboolean up,
                                  void *udata) {
  RofiViewState *state = udata;
  return rofi_view_step_row(state, entry, up);
}

/** The value a source table gives for the highlighted row, or NULL. */
static const char *view_source_value(GHashTable *table, RofiViewState *state) {
  if (table == NULL || state->list_view == NULL) {
    return NULL;
  }
  unsigned int selected = listview_get_selected(state->list_view);
  if (selected >= state->filtered_lines) {
    return NULL;
  }
  ViewDetailsSource *s = g_hash_table_lookup(table, state->sw);
  return s ? s->source(state->line_map[selected], s->data) : NULL;
}

/** The preview image: the hovered widget's preview property, else (also when
 * the hovered widget has none) the highlighted row's, else the preview
 * widget's own preview property. */
static const char *rofi_view_preview_name(RofiViewState *state) {
  // The preview widget's own property is the fallback, not a hover image.
  if (state->details_hover != NULL &&
      state->details_hover != WIDGET(state->preview_icon)) {
    const char *name =
        rofi_theme_get_string(state->details_hover, "preview", NULL);
    if (name != NULL) {
      return name;
    }
  }
  const char *name = view_source_value(view_preview_sources, state);
  if (name != NULL || state->preview_icon == NULL) {
    return name;
  }
  return rofi_theme_get_string(WIDGET(state->preview_icon), "preview", NULL);
}

/** Pending redraw for a details change made while drawing. */
static guint details_redraw_source = 0;
/** Set when a panel appeared or went, so the window needs another height. */
static gboolean details_refit = FALSE;

/** Give the window the height its widgets ask for now, when that changed. */
static gboolean rofi_view_refit_height(RofiViewState *state) {
  int height = rofi_view_calculate_window_height(state);
  if (height == state->height) {
    return FALSE;
  }
  state->height = height;
  rofi_view_calculate_window_position(state);
  rofi_view_window_update_size(state);
  return TRUE;
}

static gboolean details_redraw_cb(G_GNUC_UNUSED gpointer data) {
  details_redraw_source = 0;
  // A view covered by another is sized when it is back (it refilters).
  RofiViewState *state = rofi_view_get_active();
  if (details_refit && state != NULL && rofi_view_refit_height(state)) {
    g_debug("Resize based on a panel shown or hidden");
    widget_queue_redraw(WIDGET(state->main_window));
  }
  details_refit = FALSE;
  rofi_view_queue_redraw();
  return G_SOURCE_REMOVE;
}

/** Show or hide a panel (details, preview, preview-text, breadcrumb): use this,
 * not widget_enable(), for one that comes and goes while the menu is open.
 * The window is sized for it in details_redraw_cb(), as this may run while
 * drawing. A change of its content alone does not resize the window. Tested
 * for every panel in test/window-height-test.sh. */
static void rofi_view_show_panel(widget *panel, gboolean show) {
  if (widget_enabled(panel) != show) {
    widget_set_enabled(panel, show);
    details_refit = TRUE;
    if (details_redraw_source == 0) {
      details_redraw_source = g_idle_add(details_redraw_cb, NULL);
    }
  }
}

/** Markup for the details panel: the hovered widget's, else (also when the
 * hovered widget has none) the highlighted row's; NULL for nothing to show. */
static char *rofi_view_details_markup(RofiViewState *state) {
  widget *hover = state->details_hover;
  if (hover != NULL) {
    const char *d = rofi_theme_get_string(hover, "details", NULL);
    if (d != NULL) {
      return g_strdup(d);
    }
    if (g_str_has_prefix(hover->name, "button") &&
        textbox_is_truncated((textbox *)hover)) {
      return textbox_get_markup((textbox *)hover);
    }
    // Nothing of its own: keep showing the highlighted row's details.
  }
  if (state->list_view == NULL || state->filtered_lines == 0) {
    return NULL;
  }
  unsigned int selected = listview_get_selected(state->list_view);
  if (selected >= state->filtered_lines) {
    return NULL;
  }
  const char *d = view_source_value(view_details_sources, state);
  if (d != NULL) {
    return g_strdup(d);
  }
  textbox *row = listview_get_selected_textbox(state->list_view);
  if (row != NULL && textbox_is_truncated(row)) {
    return textbox_get_markup(row);
  }
  return NULL;
}

/** The most outputs kept in a view's preview-text cache. */
#define PREVIEW_TEXT_CACHE_MAX 64

/** Show the preview-text lines from the scroll offset on. */
static void preview_text_show(RofiViewState *state) {
  GString *s = g_string_new(NULL);
  if (state->preview_text_lines != NULL) {
    guint n = g_strv_length(state->preview_text_lines);
    for (guint i = MIN(state->preview_text_offset, n); i < n; i++) {
      if (s->len > 0) {
        g_string_append_c(s, '\n');
      }
      g_string_append(s, state->preview_text_lines[i]);
    }
  }
  textbox_text(state->preview_text_tb, s->str);
  g_string_free(s, TRUE);
  widget_queue_redraw(WIDGET(state->preview_text_box));
  if (details_redraw_source == 0) {
    details_redraw_source = g_idle_add(details_redraw_cb, NULL);
  }
}

/** Show markup (an output from the cache) in the preview-text widget. */
static void preview_text_set(RofiViewState *state, const char *markup) {
  g_strfreev(state->preview_text_lines);
  state->preview_text_lines = g_strsplit(markup, "\n", -1);
  // Drop the empty line after a final newline.
  guint n = g_strv_length(state->preview_text_lines);
  if (n > 1 && state->preview_text_lines[n - 1][0] == '\0') {
    g_free(state->preview_text_lines[n - 1]);
    state->preview_text_lines[n - 1] = NULL;
  }
  state->preview_text_offset = 0;
  preview_text_show(state);
}

/** Turn a command's output into markup, as its mode asks. */
static char *preview_text_markup(const char *output, gsize len, gboolean markup,
                                 gboolean truncated) {
  char *m = NULL;
  if (markup && pango_parse_markup(output, len, 0, NULL, NULL, NULL, NULL)) {
    m = g_strndup(output, len);
  } else {
    m = rofi_ansi_to_markup(output, len);
  }
  if (truncated) {
    char *t = g_strconcat(m, "\n<i>[output cut at 64 KB]</i>", NULL);
    g_free(m);
    m = t;
  }
  return m;
}

static void preview_text_done_cb(const char *output, gsize len,
                                 gboolean truncated, void *data) {
  RofiViewState *state = data;
  state->preview_text_run = NULL;
  const RofiViewPreviewCommand *pc =
      view_preview_commands
          ? g_hash_table_lookup(view_preview_commands, state->sw)
          : NULL;
  char *m =
      preview_text_markup(output, len, pc ? pc->markup : FALSE, truncated);
  if (state->preview_text_cache == NULL) {
    state->preview_text_cache =
        g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
  }
  if (g_hash_table_size(state->preview_text_cache) >= PREVIEW_TEXT_CACHE_MAX) {
    g_hash_table_remove_all(state->preview_text_cache);
  }
  g_hash_table_replace(state->preview_text_cache,
                       g_strdup(state->preview_text_cmd), m);
  preview_text_set(state, m);
}

static gboolean preview_text_timer_cb(gpointer data) {
  RofiViewState *state = data;
  state->preview_text_timer = 0;
  if (state->preview_text_cmd != NULL) {
    state->preview_text_run = preview_command_run(state->preview_text_cmd,
                                                  preview_text_done_cb, state);
  }
  return G_SOURCE_REMOVE;
}

/** Stop the pending and running preview command. */
static void preview_text_stop(RofiViewState *state) {
  if (state->preview_text_timer != 0) {
    g_source_remove(state->preview_text_timer);
    state->preview_text_timer = 0;
  }
  preview_command_cancel(state->preview_text_run);
  state->preview_text_run = NULL;
}

/**
 * Run the preview command of the highlighted row, when it changed: from the
 * cache at once, else after the mode's delay. The old output stays until the
 * new one arrives.
 */
static void rofi_view_preview_text_refresh(RofiViewState *state) {
  if (state->preview_text_tb == NULL) {
    return;
  }
  const RofiViewPreviewCommand *pc =
      view_preview_commands
          ? g_hash_table_lookup(view_preview_commands, state->sw)
          : NULL;
  char *cmd = NULL;
  if (pc != NULL && state->list_view != NULL) {
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      cmd = pc->command(state->line_map[selected],
                        state->text ? state->text->text : "", pc->data);
    }
  }
  if (g_strcmp0(cmd, state->preview_text_cmd) == 0) {
    g_free(cmd);
    return;
  }
  g_free(state->preview_text_cmd);
  state->preview_text_cmd = cmd;
  preview_text_stop(state);
  if (cmd == NULL) {
    g_strfreev(state->preview_text_lines);
    state->preview_text_lines = NULL;
    rofi_view_show_panel(WIDGET(state->preview_text_box), FALSE);
    return;
  }
  rofi_view_show_panel(WIDGET(state->preview_text_box), TRUE);
  const char *cached = state->preview_text_cache
                           ? g_hash_table_lookup(state->preview_text_cache, cmd)
                           : NULL;
  if (cached != NULL) {
    preview_text_set(state, cached);
    return;
  }
  state->preview_text_timer =
      g_timeout_add(pc->delay_ms, preview_text_timer_cb, state);
}

gboolean rofi_view_preview_text_pending(void) {
  RofiViewState *state = rofi_view_get_active();
  return state != NULL &&
         (state->preview_text_timer != 0 || state->preview_text_run != NULL);
}

/** The wheel scrolls the preview-text widget. */
static WidgetTriggerActionResult preview_text_trigger_action(
    G_GNUC_UNUSED widget *wid, MouseBindingMouseDefaultAction action,
    G_GNUC_UNUSED gint x, G_GNUC_UNUSED gint y, void *user_data) {
  RofiViewState *state = user_data;
  if (state->preview_text_lines == NULL) {
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }
  guint n = g_strv_length(state->preview_text_lines);
  switch (action) {
  case MOUSE_SCROLL_UP:
    state->preview_text_offset -= MIN(3u, state->preview_text_offset);
    break;
  case MOUSE_SCROLL_DOWN:
    state->preview_text_offset =
        MIN(state->preview_text_offset + 3, n > 0 ? n - 1 : 0);
    break;
  case MOUSE_CLICK_DOWN:
  case MOUSE_CLICK_UP:
  case MOUSE_DCLICK_DOWN:
  case MOUSE_DCLICK_UP:
  case MOUSE_SECONDARY_DOWN:
  case MOUSE_MIDDLE_DOWN:
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }
  preview_text_show(state);
  return WIDGET_TRIGGER_ACTION_RESULT_HANDLED;
}

/**
 * Bring the details panel up to date. Called on highlight and hover changes
 * and after the rows are drawn (when cut rows are known).
 */
static void rofi_view_details_refresh(RofiViewState *state) {
  if (state == NULL) {
    return;
  }
  rofi_view_preview_text_refresh(state);
  if (state->preview_icon != NULL) {
    const char *name = rofi_view_preview_name(state);
    if (g_strcmp0(name, state->preview_name) != 0) {
      g_free(state->preview_name);
      state->preview_name = g_strdup(name);
      icon_set_filename(state->preview_icon, name);
      // With squared: false another image can have another height.
      details_refit = TRUE;
      rofi_view_show_panel(WIDGET(state->preview_icon),
                           name != NULL || state->preview_keep);
      widget_queue_redraw(WIDGET(state->preview_icon));
      if (details_redraw_source == 0) {
        details_redraw_source = g_idle_add(details_redraw_cb, NULL);
      }
    }
  }
  if (state->details_tb == NULL) {
    return;
  }
  char *markup = rofi_view_details_markup(state);
  if (g_strcmp0(markup, state->details_text) == 0) {
    g_free(markup);
    return;
  }
  g_free(state->details_text);
  state->details_text = markup;
  textbox_text(state->details_tb, markup ? markup : "");
  rofi_view_show_panel(WIDGET(state->details_box),
                       markup != NULL || state->details_keep);
  widget_queue_redraw(WIDGET(state->details_box));
  // This may run while drawing, when a queued redraw would be dropped.
  if (details_redraw_source == 0) {
    details_redraw_source = g_idle_add(details_redraw_cb, NULL);
  }
}

void rofi_view_pointer_leave(RofiViewState *state) {
  if (state != NULL && state->details_hover != NULL) {
    state->details_hover = NULL;
    rofi_view_details_refresh(state);
  }
}

static void listview_drawn_cb(G_GNUC_UNUSED listview *lv, void *udata) {
  rofi_view_details_refresh((RofiViewState *)udata);
}

static gboolean widget_has_action(widget *wid);

/** Breadcrumb paths by mode, see rofi_view_set_breadcrumb(). */
static GHashTable *view_breadcrumbs = NULL;

/** A click on a crumb: report its index and run the breadcrumb's action. */
static WidgetTriggerActionResult
breadcrumb_trigger_action(widget *wid, MouseBindingMouseDefaultAction action,
                          G_GNUC_UNUSED gint x, G_GNUC_UNUSED gint y,
                          void *user_data);

/** Whether widget wid is parent or inside it. */
static gboolean widget_is_inside(const widget *wid, const widget *parent) {
  while (wid != NULL && wid != parent) {
    wid = wid->parent;
  }
  return wid != NULL;
}

/** Rebuild the breadcrumb widget when the shown path changed. */
static void rofi_view_breadcrumb_refresh(RofiViewState *state) {
  if (state == NULL || state->breadcrumb_box == NULL) {
    return;
  }
  char **crumbs = view_breadcrumbs
                      ? g_hash_table_lookup(view_breadcrumbs, state->sw)
                      : NULL;
  if (crumbs != NULL && crumbs[0] == NULL) {
    crumbs = NULL;
  }
  if (crumbs == NULL && state->breadcrumb_shown == NULL) {
    return;
  }
  if (crumbs != NULL && state->breadcrumb_shown != NULL &&
      g_strv_equal((const char *const *)crumbs,
                   (const char *const *)state->breadcrumb_shown)) {
    return;
  }
  g_strfreev(state->breadcrumb_shown);
  state->breadcrumb_shown = g_strdupv(crumbs);
  g_ptr_array_set_size(state->breadcrumb_crumbs, 0);
  // The crumbs are freed: forget one under the pointer.
  if (widget_is_inside(state->details_hover, WIDGET(state->breadcrumb_box))) {
    state->details_hover = NULL;
  }
  if (widget_is_inside(state->mouse.motion_target,
                       WIDGET(state->breadcrumb_box))) {
    state->mouse.motion_target = NULL;
  }
  if (crumbs == NULL) {
    container_replace(state->breadcrumb_box, NULL);
    rofi_view_show_panel(WIDGET(state->breadcrumb_box), FALSE);
  } else {
    box *b = box_create(WIDGET(state->breadcrumb_box), "breadcrumb-box",
                        ROFI_ORIENTATION_HORIZONTAL);
    // Crumbs take clicks when the breadcrumb has an action.
    WidgetType type = widget_has_action(WIDGET(state->breadcrumb_box))
                          ? WIDGET_TYPE_EDITBOX
                          : WIDGET_TYPE_TEXTBOX_TEXT;
    for (unsigned int i = 0; crumbs[i] != NULL; i++) {
      if (i > 0) {
        textbox *sep = textbox_create(
            WIDGET(b), WIDGET_TYPE_TEXTBOX_TEXT, "crumb-separator",
            TB_AUTOWIDTH | TB_AUTOHEIGHT, NORMAL, NULL, 0, 0);
        // " / " unless the theme sets the separator (empty included).
        if (rofi_theme_get_string(WIDGET(sep), "content", NULL) == NULL &&
            rofi_theme_get_string(WIDGET(sep), "str", NULL) == NULL) {
          textbox_text(sep, " / ");
        }
        box_add(b, WIDGET(sep), FALSE);
      }
      textbox *crumb =
          textbox_create(WIDGET(b), type, "crumb", TB_AUTOWIDTH | TB_AUTOHEIGHT,
                         NORMAL, crumbs[i], 0, 0);
      if (crumbs[i + 1] == NULL) {
        widget_set_state(WIDGET(crumb), "selected");
      }
      widget_set_trigger_action_handler(WIDGET(crumb),
                                        breadcrumb_trigger_action, state);
      box_add(b, WIDGET(crumb), FALSE);
      g_ptr_array_add(state->breadcrumb_crumbs, crumb);
    }
    container_replace(state->breadcrumb_box, WIDGET(b));
    rofi_view_show_panel(WIDGET(state->breadcrumb_box), TRUE);
  }
  widget_queue_redraw(WIDGET(state->breadcrumb_box));
  rofi_view_queue_redraw();
}

void rofi_view_set_breadcrumb(const Mode *mode, const char *const *crumbs) {
  if (crumbs != NULL && crumbs[0] != NULL) {
    if (view_breadcrumbs == NULL) {
      view_breadcrumbs = g_hash_table_new_full(
          g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)g_strfreev);
    }
    g_hash_table_replace(view_breadcrumbs, (gpointer)mode,
                         g_strdupv((char **)crumbs));
  } else if (view_breadcrumbs != NULL) {
    g_hash_table_remove(view_breadcrumbs, mode);
  }
  rofi_view_breadcrumb_refresh(rofi_view_get_active());
}

/** The element-hotkey text of a listview row. */
static const char *hotkey_label_callback(unsigned int index, void *udata) {
  RofiViewState *state = (RofiViewState *)udata;
  const RofiViewHotkeys *hk = rofi_view_get_hotkeys(state);
  if (hk == NULL || hk->key_of == NULL || index >= state->filtered_lines) {
    return NULL;
  }
  return hk->key_of(state->line_map[index], hk->data);
}

/**
 * A key typed while the filter is empty: pick the row bound to it.
 *
 * @returns TRUE when the text was used as a hotkey (or `/`), so it is not
 * typed.
 */
static gboolean rofi_view_handle_hotkey(RofiViewState *state,
                                        const char *text) {
  const RofiViewHotkeys *hk = rofi_view_get_hotkeys(state);
  if (hk == NULL || hk->find == NULL) {
    return FALSE;
  }
  // Without an entry widget the filter is always empty.
  const char *input = state->text ? state->text->text : NULL;
  if (input != NULL && input[0] != '\0') {
    return FALSE;
  }
  if (view_hotkeys_suspended) {
    if (!view_hotkeys_typed) {
      return FALSE;
    }
    // The filter was emptied after `/`: hotkeys are back.
    view_hotkeys_suspended = FALSE;
    view_hotkeys_typed = FALSE;
  }
  // One key press, not a paste.
  if (g_utf8_strlen(text, -1) != 1) {
    return FALSE;
  }
  int line = hk->find(text, hk->data);
  if (line < 0) {
    // `/` starts filtering, which needs an entry to type into.
    if (g_strcmp0(text, "/") == 0 && state->text != NULL) {
      view_hotkeys_suspended = TRUE;
      return TRUE;
    }
    return FALSE;
  }
  rofi_view_set_selected_line(state, (unsigned int)line);
  if (hk->accept) {
    rofi_view_trigger_action(state, SCOPE_GLOBAL, ACCEPT_ENTRY);
  }
  rofi_view_queue_redraw();
  return TRUE;
}

/** Set while rofi_view_relayout() refills the new listview: the highlight
 * passes through row 0 on its way back, which is no change to report. */
static gboolean view_relayout_quiet = FALSE;

static void selection_changed_callback(G_GNUC_UNUSED listview *lv,
                                       unsigned int index, void *udata) {
  RofiViewState *state = (RofiViewState *)udata;
  // The highlight moved by other means than a requested selection (keys,
  // mouse): that request is over.
  if (!view_selecting) {
    state->pending_selected_line = UINT32_MAX;
  }
  if (index < state->filtered_lines && !view_relayout_quiet) {
    if (state->previous_line != state->line_map[index]) {
      selection_changed_user_callback(index, state);
      state->previous_line = state->line_map[index];
      if (selection_changed_listener != NULL) {
        selection_changed_listener(state, state->line_map[index],
                                   selection_changed_listener_data);
      }
    }
  }
  rofi_view_details_refresh(state);
  if (state->tb_current_entry) {
    if (index < state->filtered_lines) {
      int fstate = 0;
      char *text = mode_get_display_value(state->sw, state->line_map[index],
                                          &fstate, NULL, TRUE);
      textbox_text(state->tb_current_entry, text);
      g_free(text);
    } else {
      textbox_text(state->tb_current_entry, "");
    }
  }
  if (state->icon_current_entry) {
    if (index < state->filtered_lines) {
      int icon_height =
          widget_get_desired_height(WIDGET(state->icon_current_entry),
                                    WIDGET(state->icon_current_entry)->w);
      cairo_surface_t *surf_icon =
          mode_get_icon(state->sw, state->line_map[index], icon_height);
      icon_set_surface(state->icon_current_entry, surf_icon);
    } else {
      icon_set_surface(state->icon_current_entry, NULL);
    }
  }
}
static void update_callback(textbox *t, icon *ico, unsigned int index,
                            void *udata, TextBoxFontType *type, gboolean full) {
  RofiViewState *state = (RofiViewState *)udata;
  if (full) {
    GList *add_list = NULL;
    int fstate = 0;
    char *text = mode_get_display_value(state->sw, state->line_map[index],
                                        &fstate, &add_list, TRUE);
    (*type) |= fstate;

    if (ico) {
      int icon_height = widget_get_desired_height(WIDGET(ico), WIDGET(ico)->w);
      cairo_surface_t *surf_icon =
          mode_get_icon(state->sw, state->line_map[index], icon_height);
      icon_set_surface(ico, surf_icon);
    }
    if (t) {
      // TODO needed for markup.
      textbox_font(t, *type);
      // Move into list view.
      textbox_text(t, text);
      PangoAttrList *list = textbox_get_pango_attributes(t);
      if (list != NULL) {
        pango_attr_list_ref(list);
      } else {
        list = pango_attr_list_new();
      }

      if (state->tokens) {
        RofiHighlightColorStyle th = {ROFI_HL_BOLD | ROFI_HL_UNDERLINE,
                                      {0.0, 0.0, 0.0, 0.0}};
        th = rofi_theme_get_highlight(WIDGET(t), "highlight", th);
        helper_token_match_get_pango_attr(th, state->tokens,
                                          textbox_get_visible_text(t), list);
      }
      for (GList *iter = g_list_first(add_list); iter != NULL;
           iter = g_list_next(iter)) {
        pango_attr_list_insert(list, (PangoAttribute *)(iter->data));
      }
      textbox_set_pango_attributes(t, list);
      pango_attr_list_unref(list);
    }

    g_list_free(add_list);
    g_free(text);
  } else {
    // Never called.
    int fstate = 0;
    mode_get_display_value(state->sw, state->line_map[index], &fstate, NULL,
                           FALSE);
    (*type) |= fstate;
    // TODO needed for markup.
    textbox_font(t, *type);
  }
}
static void page_changed_callback(void) {
  rofi_view_workers_finalize();
  rofi_view_workers_initialize();
}

static void _rofi_view_reload_row(RofiViewState *state) {
  g_free(state->line_map);
  g_free(state->distance);
  state->num_lines = mode_get_num_entries(state->sw);
  state->line_map = g_malloc0_n(state->num_lines, sizeof(unsigned int));
  state->distance = g_malloc0_n(state->num_lines, sizeof(int));
  listview_set_max_lines(state->list_view, state->num_lines);
  rofi_view_reload_message_bar(state);
}

static gboolean rofi_view_refilter_real(RofiViewState *state) {
  CacheState.refilter_timeout = 0;
  CacheState.refilter_timeout_count = 0;
  if (state->sw == NULL) {
    return G_SOURCE_REMOVE;
  }
  GTimer *timer = g_timer_new();
  TICK_N("Filter start");
  gboolean reloaded = FALSE;
  if (state->reload) {
    _rofi_view_reload_row(state);
    state->reload = FALSE;
    reloaded = TRUE;
  }
  TICK_N("Filter reload rows");
  if (state->tokens) {
    helper_tokenize_free(state->tokens);
    state->tokens = NULL;
  }
  TICK_N("Filter tokenize");
  if (state->text && strlen(state->text->text) > 0 && !state->no_filter) {

    listview_set_filtered(state->list_view, TRUE);
    unsigned int j = 0;
    gchar *pattern = mode_preprocess_input(state->sw, state->text->text);
    glong plen = pattern ? g_utf8_strlen(pattern, -1) : 0;
    state->case_sensitive = parse_case_sensitivity(state->text->text);
    state->tokens = helper_tokenize(pattern, state->case_sensitive);

    if (config.case_smart && state->case_indicator) {
      textbox_text(state->case_indicator, get_matching_state(state));
    }
    /**
     * On long lists it can be beneficial to parallelize.
     * If number of threads is 1, no thread is spawn.
     * If number of threads > 1 and there are enough (> 1000) items, spawn jobs
     * for the thread pool. For large lists with 8 threads I see a factor three
     * speedup of the whole function.
     */
    unsigned int nt = MAX(1, state->num_lines / 500);
    // Limit the number of jobs, it could cause stack overflow if we don´t
    // limit.
    nt = MIN(nt, config.threads * 4);
    thread_state_view states[nt];
    GCond cond;
    GMutex mutex;
    g_mutex_init(&mutex);
    g_cond_init(&cond);
    unsigned int count = nt;
    unsigned int steps = (state->num_lines + nt) / nt;
    for (unsigned int i = 0; i < nt; i++) {
      states[i].state = state;
      states[i].start = i * steps;
      states[i].stop = MIN(state->num_lines, (i + 1) * steps);
      states[i].count = 0;
      states[i].cond = &cond;
      states[i].mutex = &mutex;
      states[i].acount = &count;
      states[i].plen = plen;
      states[i].pattern = pattern;
      states[i].st.callback = filter_elements;
      states[i].st.free = NULL;
      states[i].st.priority = G_PRIORITY_HIGH;
      if (i > 0) {
        g_thread_pool_push(tpool, &states[i], NULL);
      }
    }
    // Run one in this thread.
    rofi_view_call_thread(&states[0], NULL);
    // No need to do this with only one thread.
    if (nt > 1) {
      g_mutex_lock(&mutex);
      while (count > 0) {
        g_cond_wait(&cond, &mutex);
      }
      g_mutex_unlock(&mutex);
    }
    g_cond_clear(&cond);
    g_mutex_clear(&mutex);
    for (unsigned int i = 0; i < nt; i++) {
      if (j != states[i].start) {
        memmove(&(state->line_map[j]), &(state->line_map[states[i].start]),
                sizeof(unsigned int) * (states[i].count));
      }
      j += states[i].count;
    }
    if (rofi_view_rank_lines(state, j, config.sort)) {
      // Ranked (and sorted) by the mode.
    } else if (config.sort) {
      // fzf-v2 and prefix break ties by input position (prefix: that is
      // the order within each group).
      if (config.sorting_method_enum == SORT_FZF_V2 ||
          config.sorting_method_enum == SORT_PREFIX) {
        g_qsort_with_data(state->line_map, j, sizeof(int), fzf_v2_sort,
                          state->distance);
      } else {
        g_qsort_with_data(state->line_map, j, sizeof(int), lev_sort,
                          state->distance);
      }
    }

    // Cleanup + bookkeeping.
    state->filtered_lines = j;
    g_free(pattern);

    double elapsed = g_timer_elapsed(timer, NULL);

    CacheState.max_refilter_time = elapsed;
  } else {
    listview_set_filtered(state->list_view, FALSE);
    for (unsigned int i = 0; i < state->num_lines; i++) {
      state->line_map[i] = i;
    }
    state->filtered_lines = state->num_lines;
    rofi_view_rank_lines(state, state->num_lines, FALSE);
  }
  TICK_N("Filter matching done");
  view_selecting = TRUE;
  listview_set_num_elements(state->list_view, state->filtered_lines);
  view_selecting = FALSE;

  // A selection rofi_view_set_selected_line() could not make yet: apply it
  // once these rows hold the line, before the first frame with them is
  // drawn. A reload without the line drops it; a plain refilter without it
  // (the line filtered out) keeps it; the user moving the highlight drops it.
  if (state->pending_selected_line != UINT32_MAX) {
    unsigned int pending = state->pending_selected_line;
    if (rofi_view_select_line(state, pending)) {
      state->selected_line = pending;
      state->pending_selected_line = UINT32_MAX;
    } else if (reloaded) {
      state->pending_selected_line = UINT32_MAX;
    }
  }

  if (state->tb_filtered_rows) {
    char *r = g_strdup_printf("%u", state->filtered_lines);
    textbox_text(state->tb_filtered_rows, r);
    g_free(r);
  }
  if (state->tb_total_rows) {
    char *r = g_strdup_printf("%u", state->num_lines);
    textbox_text(state->tb_total_rows, r);
    g_free(r);
  }
  TICK_N("Update filter lines");
  rofi_view_input_report(state);

  if (config.auto_select == TRUE && state->filtered_lines == 1 &&
      state->num_lines > 1) {
    (state->selected_line) =
        state->line_map[listview_get_selected(state->list_view)];
    state->retv = MENU_OK;
    state->quit = TRUE;
  }

  // Size the window.
  if (rofi_view_refit_height(state)) {
    g_debug("Resize based on re-filter");
  }
  TICK_N("Filter resize window based on window ");
  state->refilter = FALSE;
  TICK_N("Filter done");
  // The preview command follows the filter ({q}) and the rows, even when the
  // listview is not drawn.
  rofi_view_preview_text_refresh(state);
  rofi_view_update(state, TRUE);

  g_timer_destroy(timer);
  return G_SOURCE_REMOVE;
}
void rofi_view_refilter(RofiViewState *state) {
  CacheState.refilter_timeout_count++;
  if (CacheState.refilter_timeout != 0) {

    g_source_remove(CacheState.refilter_timeout);
    CacheState.refilter_timeout = 0;
  }
  if (CacheState.max_refilter_time > (config.refilter_timeout_limit / 1000.0) &&
      state->text && strlen(state->text->text) > 0 &&
      CacheState.refilter_timeout_count < 25) {
    if (CacheState.delayed_mode == FALSE) {
      g_warning(
          "Filtering took %f seconds ( %f ), switching to delayed filter\n",
          CacheState.max_refilter_time, config.refilter_timeout_limit / 1000.0);
      CacheState.delayed_mode = TRUE;
    }
    CacheState.refilter_timeout =
        g_timeout_add(200, (GSourceFunc)rofi_view_refilter_real, state);
  } else {
    if (CacheState.delayed_mode == TRUE && state->text &&
        strlen(state->text->text) > 0 &&
        CacheState.refilter_timeout_count < 25) {
      g_warning(
          "Filtering took %f seconds , switching back to instant filter\n",
          CacheState.max_refilter_time);
      CacheState.delayed_mode = FALSE;
    }
    rofi_view_refilter_real(state);
  }
}
static void rofi_view_refilter_force(RofiViewState *state) {
  if (CacheState.refilter_timeout != 0) {
    g_source_remove(CacheState.refilter_timeout);
    CacheState.refilter_timeout = 0;
  }
  if (state->refilter) {
    rofi_view_refilter_real(state);
  }
}

void rofi_view_restart_list(RofiViewState *state) {
  if (state == NULL) {
    return;
  }
  // A selection asked for in the old rows is not meant for the new ones.
  state->pending_selected_line = UINT32_MAX;
  listview_restart(state->list_view);
}

int rofi_view_limit_height(const RofiViewState *state, int height) {
  int monitor = 0;
  rofi_view_get_current_monitor(NULL, &monitor);
  if (config.max_window_height == 0 || monitor <= 0) {
    return height;
  }
  int limit = (gint64)monitor * MIN(100u, config.max_window_height) / 100;
  if (height <= limit) {
    return height;
  }
  int row =
      listview_get_element_pitch(state->list_view, ROFI_ORIENTATION_VERTICAL);
  if (row > 0) {
    int whole = height - (height - limit + row - 1) / row * row;
    if (whole > limit / 2) {
      return whole;
    }
  }
  return limit;
}

void rofi_view_reload_now(RofiViewState *state) {
  if (state == NULL) {
    return;
  }
  state->reload = TRUE;
  state->refilter = TRUE;
  rofi_view_refilter_force(state);
}
/**
 * @param state The Menu Handle
 *
 * Check if a finalize function is set, and if sets executes it.
 */
void process_result(RofiViewState *state);
void rofi_view_finalize(RofiViewState *state) {
  if (state && state->finalize != NULL) {
    state->finalize(state);
  }
}

/**
 * This function should be called when the input of the entry is changed.
 * TODO: Evaluate if this needs to be a 'signal' on textbox?
 */
static void rofi_view_input_changed(void) {
  rofi_view_take_action("inputchange");

  RofiViewState *state = current_active_menu;
  if (CacheState.entry_history_enable && state) {
    if (CacheState.entry_history[CacheState.entry_history_index].string !=
        NULL) {
      g_free(CacheState.entry_history[CacheState.entry_history_index].string);
    }
    CacheState.entry_history[CacheState.entry_history_index].string =
        textbox_get_text(state->text);
    CacheState.entry_history[CacheState.entry_history_index].index =
        textbox_get_cursor(state->text);
  }
}

#ifdef ENABLE_WAYLAND
static void rofi_view_clipboard_callback(const char *clipboard_data,
                                         G_GNUC_UNUSED void *user_data) {
  RofiViewState *state = rofi_view_get_active();
  if (clipboard_data != NULL) {
    if (state != NULL) {
      rofi_view_handle_text(state, clipboard_data);
    }
  }
}
#endif

static void rofi_view_trigger_global_action(KeyBindingAction action) {
  RofiViewState *state = rofi_view_get_active();
  switch (action) {
  // Handling of paste
  case PASTE_PRIMARY:
#ifdef ENABLE_XCB
    if (config.backend == DISPLAY_XCB) {
      xcb_convert_selection(xcb->connection, CacheState.main_window,
                            XCB_ATOM_PRIMARY, xcb->ewmh.UTF8_STRING,
                            xcb->ewmh.UTF8_STRING, XCB_CURRENT_TIME);
      xcb_flush(xcb->connection);
    }
#endif
#ifdef ENABLE_WAYLAND
    if (config.backend == DISPLAY_WAYLAND) {
      display_get_clipboard_data(CLIPBOARD_PRIMARY,
                                 rofi_view_clipboard_callback, NULL);
    }
#endif
    break;
  case PASTE_SECONDARY:
#ifdef ENABLE_XCB
    if (config.backend == DISPLAY_XCB) {
      xcb_convert_selection(xcb->connection, CacheState.main_window,
                            netatoms[CLIPBOARD], xcb->ewmh.UTF8_STRING,
                            xcb->ewmh.UTF8_STRING, XCB_CURRENT_TIME);
      xcb_flush(xcb->connection);
    }
#endif
#ifdef ENABLE_WAYLAND
    if (config.backend == DISPLAY_WAYLAND) {
      display_get_clipboard_data(CLIPBOARD_DEFAULT,
                                 rofi_view_clipboard_callback, NULL);
    }
#endif
    break;
  case COPY_SECONDARY: {
    char *data = NULL;
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      data = mode_get_completion(state->sw, state->line_map[selected]);
    } else if (state->text && state->text->text) {
      data = g_strdup(state->text->text);
    }
    if (data) {
#ifdef ENABLE_XCB
      if (config.backend == DISPLAY_XCB) {
        xcb_stuff_set_clipboard(data);
        xcb_set_selection_owner(xcb->connection, CacheState.main_window,
                                netatoms[CLIPBOARD], XCB_CURRENT_TIME);
        xcb_flush(xcb->connection);
      }
#endif
#ifdef ENABLE_WAYLAND
      if (config.backend == DISPLAY_WAYLAND) {
        display_set_clipboard_data(data);
      }
#endif
    }
  } break;
  case SCREENSHOT:
    rofi_capture_screenshot();
    break;
  case CHANGE_ELLIPSIZE:
    if (state->list_view) {
      listview_toggle_ellipsizing(state->list_view);
    }
    break;
  case TOGGLE_SORT:
    if (state->case_indicator != NULL) {
      config.sort = !config.sort;
      state->refilter = TRUE;
      textbox_text(state->case_indicator, get_matching_state(state));
    }
    break;
  case MODE_PREVIOUS:
    state->retv = MENU_PREVIOUS;
    (state->selected_line) = 0;
    state->quit = TRUE;
    break;
  // Menu navigation.
  case MODE_NEXT:
    state->retv = MENU_NEXT;
    (state->selected_line) = 0;
    state->quit = TRUE;
    break;
  case MODE_COMPLETE: {
    unsigned int selected = listview_get_selected(state->list_view);
    state->selected_line = UINT32_MAX;
    if (selected < state->filtered_lines) {
      state->selected_line = state->line_map[selected];
    }
    state->retv = MENU_COMPLETE;
    state->quit = TRUE;
    break;
  }
  // Toggle case sensitivity.
  case TOGGLE_CASE_SENSITIVITY:
    if (state->case_indicator != NULL) {
      config.case_sensitive = !config.case_sensitive;
      (state->selected_line) = 0;
      state->refilter = TRUE;
      textbox_text(state->case_indicator, get_matching_state(state));
    }
    break;
  // Special delete entry command.
  case DELETE_ENTRY: {
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      (state->selected_line) = state->line_map[selected];
      state->retv = MENU_ENTRY_DELETE;
      state->quit = TRUE;
    }
    break;
  }
  case SELECT_ELEMENT_1:
  case SELECT_ELEMENT_2:
  case SELECT_ELEMENT_3:
  case SELECT_ELEMENT_4:
  case SELECT_ELEMENT_5:
  case SELECT_ELEMENT_6:
  case SELECT_ELEMENT_7:
  case SELECT_ELEMENT_8:
  case SELECT_ELEMENT_9:
  case SELECT_ELEMENT_10: {
    unsigned int index = action - SELECT_ELEMENT_1;
    if (index < state->filtered_lines) {
      state->selected_line = state->line_map[index];
      state->retv = MENU_OK;
      state->quit = TRUE;
    }
    break;
  }
  case SELECT_ALL:
  case SELECT_NONE:
  case SELECT_INVERT:
    if (view_multi_select != NULL && state->list_view != NULL) {
      RofiViewSelectAction what = (action == SELECT_ALL) ? ROFI_VIEW_SELECT_ALL
                                  : (action == SELECT_NONE)
                                      ? ROFI_VIEW_SELECT_NONE
                                      : ROFI_VIEW_SELECT_INVERT;
      view_multi_select(state, what, state->line_map, state->filtered_lines,
                        view_multi_select_data);
      // The rows show their mark: draw them again.
      state->refilter = TRUE;
      rofi_view_queue_redraw();
    }
    break;
  case CUSTOM_1:
  case CUSTOM_2:
  case CUSTOM_3:
  case CUSTOM_4:
  case CUSTOM_5:
  case CUSTOM_6:
  case CUSTOM_7:
  case CUSTOM_8:
  case CUSTOM_9:
  case CUSTOM_10:
  case CUSTOM_11:
  case CUSTOM_12:
  case CUSTOM_13:
  case CUSTOM_14:
  case CUSTOM_15:
  case CUSTOM_16:
  case CUSTOM_17:
  case CUSTOM_18:
  case CUSTOM_19:
  case CUSTOM_20:
  case CUSTOM_21:
  case CUSTOM_22:
  case CUSTOM_23:
  case CUSTOM_24:
  case CUSTOM_25:
  case CUSTOM_26:
  case CUSTOM_27:
  case CUSTOM_28:
  case CUSTOM_29:
  case CUSTOM_30: {
    state->selected_line = UINT32_MAX;
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      (state->selected_line) = state->line_map[selected];
    }
    state->retv = MENU_CUSTOM_COMMAND | ((action - CUSTOM_1) & MENU_LOWER_MASK);
    state->quit = TRUE;
    break;
  }
  // If you add a binding here, make sure to add it to
  // rofi_view_keyboard_navigation too
  case CANCEL:
    // Back from filtering to the keys (-keys-when-empty).
    if (rofi_view_keys_type(state)) {
      view_keys_filtering = FALSE;
      if (state->text->text[0] != '\0') {
        textbox_text(state->text, "");
        state->refilter = TRUE;
        rofi_view_input_changed();
      }
      break;
    }
    state->retv = MENU_CANCEL;
    state->quit = TRUE;
    break;
  case ELEMENT_NEXT:
    listview_nav_next(state->list_view);
    break;
  case ELEMENT_PREV:
    listview_nav_prev(state->list_view);
    break;
  case ROW_UP:
    listview_nav_up(state->list_view);
    break;
  case ROW_TAB:
    rofi_view_nav_row_tab(state);
    break;
  case ROW_DOWN:
    listview_nav_down(state->list_view);
    break;
  case ROW_LEFT:
    listview_nav_left(state->list_view);
    break;
  case ROW_RIGHT:
    listview_nav_right(state->list_view);
    break;
  case PAGE_PREV:
    listview_nav_page_prev(state->list_view);
    break;
  case PAGE_NEXT:
    listview_nav_page_next(state->list_view);
    break;
  case ROW_FIRST:
    rofi_view_nav_first(state);
    break;
  case ROW_LAST:
    rofi_view_nav_last(state);
    break;
  case ROW_SELECT:
    rofi_view_nav_row_select(state);
    break;
  // If you add a binding here, make sure to add it to textbox_keybinding too
  case MOVE_CHAR_BACK: {
    if (rofi_view_step_selected(state, FALSE)) {
      break;
    }
    if (textbox_keybinding(state->text, action) == 0) {
      listview_nav_left(state->list_view);
    }
    break;
  }
  case MOVE_CHAR_FORWARD: {
    if (rofi_view_step_selected(state, TRUE)) {
      break;
    }
    if (textbox_keybinding(state->text, action) == 0) {
      listview_nav_right(state->list_view);
    }
    break;
  }
  case CLEAR_LINE:
  case MOVE_FRONT:
  case MOVE_END:
  case REMOVE_TO_EOL:
  case REMOVE_TO_SOL:
  case TRANSPOSE_CHARS:
  case REMOVE_WORD_BACK:
  case REMOVE_WORD_FORWARD:
  case REMOVE_CHAR_FORWARD:
  case MOVE_WORD_BACK:
  case MOVE_WORD_FORWARD:
  case REMOVE_CHAR_BACK: {
    int rc = textbox_keybinding(state->text, action);
    if (rc == 1) {
      // Entry changed.
      state->refilter = TRUE;
      rofi_view_input_changed();
    } else if (rc == 2) {
      // Movement.
    }
    break;
  }
  case ACCEPT_ALT: {
    rofi_view_refilter_force(state);
    unsigned int selected = listview_get_selected(state->list_view);
    state->selected_line = UINT32_MAX;
    if (selected < state->filtered_lines) {
      (state->selected_line) = state->line_map[selected];
      state->retv = MENU_OK;
    } else {
      // Nothing entered and nothing selected.
      state->retv = MENU_CUSTOM_INPUT;
    }
    state->retv |= MENU_CUSTOM_ACTION;
    state->quit = TRUE;
    break;
  }
  case ACCEPT_CUSTOM: {
    rofi_view_refilter_force(state);
    state->selected_line = UINT32_MAX;
    state->retv = MENU_CUSTOM_INPUT;
    state->quit = TRUE;
    break;
  }
  case ACCEPT_CUSTOM_ALT: {
    rofi_view_refilter_force(state);
    state->selected_line = UINT32_MAX;
    state->retv = MENU_CUSTOM_INPUT | MENU_CUSTOM_ACTION;
    state->quit = TRUE;
    break;
  }
  case ACCEPT_ENTRY: {
    rofi_view_refilter_force(state);
    // If a valid item is selected, return that..
    unsigned int selected = listview_get_selected(state->list_view);
    state->selected_line = UINT32_MAX;
    if (selected < state->filtered_lines) {
      (state->selected_line) = state->line_map[selected];
      state->retv = MENU_OK;
    } else {
      // Nothing entered and nothing selected.
      state->retv = MENU_CUSTOM_INPUT;
    }
    state->quit = TRUE;
    break;
  }
  case ENTRY_HISTORY_DOWN: {
    if (CacheState.entry_history_enable && state->text) {
      CacheState.entry_history[CacheState.entry_history_index].index =
          textbox_get_cursor(state->text);
      if (CacheState.entry_history_index > 0) {
        CacheState.entry_history_index--;
      }
      if (state->text) {
        textbox_text(
            state->text,
            CacheState.entry_history[CacheState.entry_history_index].string);
        textbox_cursor(
            state->text,
            CacheState.entry_history[CacheState.entry_history_index].index);
        state->refilter = TRUE;
      }
    }
    break;
  }
  case ENTRY_HISTORY_UP: {
    if (CacheState.entry_history_enable && state->text) {
      if (CacheState.entry_history[CacheState.entry_history_index].string !=
          NULL) {
        g_free(CacheState.entry_history[CacheState.entry_history_index].string);
      }
      CacheState.entry_history[CacheState.entry_history_index].string =
          textbox_get_text(state->text);
      CacheState.entry_history[CacheState.entry_history_index].index =
          textbox_get_cursor(state->text);
      // Don't create up if current is empty.
      if (strlen(
              CacheState.entry_history[CacheState.entry_history_index].string) >
          0) {
        CacheState.entry_history_index++;
        if (CacheState.entry_history_index >= CacheState.entry_history_length) {
          CacheState.entry_history =
              g_realloc(CacheState.entry_history,
                        sizeof(EntryHistoryIndex) *
                            (CacheState.entry_history_length + 1));
          CacheState.entry_history[CacheState.entry_history_length].string =
              g_strdup("");
          CacheState.entry_history[CacheState.entry_history_length].index = 0;
          CacheState.entry_history_length++;
        }
      }
      textbox_text(
          state->text,
          CacheState.entry_history[CacheState.entry_history_index].string);
      textbox_cursor(
          state->text,
          CacheState.entry_history[CacheState.entry_history_index].index);
      state->refilter = TRUE;
    }
    break;
  }
  case MATCHER_UP:
    helper_select_next_matching_mode();
    rofi_view_refilter(state);
    rofi_view_set_overlay_timeout(state, helper_get_matching_mode_str());
    break;
  case MATCHER_DOWN:
    helper_select_previous_matching_mode();
    rofi_view_refilter(state);
    rofi_view_set_overlay_timeout(state, helper_get_matching_mode_str());
    break;
  }
}

gboolean rofi_view_check_action(RofiViewState *state, BindingsScope scope,
                                guint action) {
  switch (scope) {
  case SCOPE_GLOBAL:
    return TRUE;
  case SCOPE_MOUSE_LISTVIEW:
  case SCOPE_MOUSE_LISTVIEW_ELEMENT:
  case SCOPE_MOUSE_EDITBOX:
  case SCOPE_MOUSE_SCROLLBAR:
  case SCOPE_MOUSE_MODE_SWITCHER: {
    gint x = state->mouse.x, y = state->mouse.y;
    widget *target = widget_find_mouse_target(WIDGET(state->main_window),
                                              (WidgetType)scope, x, y);
    if (target == NULL) {
      return FALSE;
    }
    widget_xy_to_relative(target, &x, &y);
    switch (widget_check_action(target, action, x, y)) {
    case WIDGET_TRIGGER_ACTION_RESULT_IGNORED:
      return FALSE;
    case WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_END:
    case WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_BEGIN:
    case WIDGET_TRIGGER_ACTION_RESULT_HANDLED:
      return TRUE;
    }
    break;
  }
  }
  return FALSE;
}

void rofi_view_trigger_action(RofiViewState *state, BindingsScope scope,
                              guint action) {
  rofi_view_set_user_timeout(NULL);
  // Keys and other clicks: the last progressbar click no longer applies.
  rofi_set_clicked_value(-1.0);
  switch (scope) {
  case SCOPE_GLOBAL:
    rofi_view_trigger_global_action(action);
    return;
  case SCOPE_MOUSE_LISTVIEW:
  case SCOPE_MOUSE_LISTVIEW_ELEMENT:
  case SCOPE_MOUSE_EDITBOX:
  case SCOPE_MOUSE_SCROLLBAR:
  case SCOPE_MOUSE_MODE_SWITCHER: {
    gint x = state->mouse.x, y = state->mouse.y;
    // If we already captured a motion, always forward action to this widget.
    widget *target = state->mouse.motion_target;
    // If we have not a previous captured motion, lookup widget.
    if (target == NULL) {
      target = widget_find_mouse_target(WIDGET(state->main_window),
                                        (WidgetType)scope, x, y);
    }
    if (target == NULL) {
      return;
    }
    widget_xy_to_relative(target, &x, &y);
    switch (widget_trigger_action(target, action, x, y)) {
    case WIDGET_TRIGGER_ACTION_RESULT_IGNORED:
      return;
    case WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_END:
      target = NULL;
      rofi_fallthrough;
    case WIDGET_TRIGGER_ACTION_RESULT_GRAB_MOTION_BEGIN:
      state->mouse.motion_target = target;
      rofi_fallthrough;
    case WIDGET_TRIGGER_ACTION_RESULT_HANDLED:
      return;
    }
    break;
  }
  }
}

void rofi_view_handle_text(RofiViewState *state, const char *text) {
  if (state == NULL) {
    return;
  }
  // Row hotkeys work in layouts without an entry too.
  if (rofi_view_handle_hotkey(state, text) || state->text == NULL) {
    return;
  }
  if (view_keys_when_empty && g_utf8_strlen(text, -1) == 1 &&
      !rofi_view_keys_type(state)) {
    // `/` starts filtering; a key bound to nothing does nothing.
    view_keys_filtering = g_strcmp0(text, "/") == 0;
    return;
  }
  view_keys_filtering = FALSE;
  if (view_hotkeys_suspended) {
    view_hotkeys_typed = TRUE;
  }
  if (textbox_append_text(state->text, text, strlen(text))) {
    state->refilter = TRUE;
    rofi_view_input_changed();
  }
}

#if 0
static X11CursorType rofi_cursor_type_to_x11_cursor_type ( RofiCursorType type )
{
    switch ( type )
    {
    case ROFI_CURSOR_DEFAULT:
        return CURSOR_DEFAULT;

    case ROFI_CURSOR_POINTER:
        return CURSOR_POINTER;

    case ROFI_CURSOR_TEXT:
        return CURSOR_TEXT;
    }

    return CURSOR_DEFAULT;
}
#endif

static RofiCursorType rofi_view_resolve_cursor(RofiViewState *state, gint x,
                                               gint y) {
  widget *target = widget_find_mouse_target(WIDGET(state->main_window),
                                            WIDGET_TYPE_UNKNOWN, x, y);

  return target != NULL ? target->cursor_type : ROFI_CURSOR_DEFAULT;
}

void rofi_view_handle_mouse_motion(RofiViewState *state, gint x, gint y,
                                   gboolean find_mouse_target) {
  state->mouse.x = x;
  state->mouse.y = y;

  RofiCursorType cursor_type = rofi_view_resolve_cursor(state, x, y);

  rofi_view_set_cursor(cursor_type);

  if (state->details_tb != NULL || state->preview_icon != NULL) {
    // Buttons and icons under the pointer feed the details panel.
    widget *hover = widget_find_mouse_target(WIDGET(state->main_window),
                                             WIDGET_TYPE_EDITBOX, x, y);
    if (hover != NULL && hover == WIDGET(state->text)) {
      hover = NULL;
    }
    if (hover != state->details_hover) {
      state->details_hover = hover;
      rofi_view_details_refresh(state);
    }
  }

  if (find_mouse_target) {
    widget *target = widget_find_mouse_target(
        WIDGET(state->main_window), WIDGET_TYPE_LISTVIEW_ELEMENT, x, y);

    if (target != NULL) {
      state->mouse.motion_target = target;
    }
  }

  if (state->mouse.motion_target != NULL) {
    widget_xy_to_relative(state->mouse.motion_target, &x, &y);
    widget_motion_notify(state->mouse.motion_target, x, y);

    if (find_mouse_target) {
      state->mouse.motion_target = NULL;
    }
  }
}

/** -on-menu-closed: build its command for a menu that was left with an
 * accept, custom input, a kb-custom key or cancel (not a mode switch). */
static void rofi_view_record_closed(RofiViewState *state) {
  if (config.on_menu_closed == NULL) {
    return;
  }
  MenuReturn retv = state->retv;
  char *result = NULL;
  if (retv & MENU_CUSTOM_COMMAND) {
    result = g_strdup_printf("kb-custom-%u", (retv & MENU_LOWER_MASK) + 1);
  } else if (retv & MENU_CUSTOM_INPUT) {
    result = g_strdup("custom");
  } else if (retv & MENU_OK) {
    result = g_strdup("accept");
  } else if (retv & MENU_CANCEL) {
    result = g_strdup("cancel");
  } else {
    return;
  }
  const char *input = (state->text != NULL && state->text->text != NULL)
                          ? state->text->text
                          : "";
  // {entry}: the highlighted row (accept, kb-custom), the typed text (custom
  // input, or a kb-custom key with no row), nothing on cancel.
  char *entry = NULL;
  if ((retv & (MENU_OK | MENU_CUSTOM_COMMAND)) && !(retv & MENU_CUSTOM_INPUT) &&
      state->list_view != NULL) {
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      int fstate = 0;
      entry = mode_get_display_value(state->sw, state->line_map[selected],
                                     &fstate, NULL, TRUE);
    }
  }
  if (entry == NULL && !(retv & MENU_CANCEL)) {
    entry = g_strdup(input);
  }
  g_strfreev(view_closed_argv);
  view_closed_argv = NULL;
  int argc = 0;
  helper_parse_setup_args(config.on_menu_closed, &view_closed_argv, &argc,
                          "{entry}", entry != NULL ? entry : "", "{input}",
                          input, "{result}", result, (char *)0);
  g_free(entry);
  g_free(result);
}

char **rofi_view_take_closed_command(void) {
  if (view_closed_argv == NULL && config.on_menu_closed != NULL &&
      g_shell_parse_argv(config.on_menu_closed, NULL, NULL, NULL)) {
    // Closed some other way (a signal, the control socket's close, stdout's
    // reader gone): as cancelled.
    int argc = 0;
    helper_parse_setup_args(config.on_menu_closed, &view_closed_argv, &argc,
                            "{entry}", "", "{input}", "", "{result}", "cancel",
                            (char *)0);
  }
  char **argv = view_closed_argv;
  view_closed_argv = NULL;
  return argv;
}

static void rofi_quit_user_callback(RofiViewState *state) {
  // An error dialog over a menu says nothing about how the menu was left.
  if (state->sw != NULL ||
      (view_closed_argv == NULL && g_queue_is_empty(&(CacheState.views)))) {
    rofi_view_record_closed(state);
  }
  if (state->retv & (MENU_OK | MENU_CUSTOM_INPUT)) {
    if (config.on_entry_accepted == NULL)
      return;
    // {input}: the filter text; {entry}: the row accepted, or that text when
    // it was accepted as custom input.
    const char *input = (state->text != NULL && state->text->text != NULL)
                            ? state->text->text
                            : "";
    char *text = NULL;
    if (state->retv & MENU_OK) {
      int fstate = 0;
      unsigned int selected = listview_get_selected(state->list_view);
      if (selected >= state->filtered_lines)
        return;
      text = mode_get_display_value(state->sw, state->line_map[selected],
                                    &fstate, NULL, TRUE);
    } else {
      // Nothing typed and nothing picked: nothing was accepted.
      if (input[0] == '\0')
        return;
      text = g_strdup(input);
    }
    char **args = NULL;
    int argv = 0;
    helper_parse_setup_args(config.on_entry_accepted, &args, &argv, "{entry}",
                            text, "{input}", input, (char *)0);
    if (args != NULL)
      helper_execute(NULL, args, "", config.on_entry_accepted, NULL);
    g_free(text);
  } else if (state->retv & MENU_CANCEL) {
    if (config.on_menu_canceled == NULL)
      return;
    // Spawned directly like the other -on-* commands, not through
    // run-command (which is for launching applications).
    char **args = NULL;
    int argv = 0;
    helper_parse_setup_args(config.on_menu_canceled, &args, &argv, (char *)0);
    if (args != NULL)
      helper_execute(NULL, args, "", config.on_menu_canceled, NULL);
  }
  // on-mode-changed runs in process_result() (source/rofi.c), once the next
  // mode is known.
}

void rofi_view_maybe_update(RofiViewState *state) {
  if (rofi_view_get_completed(state)) {
    // Exec custom user commands
    rofi_quit_user_callback(state);
    // This menu is done.
    rofi_view_finalize(state);
    // If there a state. (for example error) reload it.
    state = rofi_view_get_active();

    // cleanup, if no more state to display.
    if (state == NULL) {
      // Quit main-loop.
      rofi_quit_main_loop();
      return;
    }
  }

  // Update if requested.
  if (state->refilter) {
    rofi_view_refilter(state);
  }
  rofi_view_update(state, TRUE);
  return;
}
/** The theme property naming the keybinding a mouse action runs. */
static const char *widget_action_property(MouseBindingMouseDefaultAction a) {
  switch (a) {
  case MOUSE_CLICK_DOWN:
    return "action";
  case MOUSE_SECONDARY_DOWN:
    return "action-secondary";
  case MOUSE_MIDDLE_DOWN:
    return "action-middle";
  case MOUSE_SCROLL_UP:
    return "action-scroll-up";
  case MOUSE_SCROLL_DOWN:
    return "action-scroll-down";
  case MOUSE_CLICK_UP:
  case MOUSE_DCLICK_DOWN:
  case MOUSE_DCLICK_UP:
    break;
  }
  return NULL;
}

/** TRUE when the widget's theme sets any action property. */
static gboolean widget_has_action(widget *wid) {
  static const MouseBindingMouseDefaultAction actions[] = {
      MOUSE_CLICK_DOWN, MOUSE_SECONDARY_DOWN, MOUSE_MIDDLE_DOWN,
      MOUSE_SCROLL_UP, MOUSE_SCROLL_DOWN};
  for (gsize i = 0; i < G_N_ELEMENTS(actions); i++) {
    if (rofi_theme_get_string(wid, widget_action_property(actions[i]), NULL)) {
      return TRUE;
    }
  }
  return FALSE;
}

/**
 * Run the keybinding a widget's theme gives for a mouse action.
 *
 * @returns TRUE when an action property was set for it.
 */
static gboolean widget_run_mouse_action(RofiViewState *state, widget *wid,
                                        MouseBindingMouseDefaultAction action) {
  const char *property = widget_action_property(action);
  const char *type =
      property ? rofi_theme_get_string(wid, property, NULL) : NULL;
  if (type == NULL) {
    return FALSE;
  }
  state->selected_line = UINT32_MAX;
  if (state->list_view) {
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      state->selected_line = state->line_map[selected];
    }
  }
  guint id = key_binding_get_action_from_name(type);
  if (id != UINT32_MAX) {
    rofi_view_trigger_global_action(id);
  } else {
    g_warning("%s: unknown %s '%s'", wid->name, property, type);
  }
  state->skip_absorb = TRUE;
  return TRUE;
}

WidgetTriggerActionResult textbox_button_trigger_action(
    widget *wid, MouseBindingMouseDefaultAction action, G_GNUC_UNUSED gint x,
    G_GNUC_UNUSED gint y, void *user_data) {
  RofiViewState *state = (RofiViewState *)user_data;
  return widget_run_mouse_action(state, wid, action)
             ? WIDGET_TRIGGER_ACTION_RESULT_HANDLED
             : WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
}
static WidgetTriggerActionResult
breadcrumb_trigger_action(widget *wid, MouseBindingMouseDefaultAction action,
                          G_GNUC_UNUSED gint x, G_GNUC_UNUSED gint y,
                          void *user_data) {
  RofiViewState *state = (RofiViewState *)user_data;
  guint index = 0;
  if (state->breadcrumb_box == NULL ||
      !g_ptr_array_find(state->breadcrumb_crumbs, wid, &index)) {
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }
  rofi_set_clicked_index(index);
  // The action properties live on the breadcrumb, not on each crumb.
  if (!widget_run_mouse_action(state, WIDGET(state->breadcrumb_box), action)) {
    rofi_set_clicked_value(-1.0);
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }
  return WIDGET_TRIGGER_ACTION_RESULT_HANDLED;
}

/** A click on a progressbar: report the fraction and run its action. */
static WidgetTriggerActionResult
progressbar_trigger_action(widget *wid, MouseBindingMouseDefaultAction action,
                           gint x, gint y, void *user_data) {
  RofiViewState *state = (RofiViewState *)user_data;
  // Button clicks report where; the wheel has no position on the bar.
  gboolean click = action == MOUSE_CLICK_DOWN ||
                   action == MOUSE_SECONDARY_DOWN ||
                   action == MOUSE_MIDDLE_DOWN;
  rofi_set_clicked_value(
      click ? progressbar_get_fraction((progressbar *)wid, x, y) : -1.0);
  if (!widget_run_mouse_action(state, wid, action)) {
    rofi_set_clicked_value(-1.0);
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }
  return WIDGET_TRIGGER_ACTION_RESULT_HANDLED;
}

static WidgetTriggerActionResult textbox_sidebar_modes_trigger_action(
    widget *wid, MouseBindingMouseDefaultAction action, G_GNUC_UNUSED gint x,
    G_GNUC_UNUSED gint y, G_GNUC_UNUSED void *user_data) {
  RofiViewState *state = (RofiViewState *)user_data;
  unsigned int i;
  for (i = 0; i < state->num_modes; i++) {
    if (WIDGET(state->modes[i]) == wid) {
      break;
    }
  }
  if (i == state->num_modes) {
    return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
  }

  switch (action) {
  case MOUSE_CLICK_DOWN:
    state->retv = MENU_QUICK_SWITCH | (i & MENU_LOWER_MASK);
    state->quit = TRUE;
    state->skip_absorb = TRUE;
    return WIDGET_TRIGGER_ACTION_RESULT_HANDLED;
  case MOUSE_CLICK_UP:
  case MOUSE_DCLICK_DOWN:
  case MOUSE_DCLICK_UP:
  case MOUSE_SECONDARY_DOWN:
  case MOUSE_MIDDLE_DOWN:
  case MOUSE_SCROLL_UP:
  case MOUSE_SCROLL_DOWN:
    break;
  }
  return WIDGET_TRIGGER_ACTION_RESULT_IGNORED;
}

// @TODO don't like this construction.
static void rofi_view_listview_mouse_activated_cb(listview *lv, gboolean custom,
                                                  void *udata) {
  RofiViewState *state = (RofiViewState *)udata;
  state->retv = MENU_OK;
  if (custom) {
    state->retv |= MENU_CUSTOM_ACTION;
  }
  (state->selected_line) = state->line_map[listview_get_selected(lv)];
  // Quit
  state->quit = TRUE;
  state->skip_absorb = TRUE;
}

static void rofi_view_add_widget(RofiViewState *state, widget *parent_widget,
                                 const char *name) {
  char *defaults = NULL;
  widget *wid = NULL;

  // A box that holds itself would never end.
  for (const widget *p = parent_widget; p != NULL; p = p->parent) {
    if (g_strcmp0(p->name, name) == 0) {
      g_warning("The %s widget cannot hold itself in the layout.", name);
      return;
    }
  }

  /**
   * MAINBOX
   */
  if (strcmp(name, "mainbox") == 0) {
    wid = (widget *)box_create(parent_widget, name, ROFI_ORIENTATION_VERTICAL);
    box_add((box *)parent_widget, WIDGET(wid), TRUE);
    if (config.sidebar_mode) {
      defaults = "inputbar,message,listview,mode-switcher";
    } else {
      defaults = "inputbar,message,listview";
    }
  }
  /**
   * INPUTBAR
   */
  else if (strcmp(name, "inputbar") == 0) {
    wid =
        (widget *)box_create(parent_widget, name, ROFI_ORIENTATION_HORIZONTAL);
    defaults = "prompt,entry,overlay,case-indicator";
    box_add((box *)parent_widget, WIDGET(wid), FALSE);
  }
  /**
   * PROMPT
   */
  else if (strcmp(name, "prompt") == 0) {
    if (state->prompt != NULL) {
      g_warning("Prompt widget can only be added once to the layout.");
      return;
    }
    // Prompt box.
    state->prompt =
        textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                       TB_AUTOWIDTH | TB_AUTOHEIGHT, NORMAL, "", 0, 0);
    rofi_view_update_prompt(state);
    box_add((box *)parent_widget, WIDGET(state->prompt), FALSE);
    defaults = NULL;
  } else if (strcmp(name, "num-rows") == 0) {
    state->tb_total_rows =
        textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                       TB_AUTOWIDTH | TB_AUTOHEIGHT, NORMAL, "", 0, 0);
    box_add((box *)parent_widget, WIDGET(state->tb_total_rows), FALSE);
    defaults = NULL;
  } else if (strcmp(name, "num-filtered-rows") == 0) {
    state->tb_filtered_rows =
        textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                       TB_AUTOWIDTH | TB_AUTOHEIGHT, NORMAL, "", 0, 0);
    box_add((box *)parent_widget, WIDGET(state->tb_filtered_rows), FALSE);
    defaults = NULL;
  } else if (strcmp(name, "textbox-current-entry") == 0) {
    state->tb_current_entry =
        textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                       TB_MARKUP | TB_AUTOHEIGHT, NORMAL, "", 0, 0);
    box_add((box *)parent_widget, WIDGET(state->tb_current_entry), FALSE);
    defaults = NULL;
  } else if (strcmp(name, "icon-current-entry") == 0) {
    state->icon_current_entry = icon_create(parent_widget, name);
    box_add((box *)parent_widget, WIDGET(state->icon_current_entry), FALSE);
    defaults = NULL;
  }
  /**
   * CASE INDICATOR
   */
  else if (strcmp(name, "case-indicator") == 0) {
    if (state->case_indicator != NULL) {
      g_warning("Case indicator widget can only be added once to the layout.");
      return;
    }
    state->case_indicator =
        textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                       TB_AUTOWIDTH | TB_AUTOHEIGHT, NORMAL, "*", 0, 0);
    // Add small separator between case indicator and text box.
    box_add((box *)parent_widget, WIDGET(state->case_indicator), FALSE);
    textbox_text(state->case_indicator, get_matching_state(state));
  }
  /**
   * ENTRY BOX
   */
  else if (strcmp(name, "entry") == 0) {
    if (state->text != NULL) {
      g_warning("Entry textbox widget can only be added once to the layout.");
      return;
    }
    // Entry box
    TextboxFlags tfl = TB_EDITABLE;
    tfl |= ((state->menu_flags & MENU_PASSWORD) == MENU_PASSWORD) ? TB_PASSWORD
                                                                  : 0;
    state->text = textbox_create(parent_widget, WIDGET_TYPE_EDITBOX, name,
                                 tfl | TB_AUTOHEIGHT, NORMAL, NULL, 0, 0);
    box_add((box *)parent_widget, WIDGET(state->text), TRUE);
  }
  /**
   * MESSAGE
   */
  else if (strcmp(name, "message") == 0) {
    if (state->mesg_box != NULL) {
      g_warning("Message widget can only be added once to the layout.");
      return;
    }
    state->mesg_box = container_create(parent_widget, name);
    state->mesg_tb = textbox_create(
        WIDGET(state->mesg_box), WIDGET_TYPE_TEXTBOX_TEXT, "textbox",
        TB_AUTOHEIGHT | TB_MARKUP | TB_WRAP, NORMAL, NULL, 0, 0);
    container_add(state->mesg_box, WIDGET(state->mesg_tb));
    rofi_view_reload_message_bar(state);
    box_add((box *)parent_widget, WIDGET(state->mesg_box), FALSE);
  }
  /**
   * BREADCRUMB
   */
  else if (strcmp(name, "breadcrumb") == 0) {
    if (state->breadcrumb_box != NULL) {
      g_warning("Breadcrumb widget can only be added once to the layout.");
      return;
    }
    state->breadcrumb_box = container_create(parent_widget, name);
    state->breadcrumb_crumbs = g_ptr_array_new();
    widget_disable(WIDGET(state->breadcrumb_box));
    box_add((box *)parent_widget, WIDGET(state->breadcrumb_box), FALSE);
    rofi_view_breadcrumb_refresh(state);
  }
  /**
   * PREVIEW
   */
  else if (strcmp(name, "preview") == 0) {
    if (state->preview_icon != NULL) {
      g_warning("Preview widget can only be added once to the layout.");
      return;
    }
    state->preview_icon = icon_create(parent_widget, name);
    // hide-empty: false keeps the widget's room without an image.
    state->preview_keep = !rofi_theme_get_boolean(WIDGET(state->preview_icon),
                                                  "hide-empty", TRUE);
    // The fallback image shows before (and without) any row.
    const char *fallback =
        rofi_theme_get_string(WIDGET(state->preview_icon), "preview", NULL);
    if (fallback != NULL) {
      state->preview_name = g_strdup(fallback);
      icon_set_filename(state->preview_icon, fallback);
    } else if (!state->preview_keep) {
      widget_disable(WIDGET(state->preview_icon));
    }
    box_add((box *)parent_widget, WIDGET(state->preview_icon), FALSE);
  }
  /**
   * PREVIEW-TEXT
   */
  else if (strcmp(name, "preview-text") == 0) {
    if (state->preview_text_box != NULL) {
      g_warning("Preview-text widget can only be added once to the layout.");
      return;
    }
    state->preview_text_box = container_create(parent_widget, name);
    state->preview_text_tb =
        textbox_create(WIDGET(state->preview_text_box), WIDGET_TYPE_EDITBOX,
                       "textbox-preview-text", TB_MARKUP, NORMAL, "", 0, 0);
    container_add(state->preview_text_box, WIDGET(state->preview_text_tb));
    widget_set_trigger_action_handler(WIDGET(state->preview_text_tb),
                                      preview_text_trigger_action, state);
    widget_disable(WIDGET(state->preview_text_box));
    box_add((box *)parent_widget, WIDGET(state->preview_text_box), TRUE);
  }
  /**
   * DETAILS
   */
  else if (strcmp(name, "details") == 0) {
    if (state->details_box != NULL) {
      g_warning("Details widget can only be added once to the layout.");
      return;
    }
    state->details_box = container_create(parent_widget, name);
    state->details_tb = textbox_create(
        WIDGET(state->details_box), WIDGET_TYPE_TEXTBOX_TEXT, "textbox-details",
        TB_AUTOHEIGHT | TB_MARKUP | TB_WRAP, NORMAL, "", 0, 0);
    container_add(state->details_box, WIDGET(state->details_tb));
    // hide-empty: false keeps the panel's room when it has nothing to show,
    // so the window does not change size.
    state->details_keep =
        !rofi_theme_get_boolean(WIDGET(state->details_box), "hide-empty", TRUE);
    if (!state->details_keep) {
      widget_disable(WIDGET(state->details_box));
    }
    box_add((box *)parent_widget, WIDGET(state->details_box), FALSE);
  }
  /**
   * LISTVIEW
   */
  else if (strcmp(name, "listview") == 0) {
    if (state->list_view != NULL) {
      g_warning("Listview widget can only be added once to the layout.");
      return;
    }
    state->list_view =
        listview_create(parent_widget, name, update_callback,
                        page_changed_callback, state, config.element_height, 0);
    listview_set_hotkey_callback(state->list_view, hotkey_label_callback);
    listview_set_drawn_callback(state->list_view, listview_drawn_cb);
    listview_set_wheel_callback(state->list_view, listview_wheel_cb);
    listview_set_flash_callback(state->list_view, flash_callback);
    listview_set_selection_changed_callback(
        state->list_view, selection_changed_callback, (void *)state);
    box_add((box *)parent_widget, WIDGET(state->list_view), TRUE);
    listview_set_scroll_type(state->list_view, config.scroll_method);
    listview_set_wheel_lines(state->list_view, config.scroll_wheel_lines);
    listview_set_mouse_activated_cb(
        state->list_view, rofi_view_listview_mouse_activated_cb, state);

    listview_set_max_lines(state->list_view, state->num_lines);
  }
  /**
   * MODE SWITCHER
   */
  else if (strcmp(name, "mode-switcher") == 0 || strcmp(name, "sidebar") == 0) {
    if (state->sidebar_bar != NULL) {
      g_warning("Mode-switcher can only be added once to the layout.");
      return;
    }
    state->sidebar_bar =
        box_create(parent_widget, name, ROFI_ORIENTATION_HORIZONTAL);
    box_add((box *)parent_widget, WIDGET(state->sidebar_bar), FALSE);
    state->num_modes = rofi_get_num_enabled_modes();
    state->modes = g_malloc0(state->num_modes * sizeof(textbox *));
    for (unsigned int j = 0; j < state->num_modes; j++) {
      const Mode *mode = rofi_get_mode(j);
      state->modes[j] = textbox_create(
          WIDGET(state->sidebar_bar), WIDGET_TYPE_MODE_SWITCHER, "button",
          TB_AUTOHEIGHT, (mode == state->sw) ? HIGHLIGHT : NORMAL,
          mode_get_display_name(mode), 0.5, 0.5);
      box_add(state->sidebar_bar, WIDGET(state->modes[j]), TRUE);
      widget_set_trigger_action_handler(
          WIDGET(state->modes[j]), textbox_sidebar_modes_trigger_action, state);
    }
  } else if (g_ascii_strcasecmp(name, "overlay") == 0) {
    state->overlay = textbox_create(
        WIDGET(parent_widget), WIDGET_TYPE_TEXTBOX_TEXT, "overlay",
        TB_AUTOWIDTH | TB_AUTOHEIGHT, URGENT, "blaat", 0.5, 0);
    box_add((box *)parent_widget, WIDGET(state->overlay), FALSE);
    widget_disable(WIDGET(state->overlay));
  } else if (g_ascii_strncasecmp(name, "textbox", 7) == 0) {
    textbox *t = textbox_create(parent_widget, WIDGET_TYPE_TEXTBOX_TEXT, name,
                                TB_AUTOHEIGHT | TB_WRAP, NORMAL, "", 0, 0);
    box_add((box *)parent_widget, WIDGET(t), TRUE);
  } else if (g_ascii_strncasecmp(name, "button", 6) == 0) {
    textbox *t = textbox_create(parent_widget, WIDGET_TYPE_EDITBOX, name,
                                TB_AUTOHEIGHT | TB_WRAP, NORMAL, "", 0, 0);
    box_add((box *)parent_widget, WIDGET(t), TRUE);
    widget_set_trigger_action_handler(WIDGET(t), textbox_button_trigger_action,
                                      state);
  } else if (g_ascii_strncasecmp(name, "progressbar", 11) == 0) {
    progressbar *pb = progressbar_create(parent_widget, name);
    if (widget_has_action(WIDGET(pb))) {
      // Clickable, as buttons are.
      WIDGET(pb)->type = WIDGET_TYPE_EDITBOX;
    }
    box_add((box *)parent_widget, WIDGET(pb), TRUE);
    widget_set_trigger_action_handler(WIDGET(pb), progressbar_trigger_action,
                                      state);
  } else if (g_ascii_strncasecmp(name, "icon", 4) == 0) {
    icon *t = icon_create(parent_widget, name);
    /* small hack to make it clickable (or hoverable, for details) */
    if (widget_has_action(WIDGET(t)) ||
        rofi_theme_get_string(WIDGET(t), "details", NULL) != NULL ||
        rofi_theme_get_string(WIDGET(t), "preview", NULL) != NULL) {
      WIDGET(t)->type = WIDGET_TYPE_EDITBOX;
    }
    box_add((box *)parent_widget, WIDGET(t), TRUE);
    widget_set_trigger_action_handler(WIDGET(t), textbox_button_trigger_action,
                                      state);
  } else {
    wid = (widget *)box_create(parent_widget, name, ROFI_ORIENTATION_VERTICAL);
    box_add((box *)parent_widget, WIDGET(wid), TRUE);
    // g_error("The widget %s does not exists. Invalid layout.", name);
  }
  if (wid) {
    GList *list = rofi_theme_get_list_strings(wid, "children");
    if (list == NULL) {
      if (defaults) {
        char **a = g_strsplit(defaults, ",", 0);
        for (int i = 0; a && a[i]; i++) {
          rofi_view_add_widget(state, wid, a[i]);
        }
        g_strfreev(a);
      }
    } else {
      for (const GList *iter = g_list_first(list); iter != NULL;
           iter = g_list_next(iter)) {
        rofi_view_add_widget(state, wid, (const char *)iter->data);
      }
      g_list_free_full(list, g_free);
    }
  }
}

/** Build the widget tree from the theme: the window and its children. */
static void rofi_view_build_widgets(RofiViewState *state) {
  state->main_window = box_create(NULL, "window", ROFI_ORIENTATION_VERTICAL);
  // Get children.
  GList *list =
      rofi_theme_get_list_strings(WIDGET(state->main_window), "children");
  if (list == NULL) {
    rofi_view_add_widget(state, WIDGET(state->main_window), "mainbox");
  } else {
    for (const GList *iter = list; iter != NULL; iter = g_list_next(iter)) {
      rofi_view_add_widget(state, WIDGET(state->main_window),
                           (const char *)iter->data);
    }
    g_list_free_full(list, g_free);
  }
}

void rofi_view_relayout(RofiViewState *state) {
  if (state == NULL || state->main_window == NULL) {
    return;
  }
  // What lives in the widgets and is not rebuilt from the mode.
  char *input = state->text ? g_strdup(state->text->text) : NULL;
  int cursor = state->text ? textbox_get_cursor(state->text) : 0;
  // The highlighted row, not its position: the filter can change (a layout
  // without the entry widget has none).
  unsigned int selected_row = UINT32_MAX;
  if (state->list_view != NULL) {
    unsigned int selected = listview_get_selected(state->list_view);
    if (selected < state->filtered_lines) {
      selected_row = state->line_map[selected];
    }
  }
  char *overlay = NULL;
  if (state->overlay != NULL && widget_enabled(WIDGET(state->overlay))) {
    overlay = g_strdup(state->overlay->text);
  }

  // Drop the widgets and everything pointing into them. The preview-text
  // cache stays: it holds command output, not widgets.
  preview_text_stop(state);
  g_free(state->preview_text_cmd);
  state->preview_text_cmd = NULL;
  g_strfreev(state->preview_text_lines);
  state->preview_text_lines = NULL;
  state->preview_text_offset = 0;
  g_free(state->details_text);
  state->details_text = NULL;
  g_free(state->preview_name);
  state->preview_name = NULL;
  g_strfreev(state->breadcrumb_shown);
  state->breadcrumb_shown = NULL;
  if (state->breadcrumb_crumbs != NULL) {
    g_ptr_array_free(state->breadcrumb_crumbs, TRUE);
    state->breadcrumb_crumbs = NULL;
  }
  state->details_hover = NULL;
  state->mouse.motion_target = NULL;
  widget_free(WIDGET(state->main_window));
  state->main_window = NULL;
  state->prompt = NULL;
  state->text = NULL;
  state->case_indicator = NULL;
  state->list_view = NULL;
  state->overlay = NULL;
  state->mesg_box = NULL;
  state->mesg_tb = NULL;
  state->details_box = NULL;
  state->details_tb = NULL;
  state->preview_icon = NULL;
  state->preview_text_box = NULL;
  state->preview_text_tb = NULL;
  state->breadcrumb_box = NULL;
  state->sidebar_bar = NULL;
  g_free(state->modes);
  state->modes = NULL;
  state->num_modes = 0;
  state->tb_total_rows = NULL;
  state->tb_filtered_rows = NULL;
  state->tb_current_entry = NULL;
  state->icon_current_entry = NULL;

  rofi_view_build_widgets(state);

  if (state->text != NULL && input != NULL) {
    textbox_text(state->text, input);
    textbox_cursor(state->text, cursor);
  }
  if ((CacheState.flags & MENU_NORMAL_WINDOW) == MENU_NORMAL_WINDOW &&
      state->list_view != NULL) {
    listview_set_fixed_num_lines(state->list_view);
  }
  // Fill the new listview, status widgets and preview from the rows (same
  // filter, so the same rows), then put the highlight back.
  state->refilter = TRUE;
  view_relayout_quiet = TRUE;
  rofi_view_refilter_force(state);
  view_relayout_quiet = FALSE;
  for (unsigned int i = 0;
       state->list_view != NULL && i < state->filtered_lines; i++) {
    if (state->line_map[i] == selected_row) {
      listview_set_selected(state->list_view, i);
      break;
    }
  }
  if (overlay != NULL) {
    rofi_view_set_overlay(state, overlay);
  }
  g_free(overlay);
  g_free(input);

  rofi_view_calculate_window_width(state);
  state->height = rofi_view_calculate_window_height(state);
  rofi_view_calculate_window_position(state);
  rofi_view_window_update_size(state);
  rofi_view_details_refresh(state);
  rofi_view_queue_full_redraw(state);
}

RofiViewState *rofi_view_create(Mode *sw, const char *input,
                                MenuFlags menu_flags,
                                void (*finalize)(RofiViewState *)) {
  TICK();
  RofiViewState *state = __rofi_view_state_create();
  state->menu_flags = menu_flags;
  state->sw = sw;
  state->selected_line = UINT32_MAX;
  state->previous_line = UINT32_MAX;
  state->retv = MENU_CANCEL;
  state->distance = NULL;
  state->quit = FALSE;
  state->skip_absorb = FALSE;
  // We want to filter on the first run.
  state->refilter = TRUE;
  state->finalize = finalize;
  state->mouse_seen = FALSE;

  // In password mode, disable the entry history.
  if ((menu_flags & MENU_PASSWORD) == MENU_PASSWORD) {
    CacheState.entry_history_enable = FALSE;
    g_debug("Disable entry history, because password setup.");
  }
  if (config.disable_history) {
    CacheState.entry_history_enable = FALSE;
    g_debug("Disable entry history, because history disable flag.");
  }
  // Request the lines to show.
  state->num_lines = mode_get_num_entries(sw);

  if (state->sw) {
    char *title =
        g_strdup_printf("rofi - %s", mode_get_display_name(state->sw));
    rofi_view_set_window_title(title);
    g_free(title);
  } else {
    rofi_view_set_window_title("rofi");
  }
  TICK_N("Startup notification");

  // Get active monitor size.
  TICK_N("Get active monitor");

  rofi_view_build_widgets(state);

  if (state->text && input) {
    textbox_text(state->text, input);
    textbox_cursor_end(state->text);
  }

  // filtered list
  state->line_map = g_malloc0_n(state->num_lines, sizeof(unsigned int));
  state->distance = (int *)g_malloc0_n(state->num_lines, sizeof(int));

  rofi_view_calculate_window_width(state);
  // Only needed when window is fixed size.
  if ((CacheState.flags & MENU_NORMAL_WINDOW) == MENU_NORMAL_WINDOW) {
    listview_set_fixed_num_lines(state->list_view);
  }

  state->height = rofi_view_calculate_window_height(state);
  // Move the window to the correct x,y position.
  rofi_view_calculate_window_position(state);
  rofi_view_window_update_size(state);

  state->quit = FALSE;
  rofi_view_refilter(state);
  rofi_view_update(state, TRUE);
#ifdef ENABLE_XCB
  if (xcb->connection) {
    xcb_map_window(xcb->connection, CacheState.main_window);
  }
#endif
  widget_queue_redraw(WIDGET(state->main_window));
  rofi_view_ping_mouse(state);
#ifdef ENABLE_XCB
  if (xcb->connection) {
    xcb_flush(xcb->connection);
  }
#endif

  rofi_view_set_user_timeout(NULL);
  /* When Override Redirect, the WM will not let us know we can take focus, so
   * just steal it */
  if (((menu_flags & MENU_NORMAL_WINDOW) == 0)) {
    display_set_input_focus(CacheState.main_window);
  }

#ifdef ENABLE_XCB
  if (xcb->sncontext != NULL) {
    sn_launchee_context_complete(xcb->sncontext);
  }
#endif
  return state;
}

static void rofi_error_user_callback(const char *msg) {
  if (config.on_menu_error == NULL)
    return;

  char **args = NULL;
  int argv = 0;
  helper_parse_setup_args(config.on_menu_error, &args, &argv, "{error}", msg,
                          (char *)0);
  if (args != NULL)
    helper_execute(NULL, args, "", config.on_menu_error, NULL);
}

int rofi_view_error_dialog(const char *msg, int markup) {
  RofiViewState *state = __rofi_view_state_create();
  state->retv = MENU_CANCEL;
  state->menu_flags = MENU_ERROR_DIALOG;
  state->finalize = process_result;

  state->main_window = box_create(NULL, "window", ROFI_ORIENTATION_VERTICAL);
  box *new_box = box_create(WIDGET(state->main_window), "error-message",
                            ROFI_ORIENTATION_VERTICAL);
  box_add(state->main_window, WIDGET(new_box), TRUE);
  state->text =
      textbox_create(WIDGET(new_box), WIDGET_TYPE_TEXTBOX_TEXT, "textbox",
                     (TB_AUTOHEIGHT | TB_WRAP) + ((markup) ? TB_MARKUP : 0),
                     NORMAL, (msg != NULL) ? msg : "", 0, 0);
  box_add(new_box, WIDGET(state->text), TRUE);

  // Make sure we enable fixed num lines when in normal window mode.
  if ((CacheState.flags & MENU_NORMAL_WINDOW) == MENU_NORMAL_WINDOW) {
    listview_set_fixed_num_lines(state->list_view);
  }
  rofi_view_calculate_window_width(state);
  state->height = rofi_view_calculate_window_height(state);

  // Calculate window position.
  rofi_view_calculate_window_position(state);

  // Move the window to the correct x,y position.
  rofi_view_window_update_size(state);

#ifdef ENABLE_XCB
  // Display it.
  if (config.backend == DISPLAY_XCB) {
    xcb_map_window(xcb->connection, CacheState.main_window);
  }
#endif
  widget_queue_redraw(WIDGET(state->main_window));

#ifdef ENABLE_XCB
  if (xcb->sncontext != NULL) {
    sn_launchee_context_complete(xcb->sncontext);
  }
#endif

  // Exec custom command
  rofi_error_user_callback(msg);

  // Set it as current window.
  rofi_view_set_active(state);
  return TRUE;
}

static int rofi_thread_workers_sort(gconstpointer a, gconstpointer b,
                                    gpointer data G_GNUC_UNUSED) {
  thread_state *tsa = (thread_state *)a;
  thread_state *tsb = (thread_state *)b;
  // lower number is lower priority..  a is sorted above is a > b.
  return tsa->priority - tsb->priority;
}

static void rofi_thread_pool_state_free(gpointer data) {
  if (data) {
    // This is a weirdness from glib that should not happen.
    // It pushes in a 1 to msg sleeping threads to wake up.
    // This should be removed from queue to avoid hitting this method.
    // In practice, we still hit it (and crash)
    if (GPOINTER_TO_UINT(data) == 1) {
      // Ignore this entry.
      g_debug("Glib thread-pool bug, received pointer with value 1.");
      return;
    }
    thread_state *ts = (thread_state *)data;
    if (ts->free) {
      ts->free(data);
    }
  }
}

void rofi_view_workers_initialize(void) {
  TICK_N("Setup Threadpool, start");
  if (config.threads == 0) {
    config.threads = 1;
    long procs = sysconf(_SC_NPROCESSORS_CONF);
    config.threads = procs;
  }
  config.threads = MIN(config.threads, 128l);
  // Create thread pool
  GError *error = NULL;
  tpool = g_thread_pool_new_full(rofi_view_call_thread, NULL,
                                 rofi_thread_pool_state_free, config.threads,
                                 FALSE, &error);
  if (error == NULL) {
    // Idle threads should stick around for a max of 60 seconds.
    g_thread_pool_set_max_idle_time(60000);
    // We are allowed to have
    g_thread_pool_set_max_threads(tpool, config.threads, &error);
  }
  // If error occurred during setup of pool, tell user and exit.
  if (error != NULL) {
    g_warning("Failed to setup thread pool: '%s'", error->message);
    g_error_free(error);
    exit(EXIT_FAILURE);
  }
  g_thread_pool_set_sort_function(tpool, rofi_thread_workers_sort, NULL);
  TICK_N("Setup Threadpool, done");
}
void rofi_view_workers_finalize(void) {
  if (tpool) {
    // Discard all unprocessed jobs and don't wait for current jobs in execution
    g_thread_pool_free(tpool, TRUE, FALSE);
    tpool = NULL;
  }
}
Mode *rofi_view_get_mode(RofiViewState *state) { return state->sw; }

static gboolean rofi_view_overlay_timeout(G_GNUC_UNUSED gpointer user_data) {
  RofiViewState *state = rofi_view_get_active();
  if (state) {
    widget_disable(WIDGET(state->overlay));
  }
  CacheState.overlay_timeout = 0;
  rofi_view_queue_redraw();
  return G_SOURCE_REMOVE;
}

void rofi_view_set_overlay_timeout(RofiViewState *state, const char *text) {
  if (state->overlay == NULL || state->list_view == NULL) {
    return;
  }
  if (text == NULL) {
    widget_disable(WIDGET(state->overlay));
    return;
  }
  rofi_view_set_overlay(state, text);
  int timeout = rofi_theme_get_integer(WIDGET(state->overlay), "timeout", 3);
  CacheState.overlay_timeout =
      g_timeout_add_seconds(timeout, rofi_view_overlay_timeout, state);
}

void rofi_view_set_overlay(RofiViewState *state, const char *text) {
  if (state->overlay == NULL || state->list_view == NULL) {
    return;
  }
  if (CacheState.overlay_timeout > 0) {
    g_source_remove(CacheState.overlay_timeout);
    CacheState.overlay_timeout = 0;
  }
  if (text == NULL) {
    widget_disable(WIDGET(state->overlay));
    return;
  }
  widget_enable(WIDGET(state->overlay));
  textbox_text(state->overlay, text);
  // We want to queue a repaint.
  rofi_view_queue_redraw();
}

void rofi_view_clear_input(RofiViewState *state) {
  if (state->text) {
    textbox_text(state->text, "");
    rofi_view_set_selected_line(state, 0);
  }
}

void rofi_view_ellipsize_listview(RofiViewState *state,
                                  PangoEllipsizeMode mode) {
  listview_set_ellipsize(state->list_view, mode);
}

void rofi_view_switch_mode(RofiViewState *state, Mode *mode) {
  if (state->sw != mode) {
    rofi_view_restart_list(state);
  }
  state->sw = mode;
  rofi_view_breadcrumb_refresh(state);
  // Update prompt;
  if (state->prompt) {
    rofi_view_update_prompt(state);
  }
  if (state->sw) {
    char *title =
        g_strdup_printf("rofi - %s", mode_get_display_name(state->sw));
    rofi_view_set_window_title(title);
    g_free(title);
  } else {
    rofi_view_set_window_title("rofi");
  }
  if (state->sidebar_bar) {
    for (unsigned int j = 0; j < state->num_modes; j++) {
      const Mode *tb_mode = rofi_get_mode(j);
      textbox_font(state->modes[j],
                   (tb_mode == state->sw) ? HIGHLIGHT : NORMAL);
    }
  }
  rofi_view_restart(state);
  state->reload = TRUE;
  state->refilter = TRUE;
  rofi_view_refilter_force(state);
  rofi_view_update(state, TRUE);
}

/** ------ */

/** Set by rofi_view_hold_draws(); a draw was asked for meanwhile. */
static gboolean view_draws_held = FALSE;
static gboolean view_draw_missed = FALSE;

void rofi_view_hold_draws(gboolean hold) {
  view_draws_held = hold;
  if (!hold && view_draw_missed) {
    view_draw_missed = FALSE;
    rofi_view_queue_redraw();
  }
}

void rofi_view_update(RofiViewState *state, gboolean qr) {
  if (view_draws_held) {
    view_draw_missed = TRUE;
    return;
  }
  if (!rofi_view_is_covered(state)) {
    proxy->update(state, qr);
  }
}

void rofi_view_temp_configure_notify(RofiViewState *state,
                                     xcb_configure_notify_event_t *xce) {
  proxy->temp_configure_notify(state, xce);
}

void rofi_view_temp_click_to_exit(RofiViewState *state, xcb_window_t target) {
  proxy->temp_click_to_exit(state, target);
}

void rofi_view_frame_callback(void) { proxy->frame_callback(); }

void rofi_view_queue_redraw(void) { proxy->queue_redraw(); }

void rofi_view_queue_full_redraw(RofiViewState *state) {
  if (state != NULL && state->main_window != NULL) {
    widget_queue_redraw(WIDGET(state->main_window));
  }
  rofi_view_queue_redraw();
}

void rofi_view_set_window_title(const char *title) {
  proxy->set_window_title(title);
}

void rofi_view_calculate_window_position(RofiViewState *state) {
  proxy->calculate_window_position(state);
}

void rofi_view_calculate_window_width(struct RofiViewState *state) {
  proxy->calculate_window_width(state);
}

int rofi_view_calculate_window_height(RofiViewState *state) {
  return proxy->calculate_window_height(state);
}

void rofi_view_window_update_size(RofiViewState *state) {
  if (!rofi_view_is_covered(state)) {
    proxy->window_update_size(state);
  }
}

void rofi_view_set_cursor(RofiCursorType type) { proxy->set_cursor(type); }

void rofi_view_cleanup(void) { proxy->cleanup(); }

void rofi_view_hide(void) { proxy->hide(); }

void rofi_view_reload(void) { proxy->reload(); }

void __create_window(MenuFlags menu_flags) {
  proxy->__create_window(menu_flags);
}

xcb_window_t rofi_view_get_window(void) { return proxy->get_window(); }

void rofi_view_get_current_monitor(int *width, int *height) {
  proxy->get_current_monitor(width, height);
}

void rofi_view_set_size(RofiViewState *state, gint width, gint height) {
  proxy->set_size(state, width, height);
}

void rofi_view_get_size(RofiViewState *state, gint *width, gint *height) {
  proxy->get_size(state, width, height);
}

void rofi_view_ping_mouse(RofiViewState *state) { proxy->ping_mouse(state); }

void rofi_view_pool_refresh(void) { proxy->pool_refresh(); }

void rofi_view_get_menu_rect(int *x, int *y, int *w, int *h) {
  proxy->get_menu_rect(x, y, w, h);
}
