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

// Pull in the mode itself to reach its static scan_dir().
#include "../source/modes/recursivebrowser.c"

#include <assert.h>
#include <signal.h>

static unsigned int test = 0;
#define TASSERT(a)                                                             \
  {                                                                            \
    assert(a);                                                                 \
    printf("Test %i passed (%s)\n", ++test, #a);                               \
  }

#include "mode-stubs.h"

/**
 * Run scan_dir on root and return a table of found file name -> count.
 * Names, not paths: which path a directory is reported under depends on
 * readdir order.
 */
static GHashTable *broken_names = NULL;

static GHashTable *scan(const char *root) {
  FileBrowserModePrivateData pd = {0};
  pd.async_queue = g_async_queue_new();
  pd.end_thread = FALSE;
  pd.pipefd2[0] = pd.pipefd2[1] = -1;

  GFile *dir = g_file_new_for_path(root);
  scan_dir(&pd, dir);
  g_object_unref(dir);

  GHashTable *found =
      g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
  FBFile *f = NULL;
  while ((f = g_async_queue_try_pop(pd.async_queue)) != NULL) {
    char *name = g_path_get_basename(f->path);
    if (f->broken) {
      g_hash_table_add(broken_names, g_strdup(name));
    }
    guint n = GPOINTER_TO_UINT(g_hash_table_lookup(found, name));
    g_hash_table_replace(found, name, GUINT_TO_POINTER(n + 1));
    g_free(f->path);
    g_free(f->name);
    g_free(f);
  }
  g_async_queue_unref(pd.async_queue);
  return found;
}

static guint count(GHashTable *found, const char *name) {
  return GPOINTER_TO_UINT(g_hash_table_lookup(found, name));
}

static void touch(const char *path) {
  assert(g_file_set_contents(path, "", 0, NULL));
}

int main(G_GNUC_UNUSED int argc, G_GNUC_UNUSED char **argv) {
  // A link loop that is not detected would hang: fail instead.
  alarm(20);

  char *tmp = g_dir_make_tmp("rofi-recursivebrowser-XXXXXX", NULL);
  assert(tmp != NULL);
  char *root = g_build_filename(tmp, "root", NULL);
  char *a = g_build_filename(root, "a", NULL);
  char *sub = g_build_filename(root, "sub", NULL);
  char *other = g_build_filename(tmp, "other", NULL);
  char *file1 = g_build_filename(a, "file1", NULL);
  char *file2 = g_build_filename(other, "file2", NULL);
  char *root_alias = g_build_filename(tmp, "root-alias", NULL);
  char *link;

  assert(g_mkdir_with_parents(a, 0700) == 0);
  assert(g_mkdir_with_parents(sub, 0700) == 0);
  assert(g_mkdir_with_parents(other, 0700) == 0);
  touch(file1);
  touch(file2);
  // tmp/root-alias -> tmp/root
  assert(symlink(root, root_alias) == 0);

  // Relative link to a directory outside the scanned tree.
  link = g_build_filename(sub, "up", NULL);
  assert(symlink("../../other", link) == 0);
  g_free(link);
  // Loops back to an ancestor, relative and absolute.
  link = g_build_filename(a, "back", NULL);
  assert(symlink("..", link) == 0);
  g_free(link);
  link = g_build_filename(root, "self", NULL);
  assert(symlink(root, link) == 0);
  g_free(link);
  // Same directory through a different path.
  link = g_build_filename(root, "via-alias", NULL);
  char *alias_a = g_build_filename(root_alias, "a", NULL);
  assert(symlink(alias_a, link) == 0);
  g_free(alias_a);
  g_free(link);

  // A dangling link and a link to itself: listed as files, marked broken.
  link = g_build_filename(root, "dangling", NULL);
  assert(symlink("no-such-target", link) == 0);
  g_free(link);
  link = g_build_filename(root, "selfloop", NULL);
  assert(symlink("selfloop", link) == 0);
  g_free(link);

  broken_names = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);

  // Run from an empty directory, so relative targets resolved against the
  // working directory (the old behavior) find nothing new to scan.
  char *empty = g_build_filename(tmp, "empty", NULL);
  assert(g_mkdir_with_parents(empty, 0700) == 0);
  char *cwd = g_get_current_dir();
  assert(chdir(empty) == 0);
  g_free(empty);

  GHashTable *found = scan(root);

  // The relative link resolves against its own directory.
  TASSERT(count(found, "file2") == 1);
  // Each directory is scanned once, whatever the path to it.
  TASSERT(count(found, "file1") == 1);
  TASSERT(count(found, "dangling") == 1);
  TASSERT(count(found, "selfloop") == 1);
  TASSERT(g_hash_table_size(found) == 4);
  TASSERT(g_hash_table_contains(broken_names, "dangling"));
  TASSERT(g_hash_table_contains(broken_names, "selfloop"));
  TASSERT(g_hash_table_size(broken_names) == 2);

  // Scanning through an aliased start path finds the same files once each.
  g_hash_table_destroy(found);
  found = scan(root_alias);
  TASSERT(count(found, "file1") == 1);
  TASSERT(count(found, "file2") == 1);
  TASSERT(g_hash_table_size(found) == 4);
  g_hash_table_destroy(found);
  g_hash_table_destroy(broken_names);

  assert(chdir(cwd) == 0);
  g_free(cwd);

  char *cmd[] = {"rm", "-rf", tmp, NULL};
  g_spawn_sync(NULL, cmd, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL, NULL, NULL,
               NULL, NULL);
  g_free(root_alias);
  g_free(file2);
  g_free(file1);
  g_free(other);
  g_free(sub);
  g_free(a);
  g_free(root);
  g_free(tmp);
  return EXIT_SUCCESS;
}
