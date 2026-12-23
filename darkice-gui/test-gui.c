/* DarkSnow GTK regression tests. Distributed under the same license as DarkSnow. */
#include "global.h"
#include "config_files.h"
#include "interface.h"

#include <glib/gstdio.h>
#include <string.h>

int darksnow_main(int argc, char **argv);
static char *program;

static void set(GtkWidget *widget, const char *value) {
  if (GTK_IS_COMBO_BOX(widget)) widget = gtk_bin_get_child(GTK_BIN(widget));
  gtk_entry_set_text(GTK_ENTRY(widget), value);
}

static gboolean has_log(const char *message) {
  GtkTextIter start, end;
  gtk_text_buffer_get_bounds(buffer, &start, &end);
  g_autofree char *log = gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
  return strstr(log, message) != NULL;
}

static void wait_for_log(const char *message) {
  gint64 deadline = g_get_monotonic_time() + 8 * G_TIME_SPAN_SECOND;
  while (!has_log(message) && g_get_monotonic_time() < deadline) {
    g_main_context_iteration(NULL, FALSE);
    g_usleep(1000);
  }
  g_assert_true(has_log(message));
}

static void wait_for_stop(void) {
  gint64 deadline = g_get_monotonic_time() + 8 * G_TIME_SPAN_SECOND;
  while (!gtk_widget_get_sensitive(button_start) && g_get_monotonic_time() < deadline) {
    g_main_context_iteration(NULL, FALSE);
    g_usleep(1000);
  }
  g_assert_true(gtk_widget_get_sensitive(button_start));
  g_assert_false(gtk_widget_get_sensitive(button_stop));
}

static gboolean exercise(gpointer unused) {
  /* The About dialog uses the window icon even before make install. */
  g_assert_true(GDK_IS_PIXBUF(gtk_window_get_icon(GTK_WINDOW(window))));
  g_autoptr(GError) error = NULL;
  g_autofree char *saved = g_build_filename(g_get_home_dir(), "radio.cfg", NULL);
  g_autofree char *description = g_strnfill(400, 'a');
  set(entry_server, "localhost");
  set(entry_port, "8000");
  set(entry_mountpoint, "/radio.loas");
  set(entry_pass, "test=1#2");
  set(entry_description, description);
  set(combo_device, "jack_auto");
  set(combo_format, "xaac");
  set(combo_bitrate, "32");
  set(combo_channel, "2 - Stereo");
  g_assert_true(darksnow_config_store(saved, &error));
  set(entry_description, "");
  g_assert_true(darksnow_config_load(saved, &error));
  g_assert_cmpstr(field_text(entry_description), ==, description);
  g_assert_cmpstr(field_text(entry_pass), ==, "test=1#2");
  g_assert_cmpstr(field_text(entry_genre), ==, "");
  g_assert_true(g_file_set_contents(saved, "server=changed\nmalformed\n", -1, NULL));
  g_assert_false(darksnow_config_load(saved, &error));
  g_clear_error(&error);
  g_assert_cmpstr(field_text(entry_server), ==, "localhost");

  gtk_button_clicked(GTK_BUTTON(button_start));
  g_assert_true(gtk_widget_get_sensitive(button_start));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  set(entry_description, "");
  gtk_button_clicked(GTK_BUTTON(button_start));
  g_assert_false(gtk_widget_get_sensitive(button_start));
  g_assert_true(gtk_widget_get_sensitive(button_stop));
  wait_for_log("stream ready");
  g_assert_true(has_log("diagnostic"));
  g_assert_cmpint(gtk_text_buffer_get_char_count(buffer), <=, 128 * 1024);
  g_autofree char *cfg = NULL;
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "device = jack_auto\n"));
  g_assert_nonnull(strstr(cfg, "format = xaac\n"));
  g_assert_nonnull(strstr(cfg, "mountPoint = radio.loas\n"));
  g_assert_nonnull(strstr(cfg, "password = test=1#2\n"));
  GStatBuf st;
  g_assert_cmpint(g_stat(darkice_cfg, &st), ==, 0);
  g_assert_cmpint(st.st_mode & 077, ==, 0);
  gtk_button_clicked(GTK_BUTTON(button_detail));
  g_assert_false(gtk_widget_get_visible(scroll_text));
  gtk_button_clicked(GTK_BUTTON(button_stop));
  wait_for_stop();

  set(combo_icecast, "Icecast 2 (TLS)");
  set(combo_device, "hw:CARD=Audio,DEV=1");
  set(combo_bitspersample, "24 (S24_3LE)");
  g_assert_false(darkice_config_store(&error)); /* xaac expects 16 bits */
  g_clear_error(&error);
  set(combo_format, "ogg/flac");
  g_assert_true(darksnow_config_store(saved, &error));
  set(combo_icecast, "Icecast 2");
  g_assert_true(darksnow_config_load(saved, &error));
  g_assert_true(darkice_config_store(&error));
  g_clear_pointer(&cfg, g_free);
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "[icecast2-0]\n"));
  g_assert_nonnull(strstr(cfg, "server = tls://localhost\n"));
  g_assert_nonnull(strstr(cfg, "sampleFormat = S24_3LE\n"));
  g_assert_nonnull(strstr(cfg, "bitsPerSample = 24\n"));
  g_assert_nonnull(strstr(cfg, "format = flac\n"));

  set(combo_bitspersample, "16");
  set(combo_icecast, "Icecast 1");
  g_assert_true(darkice_config_store(&error));
  g_clear_pointer(&cfg, g_free);
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "[icecast-0]\n"));
  g_assert_nonnull(strstr(cfg, "format = mp3\n"));

  set(combo_format, "xaac");
  set(combo_icecast, "File");
  set(entry_localdump, "/tmp/test recording.loas");
  set(combo_verbosity, "9");
  gtk_button_clicked(GTK_BUTTON(button_start));
  wait_for_stop();
  g_assert_true(has_log("encoder failed"));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  g_clear_pointer(&cfg, g_free);
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "[file-0]\n"));
  g_assert_nonnull(strstr(cfg, "fileName = /tmp/test recording.loas\n"));
  g_assert_null(strstr(cfg, "password"));
  g_assert_cmpint(g_remove(program), ==, 0);
  gtk_button_clicked(GTK_BUTTON(button_start));
  g_assert_true(gtk_widget_get_sensitive(button_start));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  g_assert_true(has_log("darkice"));

  g_remove(saved);
  g_remove(darksnow_cfg);
  g_remove(darkice_cfg);
  gtk_main_quit();
  return G_SOURCE_REMOVE;
}

