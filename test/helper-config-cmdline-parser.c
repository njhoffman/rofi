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
#include "config.h"

#include "display.h"
#include "rofi-icon-fetcher.h"
#include "rofi.h"
#include "settings.h"
#include "widgets/textbox.h"
#include "xrmoptions.h"
#include <assert.h>
#include <glib.h>
#include <helper.h>
#include <locale.h>
#include <stdio.h>
#include <string.h>

static int test = 0;

#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }
#define TASSERTE(a, b)                                                         \
  {                                                                            \
    if ((a) == (b)) {                                                          \
      printf("Test %i passed (%s == %s) (%u == %u)\n", ++test, #a, #b, a, b);  \
    } else {                                                                   \
      printf("Test %i failed (%s == %s) (%u != %u)\n", ++test, #a, #b, a, b);  \
      abort();                                                                 \
    }                                                                          \
  }
#include "theme.h"
ThemeWidget *rofi_theme = NULL;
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
void rofi_clear_error_messages(void) {}
void rofi_clear_warning_messages(void) {}

gboolean rofi_theme_parse_string(G_GNUC_UNUSED const char *string) {
  return FALSE;
}

double textbox_get_estimated_char_height(void) { return 12.0; }
void rofi_view_get_current_monitor(int *width, int *height) {
  *width = 1920;
  *height = 1080;
}
double textbox_get_estimated_ch(void) { return 9.0; }
static unsigned int error_messages = 0;
static GString *last_error_message = NULL;
void rofi_add_error_message(GString *msg) {
  error_messages++;
  if (last_error_message != NULL) {
    g_string_free(last_error_message, TRUE);
  }
  last_error_message = msg;
}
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

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {

  if (setlocale(LC_ALL, "") == NULL) {
    fprintf(stderr, "Failed to set locale.\n");
    return EXIT_FAILURE;
  }
  char **list = NULL;
  int llength = 0;
  char *test_str = "{host} {terminal} -e bash -c \"{ssh-client} {host}; echo "
                   "'{terminal} {host}'\" -i -3 -u 4";
  helper_parse_setup(test_str, &list, &llength, "{host}", "chuck", "{terminal}",
                     "x-terminal-emulator", NULL);

  TASSERT(llength == 10);
  TASSERT(strcmp(list[0], "chuck") == 0);
  TASSERT(strcmp(list[1], "x-terminal-emulator") == 0);
  TASSERT(strcmp(list[2], "-e") == 0);
  TASSERT(strcmp(list[3], "bash") == 0);
  TASSERT(strcmp(list[4], "-c") == 0);
  TASSERT(strcmp(list[5], "ssh chuck; echo 'x-terminal-emulator chuck'") == 0);
  TASSERT(strcmp(list[6], "-i") == 0);
  TASSERT(strcmp(list[7], "-3") == 0);
  TASSERT(strcmp(list[8], "-u") == 0);
  TASSERT(strcmp(list[9], "4") == 0);

  cmd_set_arguments(llength, list);
  TASSERT(find_arg("-e") == 2);
  TASSERT(find_arg("-x") == -1);
  char *str;
  TASSERT(find_arg_str("-e", &str) == TRUE);
  TASSERT(str == list[3]);
  TASSERT(find_arg_str("-x", &str) == FALSE);
  // Should be unmodified.
  TASSERT(str == list[3]);

  unsigned int u = 1234;
  int d = -1234;
  TASSERT(find_arg_uint("-x", &u) == FALSE);
  TASSERT(u == 1234);
  TASSERT(find_arg_int("-x", &d) == FALSE);
  TASSERT(d == -1234);
  TASSERT(find_arg_uint("-u", &u) == TRUE);
  TASSERT(u == 4);
  TASSERT(find_arg_uint("-i", &u) == TRUE);
  TASSERT(u == 4294967293);
  TASSERT(find_arg_int("-i", &d) == TRUE);
  TASSERT(d == -3);

  // An option registered after parsing (keybindings, mode options) is set
  // from the backup list; a wrong type there must reach the error dialog.
  char *error = NULL;
  Property *p = rofi_theme_property_create(P_STRING);
  p->name = g_strdup("test-late-boolean");
  p->value.s = g_strdup("yes");
  TASSERT(config_parse_set_property(p, &error) == FALSE);
  TASSERT(error == NULL);
  rofi_theme_property_free(p);

  p = rofi_theme_property_create(P_INTEGER);
  p->name = g_strdup("test-late-number");
  p->value.i = 42;
  TASSERT(config_parse_set_property(p, &error) == FALSE);
  rofi_theme_property_free(p);

  unsigned int late_boolean = FALSE;
  TASSERT(error_messages == 0);
  config_parser_add_option(xrm_Boolean, "test-late-boolean",
                           (void **)&late_boolean, "test");
  TASSERT(error_messages == 1);
  TASSERT(strstr(last_error_message->str, "test-late-boolean") != NULL);
  TASSERT(late_boolean == FALSE);

  int late_number = 0;
  config_parser_add_option(xrm_Number, "test-late-number",
                           (void **)&late_number, "test");
  TASSERT(error_messages == 1);
  TASSERT(late_number == 42);

  // Options nothing registered are reported, except display-<mode>.
  // "e" was given on the test's command line above (-e), so it is skipped.
  const char *unknown_names[] = {"test-misspelled-option", "display-foo", "e"};
  for (unsigned int i = 0; i < G_N_ELEMENTS(unknown_names); i++) {
    p = rofi_theme_property_create(P_STRING);
    p->name = g_strdup(unknown_names[i]);
    p->value.s = g_strdup("x");
    TASSERT(config_parse_set_property(p, &error) == FALSE);
    rofi_theme_property_free(p);
  }
  TASSERT(config_parser_warn_unknown_options() == 1);

  // helper_parse_setup_args(): values stay inside the argument of their key,
  // as is: not split on spaces, quotes and $() not interpreted, keys inside
  // a value not replaced again.
  {
    const char *entry = "it's \"a  b\" {host} $(c) \\";
    char **hargs = NULL;
    int hlen = 0;
    TASSERT(helper_parse_setup_args(
                "select.sh {entry} '{entry}' \"x {entry}\" sh -c 'echo "
                "{entry}' {host} {missing}",
                &hargs, &hlen, "{entry}", entry, "{host}", "chuck",
                (char *)0) == TRUE);
    TASSERT(hlen == 9);
    TASSERT(strcmp(hargs[0], "select.sh") == 0);
    TASSERT(strcmp(hargs[1], entry) == 0);
    TASSERT(strcmp(hargs[2], entry) == 0);
    TASSERT(strcmp(hargs[3], "x it's \"a  b\" {host} $(c) \\") == 0);
    TASSERT(strcmp(hargs[4], "sh") == 0);
    TASSERT(strcmp(hargs[5], "-c") == 0);
    TASSERT(strcmp(hargs[6], "echo it's \"a  b\" {host} $(c) \\") == 0);
    TASSERT(strcmp(hargs[7], "chuck") == 0);
    // A key with no value is replaced with nothing.
    TASSERT(strcmp(hargs[8], "") == 0);
    g_strfreev(hargs);
    // No keys at all, and an empty value.
    hargs = NULL;
    TASSERT(helper_parse_setup_args("cancel.sh 'a b'", &hargs, &hlen,
                                    (char *)0) == TRUE);
    TASSERT(hlen == 2 && strcmp(hargs[1], "a b") == 0);
    g_strfreev(hargs);
    hargs = NULL;
    TASSERT(helper_parse_setup_args("h {entry}", &hargs, &hlen, "{entry}", "",
                                    (char *)0) == TRUE);
    TASSERT(hlen == 2 && strcmp(hargs[1], "") == 0);
    g_strfreev(hargs);
  }

  config_xresource_free();
  g_string_free(last_error_message, TRUE);
  // Last: find_arg() reads the arguments set with cmd_set_arguments().
  g_strfreev(list);
}
