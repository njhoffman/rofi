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

#ifndef ROFI_LISTVIEW_H
#define ROFI_LISTVIEW_H

#include "widgets/textbox.h"
#include <pango/pango.h>

/**
 * @defgroup listview listview
 * @ingroup widget
 *
 * @{
 */

/**
 * Handle to the listview.
 * No internal fields should be accessed directly.
 */
typedef struct _listview listview;

/**
 * The scrolling type used in the list view
 */
typedef enum {
  /** Flip through the pages. */
  LISTVIEW_SCROLL_PER_PAGE,
  /** keep selected item centered */
  LISTVIEW_SCROLL_CONTINIOUS,
  /** move one line at a time, only when the selected item passes an edge */
  LISTVIEW_SCROLL_EDGE
} ScrollType;

/**
 * @param first The first line shown before (in lines: rows, or columns for a
 * grid packed vertically)
 * @param selected The line of the selected item
 * @param visible How many lines show at once
 * @param total How many lines there are
 * @param margin How many lines to keep in sight past the selected one, as far
 * as there are any (less when they do not fit on both sides)
 *
 * The first line to show so the selected line is in sight, moving as little
 * as possible from first: a selection below the last line shown makes it the
 * last, one above the first makes it the first, and the view never runs past
 * the end (as after the list shrinks).
 *
 * @returns the first line to show
 */
static inline unsigned int listview_edge_first(unsigned int first,
                                               unsigned int selected,
                                               unsigned int visible,
                                               unsigned int total,
                                               unsigned int margin) {
  if (visible == 0) {
    return 0;
  }
  margin = MIN(margin, (visible - 1) / 2);
  if (selected < first + margin) {
    first = selected > margin ? selected - margin : 0;
  } else if (selected + margin >= first + visible) {
    first = selected + margin - visible + 1;
  }
  unsigned int last_first = total > visible ? total - visible : 0;
  return first > last_first ? last_first : first;
}

/**
 * @param tb The textbox to set
 * @param ico The icon to set
 * @param entry The position of the textbox
 * @param udata User data
 * @param type The textbox font style to apply to this entry (normal, selected,
 * alternative row)
 * @param full If true Set both text and style.
 *
 * Update callback, this is called to set the value of each (visible) element.
 */
typedef void (*listview_update_callback)(textbox *tb, icon *ico,
                                         unsigned int entry, void *udata,
                                         TextBoxFontType *type, gboolean full);

/**
 * @param lv The listview
 * @param index the selected row
 * @param udata user data
 *
 * Selection changed callback.
 */
typedef void (*listview_selection_changed_callback)(listview *lv,
                                                    unsigned int index,
                                                    void *udata);
/**
 * Callback when a element is activated.
 */
typedef void (*listview_mouse_activated_cb)(listview *, gboolean, void *);


/**
 * Callback when current page is changed.
 */
typedef void (*listview_page_changed_cb)(void);


/**
 * @param parent The widget's parent.
 * @param name The name of the to be created widget.
 * @param cb The update callback.
 * @param page_cb The page change callback.
 * @param udata The user data to pass to the callback
 * @param eh The height of one element
 * @param reverse Reverse the listview order.
 *
 * @returns a new listview
 */
listview *listview_create(widget *parent, const char *name,
                          listview_update_callback cb,
                          listview_page_changed_cb page_cb, void *udata,
                          unsigned int eh, gboolean reverse);

/**
 * Set the selection changed callback.
 */
void listview_set_selection_changed_callback(
    listview *lv, listview_selection_changed_callback cb, void *udata);

/**
 * @param lv The listview handle
 * @param rows Number of elements
 *
 * Set the maximum number of elements to display.
 */
void listview_set_num_elements(listview *lv, unsigned int rows);

/**
 * @param lv The listview handle
 * @param selected The row index to select
 *
 * Select the row, if selected > the number of rows, it selects the last one.
 */
void listview_set_selected(listview *lv, unsigned int selected);

/**
 * @param lv The listview handle
 *
 * Returns the selected row.
 *
 * @returns the selected row.
 */
unsigned int listview_get_selected(listview *lv);

/**
 * @param lv The listview handle
 * @param orientation The axis to measure along
 *
 * The distance from one element to the next along the axis: the element size
 * plus the spacing.
 *
 * @returns the distance in pixels, or 0 if the listview shows no elements.
 */
unsigned int listview_get_element_pitch(listview *lv,
                                        RofiOrientation orientation);

/**
 * @param lv The listview handle
 *
 * Move the selection next element.
 * - Wrap around.
 */
void listview_nav_next(listview *lv);
/**
 * @param lv The listview handle
 *
 * Move the selection previous element.
 * - Wrap around.
 */
void listview_nav_prev(listview *lv);

/**
 * @param lv The listview handle
 *
 * Move the selection one row up.
 * - Wrap around.
 */
void listview_nav_up(listview *lv);
/**
 * @param lv listview handle.
 *
 * Move the selection one row down.
 * - Wrap around.
 */
void listview_nav_down(listview *lv);
/**
 * @param lv The listview handle
 *
 * Move the selection one column to the right.
 * - No wrap around.
 * - Do not move to top row when at start.
 */
void listview_nav_right(listview *lv);
/**
 * @param lv The listview handle
 *
 * Move the selection one column to the left.
 * - No wrap around.
 */
void listview_nav_left(listview *lv);
/**
 * @param lv The listview handle
 *
 * Move the selection one page down.
 * - No wrap around.
 * - Clip at top/bottom
 */
void listview_nav_page_next(listview *lv);

/**
 * @param lv The listview handle
 *
 * Move the selection one page up.
 * - No wrap around.
 * - Clip at top/bottom
 */
void listview_nav_page_prev(listview *lv);