int main(int argc, char **argv) {
  g_autofree char *dir = g_dir_make_tmp("darksnow-XXXXXX", NULL);
  g_assert_nonnull(dir);
  g_autofree char *home = g_build_filename(dir, "a long home directory for testing DarkSnow with spaces and UTF-8 rádio", NULL);
  g_autofree char *config_dir = g_build_filename(home, ".darksnow", NULL);
  g_setenv("HOME", home, TRUE);
  g_setenv("PATH", dir, TRUE);
  g_setenv("LC_ALL", "C.UTF-8", TRUE);
  program = g_build_filename(dir, "darkice", NULL);
  const char *stub =
      "#!/bin/sh\n"
      "[ \"$#\" = 4 ] && [ \"$1\" = -v ] && [ \"$3\" = -c ] && "
      "[ \"$4\" = \"$HOME/.darksnow/darkice.cfg\" ] || exit 2\n"
      "if [ \"$2\" = 9 ]; then echo 'encoder failed' >&2; exit 1; fi\n"
      "i=0; while [ $i -lt 2000 ]; do "
      "printf '%0100d\\n' $i; i=$((i + 1)); done\n"
      "echo diagnostic >&2\n"
      "echo 'stream ready'\n"
      "exec /bin/sleep 15\n";
  g_assert_true(g_file_set_contents(program, stub, -1, NULL));
  g_assert_cmpint(g_chmod(program, 0700), ==, 0);
  g_idle_add(exercise, NULL);
  int result = darksnow_main(argc, argv);
  g_free(program);
  g_rmdir(config_dir);
  g_rmdir(home);
  g_rmdir(dir);
  return result;
}
