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

#ifndef ROFI_VIEW_H
#define ROFI_VIEW_H

#include "mode.h"
#include "widgets/textbox.h"
#include "widgets/widget.h"
#include <pango/pango.h>
#ifdef ENABLE_XCB
#include <xcb/xcb.h>
#else
#include "xcb-dummy.h"
#endif
/**
 * @defgroup View View
 *
 * The rofi Menu view.
 * @{
 * @}
 */

/**
 * @defgroup ViewHandle ViewHandle
 * @ingroup View
 *
 * @{
 */
typedef struct RofiViewState RofiViewState;
typedef enum {
  /** Create a menu for entering text */
  MENU_NORMAL = 0,
  /** Create a menu for entering passwords */
  MENU_PASSWORD = 1,
  /** Create amanaged window. */
  MENU_NORMAL_WINDOW = 2,
  /** ERROR dialog */
  MENU_ERROR_DIALOG = 4,
  /** Create transient window. */
  MENU_TRANSIENT_WINDOW = 8,
} MenuFlags;

/**
 * @param sw the Mode to show.
 * @param input A pointer to a string where the inputted data is placed.
 * @param menu_flags   Flags indicating state of the menu.
 * @param finalize the finalize callback
 *
 * Main menu callback.
 *
 * @returns The command issued (see MenuReturn)
 */
RofiViewState *rofi_view_create(Mode *sw, const char *input,
                                MenuFlags menu_flags,
                                void (*finalize)(RofiViewState *));

/**
 * @param state The Menu Handle
 *
 * Check if a finalize function is set, and if sets executes it.
 */
void rofi_view_finalize(RofiViewState *state);

/**
 * @param state the Menu handle
 *
 * Get the return value associated to the users action.
 *
 * @returns the return value
 */
MenuReturn rofi_view_get_return_value(const RofiViewState *state);
/**
 * @param state the Menu handle
 *
 * Returns the index of the next visible position.
 *
 * @return the next position.
 */
unsigned int rofi_view_get_next_position(const RofiViewState *state);
/**
 * @param state the Menu handle
 * @param text The text to add to the input box
 *
 * Update the state if needed.
 */
void rofi_view_handle_text(RofiViewState *state, const char *text);
/**
 * @param state the Menu handle
 * @param x The X coordinates of the motion
 * @param y The Y coordinates of the motion
 * @param find_mouse_target if we should handle pure mouse motion
 *
 * Update the state if needed.
 */
void rofi_view_handle_mouse_motion(RofiViewState *state, gint x, gint y,
                                   gboolean find_mouse_target);
/**
 * @param state The view whose highlight moved.
 * @param line The highlighted line, as an index into the mode's entries.
 * @param data The data given with the callback.
 *
 * Called when the highlighted line changes.
 */
typedef void (*RofiViewSelectionChanged)(RofiViewState *state,
                                         unsigned int line, void *data);

/**
 * @param callback Called on each highlight change, NULL to stop.
 * @param data Passed to callback.
 *
 * Set the one internal listener for highlight changes (used by dmenu
 * -persist-events select). Independent of -on-selection-changed.
 */
void rofi_view_set_selection_changed_callback(RofiViewSelectionChanged callback,
                                              void *data);

/**
 * @param state The handle to the view.
 * @param input The typed text (the filter) now.
 * @param data The data given with the callback.
 *
 * Called when the typed text changed, once the rows are filtered for it.
 */
typedef void (*RofiViewInputChanged)(RofiViewState *state, const char *input,
                                     void *data);

/**
 * @param callback Called on each change of the typed text, NULL to stop.
 * @param data Passed to callback.
 *
 * Set the one internal listener for changes of the typed text (used by dmenu
 * -persist-events input).
 */
void rofi_view_set_input_changed_callback(RofiViewInputChanged callback,
                                          void *data);

/**
 * -on-menu-closed: the command for how the menu was last left ({entry},
 * {input} and {result} filled in), or as cancelled when it was closed
 * another way. Caller runs it once the window is gone and frees it with
 * g_strfreev().
 *
 * @returns the command's arguments, NULL without -on-menu-closed.
 */
char **rofi_view_take_closed_command(void);

/** What kb-select-all, kb-select-none and kb-select-invert ask for. */
typedef enum {
  /** Check the rows given. */
  ROFI_VIEW_SELECT_ALL,
  /** Uncheck every row (the rows given are the shown ones). */
  ROFI_VIEW_SELECT_NONE,
  /** Flip the rows given. */
  ROFI_VIEW_SELECT_INVERT
} RofiViewSelectAction;

