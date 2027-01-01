/* DarkSnow - GPL-2.0-or-later */
#include "backend.h"

Backend backend;

static char *find_darkice(const char *argv0) {
  const char *override = g_getenv("DARKICE_BIN");
  if (override && *override) return g_find_program_in_path(override);

  g_autofree char *exe = g_file_read_link("/proc/self/exe", NULL);
  if (!exe) exe = g_find_program_in_path(argv0);
  if (exe) {
    g_autofree char *dir = g_path_get_dirname(exe);
    g_autofree char *sibling = g_build_filename(dir, "darkice", NULL);
    if (g_file_test(sibling, G_FILE_TEST_IS_REGULAR) && g_file_test(sibling, G_FILE_TEST_IS_EXECUTABLE))
      return g_steal_pointer(&sibling);
#ifdef BUILD_DARKICE
    // In a combined build the two executables live in separate subdirectories.
    g_autofree char *name = g_path_get_basename(dir);
    if (g_str_equal(name, "darkice-gui")) {
      g_autofree char *absolute = g_canonicalize_filename(dir, NULL);
      g_autofree char *built = g_canonicalize_filename("../darkice/src/darkice", absolute);
      if (g_file_test(built, G_FILE_TEST_IS_REGULAR) && g_file_test(built, G_FILE_TEST_IS_EXECUTABLE))
        return g_steal_pointer(&built);
    }
#endif
  }
  return g_find_program_in_path("darkice");
}

static guint timeout_id;
static GCancellable *cancel;

static gboolean timeout(gpointer data) {
  timeout_id = 0;
  g_cancellable_cancel(cancel);
  g_subprocess_force_exit(G_SUBPROCESS(data));
  return G_SOURCE_REMOVE;
}

// Older versions reject --capabilities. Keep their editable choices and
// original command line rather than guessing features from the banner.
void backend_probe(const char *argv0, GAsyncReadyCallback callback, gpointer data) {
  backend.path = find_darkice(argv0);
  g_autoptr(GSubprocess) proc = NULL;
  if (backend.path)
    proc = g_subprocess_new(G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE,
                            NULL, backend.path, "--capabilities", NULL);
  if (!proc) {
    callback(NULL, NULL, data);
    return;
  }
  cancel = g_cancellable_new();
  timeout_id = g_timeout_add(2000, timeout, proc);
  g_subprocess_communicate_utf8_async(proc, NULL, cancel, callback, data);
}

void backend_finish(GSubprocess *proc, GAsyncResult *result) {
  if (!proc) return;
  g_clear_handle_id(&timeout_id, g_source_remove);
  g_clear_object(&cancel);
  g_autofree char *reply = NULL;
  if (!g_subprocess_communicate_utf8_finish(proc, result, &reply, NULL, NULL) ||
      !g_subprocess_get_successful(proc)) return;
  g_autoptr(GKeyFile) info = g_key_file_new();
  if (!g_key_file_load_from_data(info, reply, -1, G_KEY_FILE_NONE, NULL) ||
      g_key_file_get_integer(info, "darkice", "protocol", NULL) != 1) return;
  g_autofree char *version = g_key_file_get_string(info, "darkice", "version", NULL);
  g_auto(GStrv) formats = g_key_file_get_string_list(info, "darkice", "formats", NULL, NULL);
  g_auto(GStrv) inputs = g_key_file_get_string_list(info, "darkice", "inputs", NULL, NULL);
  if (!version || !*version || !formats || !formats[0] || !inputs) return;
  backend.version = g_steal_pointer(&version);
  backend.formats = g_steal_pointer(&formats);
  backend.inputs = g_steal_pointer(&inputs);
  backend.faac = g_key_file_get_boolean(info, "darkice", "faac", NULL);
  backend.faac_ps = g_key_file_get_boolean(info, "darkice", "faac_ps", NULL);
  backend.faac_usac = g_key_file_get_boolean(info, "darkice", "faac_usac", NULL);
  backend.tls = g_key_file_get_boolean(info, "darkice", "tls", NULL);
}

void backend_clear(void) {
  g_free(backend.path);
  g_free(backend.version);
  g_strfreev(backend.inputs);
  g_strfreev(backend.formats);
}

gboolean backend_format(const char *format) {
  return !backend.formats || g_strv_contains((const gchar *const *)backend.formats, format);
}

gboolean backend_input(const char *input) {
  return !backend.inputs || g_strv_contains((const gchar *const *)backend.inputs, input);
}
