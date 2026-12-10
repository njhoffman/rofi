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

#ifndef ROFI_VIEW_INTERNAL_H
#define ROFI_VIEW_INTERNAL_H
#include "display.h"
#include "keyb.h"
#include "mode.h"
#include "theme.h"
#include "view.h"
#include "widgets/box.h"
#include "widgets/container.h"
#include "widgets/icon.h"
#include "widgets/listview.h"
#include "widgets/textbox.h"
#include "widgets/widget.h"

#ifdef ENABLE_XCB
#include "xcb.h"
#else
#include "xcb-dummy.h"
#endif

#ifdef ENABLE_WAYLAND
#include "wayland.h"
#endif

/**
 * @ingroup ViewHandle
 *
 * @{
 */
// State of the menu.

struct RofiViewState {
  /** #Mode bound to to this view. */
  Mode *sw;

  /** Flag indicating if view needs to be refiltered. */
  int refilter;
  /** Widget representing the main container. */
  box *main_window;
  /** #textbox showing the prompt in the input bar. */
  textbox *prompt;
  /** #textbox with the user input in the input bar. */
  textbox *text;
  /** #textbox showing the state of the case sensitive and sortng. */
  textbox *case_indicator;

  /** #listview holding the displayed elements. */
  listview *list_view;
  /** #textbox widget showing the overlay. */
  textbox *overlay;
  /** #container holding the message box */
  container *mesg_box;
  /** #textbox containing the message entry */
  textbox *mesg_tb;
  /** #container holding the details panel */
  container *details_box;
  /** #textbox showing the details of the highlighted row or hovered widget */
  textbox *details_tb;
  /** Markup shown in the details panel (NULL: empty). */
  char *details_text;
  /** The details panel stays shown when empty (`hide-empty: false`). */
  gboolean details_keep;
  /** The button or icon under the pointer, it feeds the details panel. */
  widget *details_hover;
  /** #icon showing the preview image of the highlighted row or hovered widget
   */
  icon *preview_icon;
  /** The image shown by the preview widget (NULL: none). */
  char *preview_name;
  /** The preview widget stays shown without an image (`hide-empty: false`). */
  gboolean preview_keep;
  /** #container holding the preview-text widget */
  container *preview_text_box;
  /** #textbox showing the preview command's output */
  textbox *preview_text_tb;
  /** The command the preview-text widget shows or waits for (NULL: none). */
  char *preview_text_cmd;
  /** Its output as markup lines; NULL while none arrived. */
  char **preview_text_lines;
  /** The first line shown (scrolled with the wheel). */
  unsigned int preview_text_offset;
  /** The debounce timer before running the command. */
  guint preview_text_timer;
  /** The running command. */
  struct PreviewCommand *preview_text_run;
  /** Outputs by command, as markup. */
  GHashTable *preview_text_cache;
  /** #container holding the breadcrumb (a box of crumbs) */
  container *breadcrumb_box;
  /** The crumbs shown (NULL: hidden). */
  char **breadcrumb_shown;
  /** The crumb textboxes, in order, to find a clicked crumb's index. */
  GPtrArray *breadcrumb_crumbs;

  /** Array with the levenshtein distance for each element. */
  int *distance;
  /** Array with the translation between the filtered and unfiltered list. */
  unsigned int *line_map;
  /** number of (unfiltered) elements to show. */
  unsigned int num_lines;

  /** number of (filtered) elements to show. */
  unsigned int filtered_lines;

  /** Previously called key action. */
  KeyBindingAction prev_action;
  /** Time previous key action was executed. */
  xcb_timestamp_t last_button_press;

  /** Indicate view should terminate */
  int quit;
  /** Indicate if we should absorb the key release */
  int skip_absorb;
  /** The selected line (in the unfiltered list) */
  unsigned int selected_line;
  /** rofi_view_set_no_filter(): every row shown, whatever is typed. */
  gboolean no_filter;
  /** A line rofi_view_set_selected_line() asked for that the rows shown then
   * did not hold: applied by the next refilter that holds it, dropped by the
   * next content reload that does not. UINT32_MAX when there is none. */
  unsigned int pending_selected_line;
  /** The line that flashes (in the unfiltered list), while flash_source is
   * set. Kept here, not in the listview: a relayout replaces that one. */
  unsigned int flash_line;
  /** When the flash started (monotonic time, microseconds). */
  gint64 flash_start;
  /** How long the flash lasts, in microseconds. */
  gint64 flash_length;
  /** The timer redrawing the flash, 0 when no row flashes. */
  guint flash_source;
  /** The previously selected line (in the unfiltered list) */
  unsigned int previous_line;
  /** The return state of the view */
  MenuReturn retv;
  /** Monitor #workarea the view is displayed on */
  workarea mon;