/**
 * @param state The handle to the view.
 * @param action What to do.
 * @param lines The rows the filter shows (unfiltered line numbers).
 * @param num_lines How many.
 * @param data The data given with the handler.
 *
 * Handles kb-select-all, kb-select-none and kb-select-invert.
 */
typedef void (*RofiViewMultiSelect)(RofiViewState *state,
                                    RofiViewSelectAction action,
                                    const unsigned int *lines,
                                    unsigned int num_lines, void *data);

/**
 * @param handler Called for kb-select-all/none/invert, NULL to stop.
 * @param data Passed to handler.
 *
 * Set the one handler for whole-list selection keys (dmenu -multi-select).
 * Without one the keys do nothing.
 */
void rofi_view_set_multi_select_handler(RofiViewMultiSelect handler,
                                        void *data);

/**
 * @param state The handle to the view.
 * @param no_filter TRUE to show every row whatever is typed.
 *
 * Turn rofi's own matching off (dmenu -no-filter): the typed text no longer
 * hides or reorders rows, so a script can show rows of its own for it.
 */
void rofi_view_set_no_filter(RofiViewState *state, gboolean no_filter);

/**
 * Row hotkeys: while the filter is empty, a key bound to a row picks it
 * instead of typing into the filter (dmenu and script modes).
 */
typedef struct {
  /** Return the mode line bound to key (one character), or -1. */
  int (*find)(const char *key, void *data);
  /** Return the key bound to a mode line, or NULL. */
  const char *(*key_of)(unsigned int line, void *data);
  /** Passed to find and key_of. */
  void *data;
  /** TRUE: the key accepts its row; FALSE: it only highlights it. */
  gboolean accept;
} RofiViewHotkeys;

/**
 * @param mode The mode the hotkeys belong to (active while it is shown).
 * @param hotkeys The hotkeys to use (copied), NULL to turn them off.
 *
 * Set a mode's row hotkeys. With hotkeys on, `/` (unless bound to a row) starts
 * filtering without being typed; once the filter is emptied again, the
 * hotkeys are back.
 */
void rofi_view_set_hotkeys(const Mode *mode, const RofiViewHotkeys *hotkeys);

/**
 * @param on Whether plain keys act only while the filter is empty.
 *
 * With it on, a key binding on a plain character (j, 1, >) acts until `/`
 * starts filtering; then characters type, until the filter is emptied or
 * cancelled. Characters bound to nothing do nothing while keys act.
 */
void rofi_view_set_keys_when_empty(gboolean on);

/**
 * @param state The view.
 *
 * @returns TRUE when plain characters type into the filter rather than run
 * their key binding (see rofi_view_set_keys_when_empty()).
 */
gboolean rofi_view_keys_type(const RofiViewState *state);

/**
 * @param line The mode line.
 * @param data The data given with the source.
 *
 * @returns markup for the details panel, or NULL for none.
 */
typedef const char *(*RofiViewDetailsSource)(unsigned int line, void *data);

/**
 * @param line The row's index in the mode.
 * @param data The data given with the source.
 *
 * @returns the row's rank: rows with a higher rank come first, 0 for none.
 */
typedef double (*RofiViewRankSource)(unsigned int line, void *data);

/**
 * @param mode The mode the ranks belong to.
 * @param source Gives a row's rank, NULL to stop.
 * @param data Passed to source.
 *
 * Rank the mode's rows (dmenu -history). Without a filter, or with sorting
 * off, rows with a higher rank come first and the others keep their order;
 * with sorting on, the rank orders rows that match equally well.
 */
void rofi_view_set_rank_source(const Mode *mode, RofiViewRankSource source,
                               void *data);

/**
 * @param mode The mode the details belong to.
 * @param source Gives a row's details, NULL to stop.
 * @param data Passed to source.
 *
 * Set where the `details` widget gets the highlighted row's text from. Without
 * one (or when a row has none) it shows the row's full text when the list cuts
 * it short.
 */
void rofi_view_set_details_source(const Mode *mode,
                                  RofiViewDetailsSource source, void *data);

/**
 * @param mode The mode the previews belong to.
 * @param source Gives a row's preview image (file or icon name), NULL to
 * stop.
 * @param data Passed to source.
 *
 * Set where the `preview` widget gets the highlighted row's image from.
 */
void rofi_view_set_preview_source(const Mode *mode,
                                  RofiViewDetailsSource source, void *data);

/**
 * @param line The mode line.
 * @param filter The text typed in the entry.
 * @param data The data given with the command.
 *
 * @returns the shell command to run for the row (placeholders already
 * filled in), or NULL for none; freed by the view with g_free().
 */