/**
 * @param lv Handler to the listview object
 * @param enabled enable
 *
 * Hide the scrollbar.
 */
void listview_set_show_scrollbar(listview *lv, gboolean enabled);
/**
 * @param lv Handler to the listview object
 * @param width Width in pixels
 *
 * Set the width of the scrollbar
 */
void listview_set_scrollbar_width(listview *lv, unsigned int width);

/**
 * @param lv Handler to the listview object
 * @param cycle True for cycle mode
 *
 * Set cycle mode. On last entry go to first.
 */
void listview_set_cycle(listview *lv, gboolean cycle);
/**
 * @param lv Handler to the listview object
 * @param type ScrollType
 *
 * Set the scroll type ScrollType::LISTVIEW_SCROLL_CONTINIOUS,
 * ScrollType::LISTVIEW_SCROLL_PER_PAGE or ScrollType::LISTVIEW_SCROLL_EDGE
 */
void listview_set_scroll_type(listview *lv, ScrollType type);

/**
 * @param lv The listview
 * @param lines Lines to a notch of the wheel; 0 (the default) moves the
 * selection instead
 *
 * Make the wheel and the scrollbar move the rows in sight and leave the
 * selection, until a key or a click moves that.
 */
void listview_set_wheel_lines(listview *lv, unsigned int lines);

/**
 * @param lv The listview
 *
 * @returns TRUE when the wheel and the scrollbar move the rows in sight, see
 * listview_set_wheel_lines()
 */
gboolean listview_scrolls_view(const listview *lv);

/**
 * @param lv The listview
 * @param line The line to show first (the last ones always fill the list)
 *
 * Move the rows in sight, leaving the selection.
 */
void listview_scroll_to_line(listview *lv, unsigned int line);

/**
 * @param lv Handler to the listview object
 *
 * Start over at the first element, scrolled to it: the elements that follow
 * are another list. Calls no selection changed callback; setting the elements
 * does.
 */
void listview_restart(listview *lv);

/**
 * @param lv Handler to the listview object
 * @param cb The callback
 * @param udata User data
 *
 * Set the mouse activated callback.
 */
void listview_set_mouse_activated_cb(listview *lv,
                                     listview_mouse_activated_cb cb,
                                     void *udata);

/**
 * @param lv Handler to the listview object.
 *
 * Get the fixed-height property.
 *
 * @returns get fixed-height.
 */
gboolean listview_get_fixed_num_lines(listview *lv);

/**
 * @param lv Handler to the listview object.
 *
 * Set fixed num lines mode.
 */
void listview_set_fixed_num_lines(listview *lv);

/**
 * @param lv Handler to the listview object.
 * @param max_lines the maximum number of lines to display.
 *
 * Set the maximum number of lines to display.
 */
void listview_set_max_lines(listview *lv, unsigned int max_lines);

/**
 * @param lv Handler to the listview object.
 *
 * Set ellipsize mode.
 */
void listview_toggle_ellipsizing(listview *lv);

/**
 * @param lv Handler to the listview object.
 * @param mode The ellipsize mode to set.
 *
 * Set ellipsize mode on the listview.
 */

void listview_set_ellipsize(listview *lv, PangoEllipsizeMode mode);

/**
 * @param entry The row index in the list.
 * @param udata The listview's user data.
 *
 * @returns the text for the row's element-hotkey widget, or NULL for none.
 */
typedef const char *(*listview_hotkey_callback)(unsigned int entry,
                                                void *udata);

/**
 * @param lv The listview.
 * @param cb Gives each row's element-hotkey text.
 *
 * Set the source of the element-hotkey widgets' text.
 */
void listview_set_hotkey_callback(listview *lv, listview_hotkey_callback cb);

/**
 * @param lv The listview.
 * @param udata The listview's user data.
 *
 * Called after the listview drew its rows.
 */
typedef void (*listview_drawn_callback)(listview *lv, void *udata);

/**
 * @param lv The listview.
 * @param cb Called after each draw, NULL for none.
 *
 * Set the callback run after the rows are drawn (their sizes are final).
 */
void listview_set_drawn_callback(listview *lv, listview_drawn_callback cb);

/**
 * @param lv The listview.
 * @param entry The row under the pointer.
 * @param up TRUE for the wheel up, FALSE for down.
 * @param udata The listview's user data.
 *
 * @returns TRUE when the wheel event was used (the list does not scroll).
 */
typedef gboolean (*listview_wheel_callback)(listview *lv, unsigned int entry,
                                            gboolean up, void *udata);

/**
 * @param lv The listview.
 * @param cb Offered each wheel up/down over a row first, NULL for none.
 *
 * Set the callback that may take wheel events over rows.
 */
void listview_set_wheel_callback(listview *lv, listview_wheel_callback cb);

/**
 * @param lv The listview.
 * @param index The row (its position in the list shown).
 * @param udata The listview's user data.
 *
 * @returns how strongly the row flashes now, 0 (not at all) to 1.
 */
typedef double (*listview_flash_callback)(listview *lv, unsigned int index,
                                          void *udata);

/**
 * @param lv The listview.
 * @param cb Asked for each row drawn, NULL for none.
 *
 * Set the callback giving the strength of a row's flash.
 */
void listview_set_flash_callback(listview *lv, listview_flash_callback cb);

/**
 * @param lv The listview.
 *
 * @returns the element-text textbox of the highlighted row, or NULL when it
 * is not shown.
 */
textbox *listview_get_selected_textbox(listview *lv);

/**
 * @param lv Handler to the listview object.
 * @param filtered boolean indicating if list is filtered.
 *
 */
void listview_set_filtered(listview *lv, gboolean filtered);
/** @} */

#endif // ROFI_LISTVIEW_H