  /** #box holding the different modes buttons */
  box *sidebar_bar;
  /** number of modes to display */
  unsigned int num_modes;
  /** Array of #textbox that act as buttons for switching modes */
  textbox **modes;

  /** Total rows. */
  textbox *tb_total_rows;
  /** filtered rows */
  textbox *tb_filtered_rows;

  /** Extra icon widget that shows the current selected entries text. */
  textbox *tb_current_entry;
  /** Extra icon widget that shows the current selected entries icon. */
  icon *icon_current_entry;

  /** Settings of the menu */
  MenuFlags menu_flags;
  /** If mouse was within view previously */
  int mouse_seen;
  /** Flag indicating if view needs to be reloaded. */
  int reload;
  /** The function to be called when finalizing this view */
  void (*finalize)(struct RofiViewState *state);

  /** Width of the view */
  int width;
  /** Height of the view */
  int height;
  /** X position of the view */
  int x;
  /** Y position of the view */
  int y;

#ifdef ENABLE_WAYLAND
  /** wayland */
  display_buffer_pool *pool;
  gboolean frame_callback;
#endif

  /** Position and target of the mouse. */
  struct {
    /** X position */
    int x;
    /** Y position */
    int y;
    /** Widget being targeted. */
    widget *motion_target;
  } mouse;

  /** Regexs used for matching */
  rofi_int_matcher **tokens;
  /** For case-sensitivity */
  gboolean case_sensitive;
};
/** @} */

typedef struct _view_proxy {
  void (*update)(struct RofiViewState *state, gboolean qr);
  void (*temp_configure_notify)(struct RofiViewState *state,
                                xcb_configure_notify_event_t *xce);
  void (*temp_click_to_exit)(struct RofiViewState *state, xcb_window_t target);
  void (*frame_callback)(void);

  void (*queue_redraw)(void);

  void (*set_window_title)(const char *title);
  void (*calculate_window_position)(struct RofiViewState *state);
  void (*calculate_window_width)(struct RofiViewState *state);
  int (*calculate_window_height)(struct RofiViewState *state);
  void (*window_update_size)(struct RofiViewState *state);
  void (*set_cursor)(RofiCursorType type);
  void (*ping_mouse)(struct RofiViewState *state);

  void (*cleanup)(void);
  void (*hide)(void);
  void (*reload)(void);
  void (*__create_window)(MenuFlags menu_flags);
  xcb_window_t (*get_window)(void);

  void (*get_current_monitor)(int *width, int *height);

  void (*set_size)(struct RofiViewState *state, gint width, gint height);
  void (*get_size)(struct RofiViewState *state, gint *width, gint *height);

  void (*pool_refresh)(void);

  void (*get_menu_rect)(int *x, int *y, int *w, int *h);

} view_proxy;

typedef struct {
  char *string;
  int index;
} EntryHistoryIndex;

/**
 * Structure holding cached state.
 */
struct _rofi_view_cache_state {
  /** main x11 windows */
  xcb_window_t main_window;
  /** Main flags */
  MenuFlags flags;
  /** List of stacked views */
  GQueue views;
  /** timeout for reloading */
  guint refilter_timeout;
  /* amount of time refiltering delay got reset */
  guint refilter_timeout_count;

  /** if filtering takes longer then this time,
   * reduce the amount of refilters. */
  double max_refilter_time;
  /** enable the reduced refilter mode. */
  gboolean delayed_mode;
  /** timeout handling */
  guint user_timeout;
  /** timeout overlay */
  guint overlay_timeout;
  /** Entry box */
  gboolean entry_history_enable;
  /** Array with history entriy input. */
  EntryHistoryIndex *entry_history;
  /** Length of the array */
  gssize entry_history_length;
  /** The current index being viewed. */
  gssize entry_history_index;
};
extern struct _rofi_view_cache_state CacheState;

void rofi_view_update(struct RofiViewState *state, gboolean qr);
void rofi_view_calculate_window_position(struct RofiViewState *state);
void rofi_view_calculate_window_width(struct RofiViewState *state);
int rofi_view_calculate_window_height(struct RofiViewState *state);
void rofi_view_window_update_size(struct RofiViewState *state);
void rofi_view_refilter(struct RofiViewState *state);
void rofi_view_set_window_title(const char *title);

#endif