typedef char *(*RofiViewPreviewCommandFn)(unsigned int line, const char *filter,
                                          void *data);

/** A mode's command filling the `preview-text` widget. */
typedef struct {
  /** Gives the command for a row. */
  RofiViewPreviewCommandFn command;
  /** Passed to command. */
  void *data;
  /** Wait this long after the highlight settles before running it. */
  unsigned int delay_ms;
  /** The output is pango markup, not terminal text with ANSI colors. */
  gboolean markup;
} RofiViewPreviewCommand;

/**
 * @param mode The mode the rows belong to.
 * @param pc The command for the highlighted row (copied), NULL to stop.
 *
 * Set the command whose output fills the `preview-text` widget. It runs in
 * the background once the highlight settles; a run still going when the
 * highlight moves on is killed. Outputs are cached by command.
 */
void rofi_view_set_preview_command(const Mode *mode,
                                   const RofiViewPreviewCommand *pc);

/**
 * @param mode The mode the rows belong to.
 * @param source Gives a row's step size (e.g. `1`), NULL for rows that do
 * not step; NULL to stop.
 * @param data Passed to source.
 *
 * Rows with a step take Left/Right (with an empty entry) and the wheel over
 * them: the view returns kb-custom-18 (down) or kb-custom-19 (up) with the
 * signed step as the clicked value (see rofi_set_clicked_step()).
 */
void rofi_view_set_step_source(const Mode *mode, RofiViewDetailsSource source,
                               void *data);

/**
 * @param state The view (may be NULL).
 *
 * The pointer left the window: nothing is hovered any more.
 */
void rofi_view_pointer_leave(RofiViewState *state);

/**
 * @param mode The mode the path belongs to.
 * @param crumbs The path from the root, NULL terminated (copied); NULL or
 * empty to hide the breadcrumb.
 *
 * Set the path shown by the `breadcrumb` widget while mode is shown.
 */
void rofi_view_set_breadcrumb(const Mode *mode, const char *const *crumbs);

/**
 * @param state the Menu handle
 *
 * Update the state if needed.
 */
void rofi_view_maybe_update(RofiViewState *state);
void rofi_view_temp_configure_notify(RofiViewState *state,
                                     xcb_configure_notify_event_t *xce);
void rofi_view_temp_click_to_exit(RofiViewState *state, xcb_window_t target);
/**
 * Update the state if needed.
 */
void rofi_view_frame_callback(void);
/**
 * @param state the Menu handle
 *
 * @returns returns if this state is completed.
 */
unsigned int rofi_view_get_completed(const RofiViewState *state);
/**
 * @param state the Menu handle
 *
 * @returns the raw user input.
 */
const char *rofi_view_get_user_input(const RofiViewState *state);

/**
 * @param state The Menu Handle
 * @param selected_line The line to select.
 *
 * Select a line.
 */
void rofi_view_set_selected_line(RofiViewState *state,
                                 unsigned int selected_line);

/**
 * @param state The Menu Handle
 *
 * Get the selected line.
 *
 * @returns the selected line or UINT32_MAX if none selected.
 */
unsigned int rofi_view_get_selected_line(const RofiViewState *state);

/**
 * @param state The Menu Handle
 * @param line  A row's index in the mode
 *
 * Flash a row: the theme's `flash-color` covers it and fades out over the
 * listview's `flash-duration`. One row flashes at a time.
 */
void rofi_view_flash_line(RofiViewState *state, unsigned int line);

/**
 * @param state The Menu Handle
 *
 * @returns the index in the mode of the row that flashes, UINT32_MAX for none.
 */
unsigned int rofi_view_get_flash_line(const RofiViewState *state);

/**
 * @param state The Menu Handle
 * @param line  The flashing row's new index in the mode, UINT32_MAX when it
 *              is gone
 *
 * Rows were replaced: the flash goes on on row `line`, or ends.
 */
void rofi_view_flash_moved(RofiViewState *state, unsigned int line);

/**
 * @param state The Menu Handle
 *
 * The row under the highlight now (unlike rofi_view_get_selected_line(),
 * which is set when the menu closes or by rofi_view_set_selected_line()).
 *
 * @returns the highlighted row's index in the mode, or UINT32_MAX for none.
 */
unsigned int rofi_view_get_highlighted_line(const RofiViewState *state);

/**
 * @param state The Menu Handle
 * @param line  A row's index in the mode
 *
 * @returns TRUE when the row passes the filter (is in the list).
 */
gboolean rofi_view_line_is_shown(const RofiViewState *state, unsigned int line);

