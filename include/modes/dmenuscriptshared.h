#ifndef ROFI_MODES_DMENU_SCRIPT_SHARED_H
#define ROFI_MODES_DMENU_SCRIPT_SHARED_H

#include <glib.h>
#include <mode.h>
#include <stdint.h>

typedef struct {
  /** Entry content. (visible part) */
  char *entry;

  /** Display */
  char *display;

  /** Icon name to display. */
  char **icon_name;
  /** Async icon fetch handler. */
  uint32_t icon_fetch_uid;
  uint32_t icon_fetch_size;
  guint icon_fetch_scale;
  /** Current fallback icon index being tried */
  int icon_fallback_index;
  /** Hidden meta keywords. */
  char *meta;

  /** info */
  char *info;

  /** non-selectable */
  gboolean nonselectable;

  /** Highlightable, but accepting it (or a custom key on it) is refused. */
  gboolean disabled;

  /** permanent */
  gboolean permanent;

  /** -multi-select: checked from the start (the `selected` row option). */
  gboolean selected;

  /** urgent */
  gboolean urgent;
  /** active */
  gboolean active;

  /** Key that picks this row while the filter is empty (hotkey option). */
  char *hotkey;

  /** Markup for the details panel while this row is highlighted. */
  char *details;

  /** Image (file or icon name) for the preview widget while highlighted. */
  char *preview;

  /** Step size: Left/Right (or the wheel) step this row's value. */
  char *step;
} DmenuScriptEntry;
/**
 * @param sw Unused
 * @param entry The entry to update.
 * @param buffer The buffer to parse.
 * @param length The buffer length.
 *
 * Updates entry with the parsed values from buffer.
 */
void dmenuscript_parse_entry_extras(G_GNUC_UNUSED Mode *sw,
                                    DmenuScriptEntry *entry, char *buffer,
                                    size_t length);

/**
 * @param list The entries.
 * @param length The number of entries.
 * @param key The key pressed.
 *
 * @returns the first entry whose hotkey is key, or -1.
 */
int dmenuscript_find_hotkey(const DmenuScriptEntry *list, unsigned int length,
                            const char *key);

/**
 * @param list The rows.
 * @param length The number of rows.
 *
 * @returns what tells the rows apart: each one's info when it has one, else
 * its text. Free with g_hash_table_unref().
 */
GHashTable *dmenuscript_row_ids(const DmenuScriptEntry *list,
                                unsigned int length);

/**
 * @param list The new rows.
 * @param length The number of rows.
 * @param old_ids dmenuscript_row_ids() of the rows they replace.
 *
 * @returns TRUE when none of the rows was there before: another menu's.
 */
gboolean dmenuscript_rows_all_new(const DmenuScriptEntry *list,
                                  unsigned int length, GHashTable *old_ids);

/**
 * @param value The option value: accept, select or off.
 * @param accept Set to whether the hotkeys accept their row.
 *
 * Parse a hotkeys-when-empty value.
 *
 * @returns FALSE for off (or an unknown value, with a warning).
 */
gboolean dmenuscript_parse_hotkeys_mode(const char *value, gboolean *accept);
/**
 * @param tmpl The preview command, with {s}, {i}, {info} and {q}.
 * @param list The rows.
 * @param length The number of rows.
 * @param line The highlighted row.
 * @param filter The text typed in the entry.
 *
 * Fill in the preview command's placeholders for a row, each shell quoted:
 * {s} the row text, {i} its index, {info} its info option, {q} the filter.
 *
 * @returns the command (free with g_free()), or NULL without one.
 */
char *dmenuscript_preview_command(const char *tmpl,
                                  const DmenuScriptEntry *list,
                                  unsigned int length, unsigned int line,
                                  const char *filter);

#endif // ROFI_MODES_DMENU_SCRIPT_SHARED_H
