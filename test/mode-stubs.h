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

/**
 * Stubs for the symbols a mode's source file links against when a test
 * includes it directly. Include once per test executable, after the mode.
 */
#ifndef ROFI_TEST_MODE_STUBS_H
#define ROFI_TEST_MODE_STUBS_H

#ifndef ROFI_TEST_WITH_THEME_PARSER
// Tests that link the real lexer and parser define this to keep theirs.
ThemeWidget *rofi_theme = NULL;
#endif
const char *cache_dir = NULL;
void rofi_view_reload(void) {}
uint32_t rofi_icon_fetcher_query(G_GNUC_UNUSED const char *name,
                                 G_GNUC_UNUSED const int size) {
  return 0;
}
uint32_t rofi_icon_fetcher_query_advanced(G_GNUC_UNUSED const char *name,
                                          G_GNUC_UNUSED const int wsize,
                                          G_GNUC_UNUSED const int hsize) {
  return 0;
}
cairo_surface_t *rofi_icon_fetcher_get(G_GNUC_UNUSED const uint32_t uid) {
  return NULL;
}
gboolean rofi_icon_fetcher_file_is_image(G_GNUC_UNUSED const char *const path) {
  return FALSE;
}
void rofi_clear_error_messages(void) {}
void rofi_clear_warning_messages(void) {}
#ifndef ROFI_TEST_WITH_THEME_PARSER
gboolean rofi_theme_parse_string(G_GNUC_UNUSED const char *string) {
  return FALSE;
}
#endif
double textbox_get_estimated_char_height(void) { return 12.0; }
double textbox_get_estimated_ch(void) { return 9.0; }
void rofi_view_get_current_monitor(int *width, int *height) {
  *width = 1920;
  *height = 1080;
}
void rofi_add_error_message(G_GNUC_UNUSED GString *msg) {}
void rofi_add_warning_message(G_GNUC_UNUSED GString *msg) {}
int rofi_view_error_dialog(const char *msg, G_GNUC_UNUSED int markup) {
  fputs(msg, stderr);
  return TRUE;
}
int monitor_active(G_GNUC_UNUSED workarea *mon) { return 0; }
void display_startup_notification(
    G_GNUC_UNUSED RofiHelperExecuteContext *context,
    G_GNUC_UNUSED GSpawnChildSetupFunc *child_setup,
    G_GNUC_UNUSED gpointer *user_data) {}
guint display_scale(void) { return 1; }
void rofi_set_return_code(G_GNUC_UNUSED int code) {}

#endif // ROFI_TEST_MODE_STUBS_H