/**
 * @param state The Menu Handle
 *
 * Reread the mode's rows and filter them now, instead of on the next idle
 * pass as rofi_view_reload() does, so the caller can place the highlight in
 * the new list.
 */
void rofi_view_reload_now(RofiViewState *state);

/**
 * @param state The Menu Handle
 *
 * The rows loaded next are another menu's: highlight the first one and scroll
 * to it, whatever was highlighted or in sight before. Call it before the
 * reload, whose first frame would scroll for the old highlight.
 */
void rofi_view_restart_list(RofiViewState *state);

/**
 * @param hold TRUE to draw nothing until called with FALSE
 *
 * For changes that come several at a time: what would be drawn after each is
 * drawn once, when the main loop has nothing more urgent to do.
 */
void rofi_view_hold_draws(gboolean hold);

/**
 * @param state The Menu Handle
 * @param height The height the widgets ask for.
 *
 * Limit the height of a window without one in the theme to max-window-height
 * percent of the monitor's, less what would show only a part of a row.
 *
 * @returns the height to give the window.
 */
int rofi_view_limit_height(const RofiViewState *state, int height);

/**
 * @param state The Menu Handle
 * @param orientation The axis to measure along
 *
 * The distance from one list element to the next along the axis.
 *
 * @returns the distance in pixels, or 0 if the menu shows no list elements.
 */
unsigned int rofi_view_get_element_pitch(const RofiViewState *state,
                                         RofiOrientation orientation);
/**
 * @param state The Menu Handle
 *
 * Restart the menu so it can be displayed again.
 * Resets RofiViewState::quit and RofiViewState::retv.
 */
void rofi_view_restart(RofiViewState *state);

/**
 * @param state The handle to the view
 * @param scope The scope of the action
 * @param action The action
 *
 * @returns TRUE if action was handled.
 */
gboolean rofi_view_check_action(RofiViewState *state, BindingsScope scope,
                                guint action);

/**
 * @param state The handle to the view
 * @param scope The scope of the action
 * @param action The action
 */
void rofi_view_trigger_action(RofiViewState *state, BindingsScope scope,
                              guint action);

/**
 * @param state The handle to the view
 *
 * Free's the memory allocated for this handle.
 * After a call to this function, state is invalid and can no longer be used.
 */
void rofi_view_free(RofiViewState *state);
/** @} */
/**
 * @defgroup ViewGlobal ViewGlobal
 * @ingroup View
 *
 * Global menu view functions.
 * These do not work on the view itself but modifies the global state.
 * @{
 */

/**
 * @param state The view to keep.
 *
 * Drop every other view (error dialogs) over or under this one, which
 * becomes the active view when another covered it.
 */
void rofi_view_free_others(RofiViewState *state);

/**
 * Get the current active view Handle.
 *
 * @returns the active view handle or NULL
 */
RofiViewState *rofi_view_get_active(void);

/**
 * Get the current active textbox with the user input.
 *
 * @returns the active textbox or NULL
 */
textbox *rofi_view_get_active_text(void);

/**
 * @param state the new active view handle.
 *
 * Set the current active view Handle, If NULL passed a queued  view is popped
 * from stack.
 *
 */

void rofi_view_set_active(RofiViewState *state);

/**
 * @param state remove view handle.
 *
 * remove state handle from queue, if current view, pop view from
 * stack.
 *
 */
void rofi_view_remove_active(RofiViewState *state);
/**
 * @param msg The error message to show.
 * @param markup The error message uses pango markup.
 *
 * The error message to show.
 */
int rofi_view_error_dialog(const char *msg, int markup);

/**
 * Queue a redraw.
 * This triggers a X11 Expose Event.
 */
void rofi_view_queue_redraw(void);

/**
 * @param state The view to redraw.
 *
 * Mark every widget of the view for redrawing and queue the redraw, for
 * changes no widget noticed itself (e.g. a theme change at runtime).
 */
void rofi_view_queue_full_redraw(RofiViewState *state);

/**
 * @param state The open menu.
 *
 * Rebuild the widget tree from the current theme (after a theme change):
 * shape, sizes, the widget list and `enabled` follow. The rows, typed text
 * and cursor, highlight and overlay are kept; the window resizes to fit.
 */
void rofi_view_relayout(RofiViewState *state);

void rofi_view_calculate_window_position(RofiViewState *state);

/**
 * Cleanup internal data of the view.
 */
void rofi_view_cleanup(void);

/**
 * @param state The handle to the view
 *
 * Get the mode currently displayed by the view.
 *
 * @returns the mode currently displayed by the view
 */
Mode *rofi_view_get_mode(RofiViewState *state);

/**
 * Unmap the current view.
 */
void rofi_view_hide(void);

