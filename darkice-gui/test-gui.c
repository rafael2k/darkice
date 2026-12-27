/* DarkSnow GTK regression tests. Distributed under the same license as DarkSnow. */
#include "global.h"
#include "config_files.h"
#include "interface.h"

#include <glib/gstdio.h>
#include <string.h>

int darksnow_main(int argc, char **argv);
static char *program;

static void set(GtkWidget *widget, const char *value) {
  gtk_editable_set_text(field_entry(widget), value);
}

static void preset(GtkWidget *widget, const char *value) {
  g_assert_true(gtk_widget_activate_action(widget, "preset.select", "s", value));
  g_assert_cmpstr(field_text(widget), ==, value);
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
  /* Exercise the window action and bundled logo before make install. */
  GtkIconTheme *theme = gtk_icon_theme_get_for_display(gtk_widget_get_display(window));
  g_assert_true(gtk_icon_theme_has_icon(theme, gtk_window_get_icon_name(GTK_WINDOW(window))));
  g_assert_true(gtk_widget_activate_action(window, "win.about", NULL));
  GListModel *windows = gtk_window_get_toplevels();
  gboolean found = FALSE;
  for (guint i = 0; i < g_list_model_get_n_items(windows); i++) {
    g_autoptr(GtkWindow) dialog = g_list_model_get_item(windows, i);
    if (!GTK_IS_ABOUT_DIALOG(dialog)) continue;
    GtkAboutDialog *about = GTK_ABOUT_DIALOG(dialog);
    g_assert_true(GDK_IS_TEXTURE(gtk_about_dialog_get_logo(about)));
    g_assert_cmpstr(gtk_about_dialog_get_version(about), ==, VERSION);
    g_assert_cmpstr(gtk_about_dialog_get_copyright(about), ==, "Copyright © 2004–2027 Rafael Diniz");
    g_assert_cmpstr(gtk_about_dialog_get_website(about), ==,
                    "https://github.com/rafael2k/darkice#darksnow");
    g_assert_cmpint(gtk_about_dialog_get_license_type(about), ==, GTK_LICENSE_GPL_2_0);
    gtk_window_close(dialog);
    found = TRUE;
    break;
  }
  g_assert_true(found);
  g_autoptr(GError) error = NULL;
  g_autofree char *saved = g_build_filename(g_get_home_dir(), "radio.cfg", NULL);
  g_autofree char *description = g_strnfill(400, 'a');
  set(entry_server, "localhost");
  set(entry_port, "8000");
  set(entry_mountpoint, "/radio.loas");
  set(entry_pass, "test=1#2");
  set(entry_description, description);
  preset(combo_device, "jack_auto");
  gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbutton_adddate), TRUE);
  set(combo_format, "xaac");
  set(combo_bitrate, "32");
  set(combo_channel, "2 - Stereo");
  g_assert_true(darksnow_config_store(saved, &error));
  set(entry_description, "");
  gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbutton_adddate), FALSE);
  g_assert_true(darksnow_config_load(saved, &error));
  g_assert_true(gtk_check_button_get_active(GTK_CHECK_BUTTON(checkbutton_adddate)));
  gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbutton_adddate), FALSE);
  g_assert_cmpstr(field_text(entry_description), ==, description);
  g_assert_cmpstr(field_text(entry_pass), ==, "test=1#2");
  g_assert_cmpstr(field_text(entry_genre), ==, "");
  g_assert_true(g_file_set_contents(saved, "server=changed\nmalformed\n", -1, NULL));
  g_assert_false(darksnow_config_load(saved, &error));
  g_clear_error(&error);
  g_assert_cmpstr(field_text(entry_server), ==, "localhost");

  g_signal_emit_by_name(button_start, "clicked");
  g_assert_true(gtk_widget_get_sensitive(button_start));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  set(entry_description, "");
  g_signal_emit_by_name(button_start, "clicked");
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
  g_signal_emit_by_name(button_detail, "clicked");
  g_assert_false(gtk_widget_get_visible(scroll_text));
  g_signal_emit_by_name(button_stop, "clicked");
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
  g_assert_nonnull(strstr(cfg, "device = hw:CARD=Audio,DEV=1\n"));
  g_assert_nonnull(strstr(cfg, "sampleFormat = S24_3LE\n"));
  g_assert_nonnull(strstr(cfg, "bitsPerSample = 24\n"));
  g_assert_nonnull(strstr(cfg, "format = flac\n"));

  set(combo_bitspersample, "16");
  preset(combo_icecast, "Icecast 1");
  g_assert_false(gtk_widget_get_sensitive(combo_format));
  g_assert_true(darkice_config_store(&error));
  g_clear_pointer(&cfg, g_free);
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "[icecast-0]\n"));
  g_assert_nonnull(strstr(cfg, "format = mp3\n"));

  /* Profiles may have been saved with either Portuguese spelling. */
  const char *modes[] = {"Media", "Média", "Variavel", "Variável"};
  for (guint i = 0; i < G_N_ELEMENTS(modes); i++) {
    set(combo_bitratemode, modes[i]);
    g_assert_true(darkice_config_store(&error));
    g_clear_pointer(&cfg, g_free);
    g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
    g_assert_nonnull(strstr(cfg, i < 2 ? "bitrateMode = abr\n" : "bitrateMode = vbr\n"));
  }
  set(combo_bitratemode, "Constant");
  set(combo_format, "xaac");
  preset(combo_icecast, "File");
  g_assert_false(gtk_widget_get_sensitive(entry_server));
  g_assert_true(gtk_widget_get_sensitive(combo_format));
  set(entry_localdump, "/tmp/test recording.loas");
  set(combo_verbosity, "9");
  g_signal_emit_by_name(button_start, "clicked");
  wait_for_stop();
  g_assert_true(has_log("encoder failed"));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  g_clear_pointer(&cfg, g_free);
  g_assert_true(g_file_get_contents(darkice_cfg, &cfg, NULL, NULL));
  g_assert_nonnull(strstr(cfg, "[file-0]\n"));
  g_assert_nonnull(strstr(cfg, "fileName = /tmp/test recording.loas\n"));
  g_assert_null(strstr(cfg, "password"));
  g_assert_cmpint(g_remove(program), ==, 0);
  g_signal_emit_by_name(button_start, "clicked");
  g_assert_true(gtk_widget_get_sensitive(button_start));
  g_assert_true(gtk_widget_get_visible(scroll_text));
  g_assert_true(has_log("darkice"));

  g_remove(saved);
  g_remove(darksnow_cfg);
  g_remove(darkice_cfg);
  gtk_window_close(GTK_WINDOW(window));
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
