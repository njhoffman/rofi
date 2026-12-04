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

// Pull in the mode itself to reach its static get_file_browser().
#include "../source/modes/filebrowser.c"

#include "mode-stubs.h"
#include <assert.h>

static unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }

static FBFile *find(FileBrowserModePrivateData *pd, const char *name) {
  for (unsigned int i = 0; i < pd->array_length; i++) {
    if (g_strcmp0(pd->array[i].name, name) == 0) {
      return &(pd->array[i]);
    }
  }
  return NULL;
}

static void touch(const char *path) {
  assert(g_file_set_contents(path, "", 0, NULL));
}

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {
  char *tmp = g_dir_make_tmp("rofi-filebrowser-XXXXXX", NULL);
  assert(tmp != NULL);
  char *path = g_build_filename(tmp, "file", NULL);
  touch(path);
  g_free(path);
  path = g_build_filename(tmp, "dir", NULL);
  assert(g_mkdir(path, 0700) == 0);
  g_free(path);
  path = g_build_filename(tmp, "good", NULL);
  assert(symlink("file", path) == 0);
  g_free(path);
  path = g_build_filename(tmp, "gooddir", NULL);
  assert(symlink("dir", path) == 0);
  g_free(path);
  path = g_build_filename(tmp, "dangling", NULL);
  assert(symlink("no-such-target", path) == 0);
  g_free(path);
  path = g_build_filename(tmp, "selfloop", NULL);
  assert(symlink("selfloop", path) == 0);
  g_free(path);

  FileBrowserModePrivateData pd = {0};
  pd.current_dir = g_file_new_for_path(tmp);
  Mode mode = {0};
  mode_set_private_data(&mode, &pd);
  get_file_browser(&mode);

  FBFile *f = find(&pd, "file");
  TASSERT(f != NULL && !f->link && !f->broken && f->type == RFILE);
  f = find(&pd, "good");
  TASSERT(f != NULL && f->link && !f->broken && f->type == RFILE);
  f = find(&pd, "gooddir");
  TASSERT(f != NULL && f->link && !f->broken && f->type == DIRECTORY);
  f = find(&pd, "dangling");
  TASSERT(f != NULL && f->link && f->broken && f->type == RFILE);
  f = find(&pd, "selfloop");
  TASSERT(f != NULL && f->link && f->broken);
  f = find(&pd, "..");
  TASSERT(f != NULL && !f->broken);

  // Broken links keep the @ link marker in the list.
  unsigned int idx = (unsigned int)(find(&pd, "dangling") - pd.array);
  int state = 0;
  char *display = _get_display_value(&mode, idx, &state, NULL, TRUE);
  TASSERT(g_strcmp0(display, "@dangling") == 0);
  g_free(display);

  free_list(&pd);
  g_object_unref(pd.current_dir);

  char *cmd[] = {"rm", "-rf", tmp, NULL};
  g_spawn_sync(NULL, cmd, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL,
               NULL, NULL);
  g_free(tmp);
  return EXIT_SUCCESS;
}