/**
 * Indicate the current view needs to reload its data.
 * This can only be done when *more* information is available.
 *
 * The reloading happens 'lazy', multiple calls might be handled at once.
 */
void rofi_view_reload(void);

/**
 * @param state The handle to the view
 * @param mode The new mode to display
 *
 * Change the current view to show a different mode.
 */
void rofi_view_switch_mode(RofiViewState *state, Mode *mode);

/**
 * @param state The handle to the view
 * @param text An UTF-8 encoded character array with the text to overlay.
 *
 * Overlays text over the current view. Passing NULL for text hides the overlay.
 */
void rofi_view_set_overlay(RofiViewState *state, const char *text);
/**
 * @param state The handle to the view
 * @param text An UTF-8 encoded character array with the text to overlay.
 *
 * Overlays text over the current view. Passing NULL for text hides the overlay.
 * This message is automatically removed after X seconds.
 */
void rofi_view_set_overlay_timeout(RofiViewState *state, const char *text);

/**
 * @param state The handle to the view.
 *
 * Clears the user entry box, set selected to 0.
 */
void rofi_view_clear_input(RofiViewState *state);

/**
 * @param menu_flags The state of the new window.
 *
 * Creates the internal 'Cached' window that gets reused between views.
 * TODO: Internal call to view exposed.
 */
void __create_window(MenuFlags menu_flags);

/**
 * Get the handle of the main window.
 *
 * @returns the xcb_window_t for rofi's view or XCB_WINDOW_NONE.
 */
xcb_window_t rofi_view_get_window(void);
/** @} */

/**
 * @defgroup ViewThreadPool ViewThreadPool
 * @ingroup View
 *
 * The view can (optionally) keep a set of worker threads around to parallize
 * work. This includes filtering and sorting.
 *
 * @{
 */
/**
 * Initialize the threadpool
 */
void rofi_view_workers_initialize(void);
/**
 * Stop all threads and free the resources used by the threadpool
 */
void rofi_view_workers_finalize(void);

/**
 * @param width the width of the monitor.
 * @param height the height of the monitor.
 *
 * Return the current monitor workarea.
 *
 */
void rofi_view_get_current_monitor(int *width, int *height);

/**
 * Takes a screenshot.
 */
void rofi_capture_screenshot(void);

/**
 * Count a drawn frame of the window (called by the display backends).
 */
void rofi_view_frame_drawn(void);

/**
 * @returns the number of frames of the window drawn so far.
 */
unsigned int rofi_view_get_frames_drawn(void);

/**
 * @returns TRUE while the active view's preview command is waiting to run
 * or running (its output not shown yet).
 */
gboolean rofi_view_preview_text_pending(void);
/**
 * Set the window title.
 */
void rofi_view_set_window_title(const char *title);

void rofi_view_set_size(RofiViewState *state, gint width, gint height);

void rofi_view_get_size(RofiViewState *state, gint *width, gint *height);

void rofi_view_ping_mouse(RofiViewState *state);

void rofi_view_set_window_title(const char *title);
void rofi_view_pool_refresh(void);

void rofi_view_get_menu_rect(int *x, int *y, int *w, int *h);

void rofi_view_set_cursor(RofiCursorType type);


/**
 * Input history
 */

void input_history_save(void);
void input_history_initialize(void);

struct _view_proxy;

/* Implementations */
extern const struct _view_proxy *xcb_view_proxy;
#ifdef ENABLE_WAYLAND
extern const struct _view_proxy *wayland_view_proxy;
#endif

void view_init(const struct _view_proxy *view_in);

/**
  @param state The window state handle
  @param mode The pango ellipsize mode to user
 * set ellipsize mode to start.
 */
void rofi_view_ellipsize_listview(RofiViewState *state,
                                  PangoEllipsizeMode mode);

/**
 * @param new_x New XIM window x pos
 * @param new_y New XIM window y pos
 *
 * Updates the XIM window position to new_x and new_y, relative to the
 * main_window
 */
gboolean rofi_set_im_window_pos(int new_x, int new_y);

// Cancel the current view
void rofi_view_cancel(RofiViewState *state);

/**
 * @param wid to test.
 * @param action the action done.
 * @param x [unused]
 * @param y [unsued]
 * @param user_data
 *
 * textbux widget trigger action function.
 *
 * @return the result.
 */
WidgetTriggerActionResult textbox_button_trigger_action(
    widget *wid, MouseBindingMouseDefaultAction action, G_GNUC_UNUSED gint x,
    G_GNUC_UNUSED gint y, G_GNUC_UNUSED void *user_data);

/** @} */
#endif
