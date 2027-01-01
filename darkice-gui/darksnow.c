/* DarkSnow - A GUI for DarkIce
 * Copyright (C) 2004-2027 Rafael Diniz <rafael@riseup.net>
 *
 * This source code is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * This source code is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * Please refer to the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "global.h"
#include "backend.h"
#include "config_files.h"
#include "interface.h"
#include "tooltips.h"
#include <locale.h>
#include <errno.h>
#include <string.h>

char *darksnow_cfg;
char *darkice_cfg;
GtkTextBuffer *buffer;
GtkWidget *window;
GtkWidget *button_start;
GtkWidget *button_stop;
GtkWidget *button_detail;
GtkWidget *label_status;
GtkWidget *scroll_text;
GtkWidget *text;
GtkWidget *entry_localdump;
GtkWidget *checkbutton_adddate;
GtkWidget *entry_remotedump;
GtkWidget *entry_server;
GtkWidget *entry_port;
GtkWidget *entry_mountpoint;
GtkWidget *entry_pass;
GtkWidget *entry_radioname;
GtkWidget *entry_description;
GtkWidget *entry_url;
GtkWidget *entry_genre;
GtkWidget *combo_icecast;
GtkWidget *combo_format;
GtkWidget *combo_bitrate;
GtkWidget *combo_bitratemode;
GtkWidget *combo_samplerate;
GtkWidget *combo_quality;
GtkWidget *combo_bitspersample;
GtkWidget *combo_channel;
GtkWidget *combo_buffersize;
GtkWidget *combo_device;
GtkWidget *combo_public;
GtkWidget *combo_verbosity;

typedef enum { OPEN_CONFIG, SAVE_CONFIG, LOCAL_FILE } FileAction;

static void file_selected(GObject *source, GAsyncResult *result, gpointer data) {
  FileAction action = GPOINTER_TO_INT(data);
  GtkFileDialog *dialog = GTK_FILE_DIALOG(source);
  g_autoptr(GError) error = NULL;
  g_autoptr(GFile) file = action == OPEN_CONFIG
      ? gtk_file_dialog_open_finish(dialog, result, &error)
      : gtk_file_dialog_save_finish(dialog, result, &error);
  if (!file) {
    if (!g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) &&
        !g_error_matches(error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_CANCELLED))
      dark_error(error->message);
    return;
  }

  g_autofree char *path = g_file_get_path(file);
  if (!path) {
    dark_error(gettext("Select a local file."));
  } else if (action == LOCAL_FILE) {
    g_autofree char *name = g_filename_to_utf8(path, -1, NULL, NULL, &error);
    if (name) gtk_editable_set_text(GTK_EDITABLE(entry_localdump), name);
  } else if (action == OPEN_CONFIG) {
    darksnow_config_load(path, &error);
  } else {
    darksnow_config_store(path, &error);
  }
  if (error) dark_error(error->message);
}

static void choose_file(FileAction action) {
  g_autoptr(GtkFileDialog) dialog = gtk_file_dialog_new();
  gtk_file_dialog_set_title(dialog, action == LOCAL_FILE ? gettext("Local Dump File") :
      action == SAVE_CONFIG ? gettext("Save Configuration") : gettext("Open Configuration"));
  if (action == SAVE_CONFIG) gtk_file_dialog_set_initial_name(dialog, "darksnow.cfg");
  if (action == OPEN_CONFIG)
    gtk_file_dialog_open(dialog, GTK_WINDOW(window), NULL, file_selected, GINT_TO_POINTER(action));
  else
    gtk_file_dialog_save(dialog, GTK_WINDOW(window), NULL, file_selected, GINT_TO_POINTER(action));
}

static void browse_recording(GtkButton *button, gpointer data) {
  choose_file(LOCAL_FILE);
}

static void profile(GSimpleAction *action, GVariant *parameter, gpointer data) {
  choose_file(g_variant_get_boolean(parameter) ? SAVE_CONFIG : OPEN_CONFIG);
}

static void about(GSimpleAction *action, GVariant *parameter, gpointer data) {
  const char *authors[] = {"Rafael Diniz", NULL};
  const char *artists[] = {"Eddy Parris", NULL};
  g_autoptr(GdkTexture) icon = gdk_texture_new_from_resource(
      "/org/darkice/darksnow/icons/32x32/apps/darksnow.png");
  gtk_show_about_dialog(GTK_WINDOW(window),
      "program-name", "DarkSnow",
      "version", DARKSNOW_VERSION,
      "copyright", "Copyright © 2004–2027 Rafael Diniz",
      "logo", icon,
      "comments", gettext("Stream live audio or record to a file with DarkIce."),
      "website", "https://github.com/rafael2k/darkice#darksnow",
      "website-label", gettext("DarkSnow on GitHub"),
      "license-type", GTK_LICENSE_GPL_2_0,
      "authors", authors,
      "artists", artists,
      NULL);
}

static GtkWidget *menu_bar(void) {
  static const GActionEntry actions[] = {
    { .name = "profile", .activate = profile, .parameter_type = "b" },
    { .name = "detach", .activate = dark_detach },
    { .name = "quit", .activate = dark_quit },
    { .name = "about", .activate = about }
  };
  g_action_map_add_action_entries(G_ACTION_MAP(window), actions, G_N_ELEMENTS(actions), NULL);
  g_autoptr(GMenu) bar = g_menu_new();
  g_autoptr(GMenu) file = g_menu_new();
  g_autoptr(GMenu) help = g_menu_new();
  g_menu_append(file, gettext("Open Configuration"), "win.profile(false)");
  g_menu_append(file, gettext("Save Configuration"), "win.profile(true)");
  g_menu_append(file, gettext("Quit and keep DarkIce running"), "win.detach");
  g_menu_append(file, gettext("Quit"), "win.quit");
  g_menu_append(help, gettext("About"), "win.about");
  g_menu_append_submenu(bar, gettext("File"), G_MENU_MODEL(file));
  g_menu_append_submenu(bar, gettext("Help"), G_MENU_MODEL(help));
  return gtk_popover_menu_bar_new_from_model(G_MENU_MODEL(bar));
}

static void margins(GtkWidget *widget, int size) {
  gtk_widget_set_margin_start(widget, size);
  gtk_widget_set_margin_end(widget, size);
  gtk_widget_set_margin_top(widget, size);
  gtk_widget_set_margin_bottom(widget, size);
}

static GtkWidget *page(GtkWidget *notebook, const char *title) {
  GtkWidget *grid = gtk_grid_new();
  margins(grid, 16);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook), grid, gtk_label_new(title));
  return grid;
}

static void select_preset(GSimpleAction *action, GVariant *parameter, gpointer entry) {
  gtk_editable_set_text(GTK_EDITABLE(entry), g_variant_get_string(parameter, NULL));
}

/* Keep custom device names, rates and older profile values editable. */
static GtkWidget *preset_field(GtkWidget *entry, const char *title, const char *options) {
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_add_css_class(box, "linked");
  gtk_widget_set_hexpand(entry, TRUE);
  gtk_box_append(GTK_BOX(box), entry);

  g_autoptr(GSimpleActionGroup) group = g_simple_action_group_new();
  g_autoptr(GSimpleAction) select = g_simple_action_new("select", G_VARIANT_TYPE_STRING);
  g_signal_connect_object(select, "activate", G_CALLBACK(select_preset), entry, 0);
  g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(select));
  gtk_widget_insert_action_group(box, "preset", G_ACTION_GROUP(group));

  g_autoptr(GMenu) menu = g_menu_new();
  g_auto(GStrv) items = g_strsplit(options, "|", -1);
  for (char **item = items; *item; item++) {
    /* GMenu labels treat a single underscore as a mnemonic. */
    g_autoptr(GString) label = g_string_new(*item);
    g_string_replace(label, "_", "__", 0);
    g_autoptr(GMenuItem) option = g_menu_item_new(label->str, NULL);
    g_menu_item_set_action_and_target(option, "preset.select", "s", *item);
    g_menu_append_item(menu, option);
  }
  GtkWidget *button = gtk_menu_button_new();
  gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);
  gtk_menu_button_set_menu_model(GTK_MENU_BUTTON(button), G_MENU_MODEL(menu));
  gtk_box_append(GTK_BOX(box), button);
  return box;
}

static GtkWidget *field(GtkWidget *grid, int row, const char *title,
                        const char *value, const char *options) {
  GtkWidget *entry = gtk_entry_new();
  GtkWidget *widget = options ? preset_field(entry, title, options) : entry;
  gtk_editable_set_text(GTK_EDITABLE(entry), value);
  gtk_widget_set_hexpand(widget, TRUE);
  GtkWidget *label = gtk_label_new(title);
  gtk_label_set_xalign(GTK_LABEL(label), 0);
  gtk_label_set_mnemonic_widget(GTK_LABEL(label), entry);
  gtk_grid_attach(GTK_GRID(grid), label, 0, row, 1, 1);
  gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);
  return widget;
}

static void update_destination(GtkWidget *widget, gpointer data) {
  const char *dest = field_text(combo_icecast);
  gboolean file = !strcmp(dest, "File");
  GtkWidget *network[] = {entry_server, entry_port, entry_pass, entry_remotedump,
                          entry_radioname, entry_description, entry_url, entry_genre, combo_public};
  for (guint i = 0; i < G_N_ELEMENTS(network); i++)
    gtk_widget_set_sensitive(network[i], !file);
  gtk_widget_set_sensitive(entry_mountpoint, !file);
  gboolean use_format = file || !strcmp(dest, "Icecast 2") || !strcmp(dest, "Icecast 2 (TLS)");
  gtk_widget_set_sensitive(combo_format, use_format);
  gtk_widget_set_tooltip_text(combo_format, use_format ?
      gettext("AAC prefers FDK. Choose a FAAC preset to override it. Use Constant bitrate and 16-bit input for xaac.") :
      gettext("DarkSnow uses MP3 for Icecast 1 and Shoutcast."));
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry_localdump),
                                 file ? gettext("Recording filename") : gettext("Optional"));
}

static void add_options(GString *list, const char *options) {
  if (list->len) g_string_append_c(list, '|');
  g_string_append(list, options);
}

static GtkWidget *choices(GtkWidget *grid, int row, const char *title, GString *options) {
  g_autofree char *first = g_strndup(options->str, strcspn(options->str, "|"));
  return field(grid, row, title, first, options->str);
}

static void create_form(GtkWidget *notebook) {
  GtkWidget *server = page(notebook, gettext("Server Options"));
  g_autoptr(GString) destinations = g_string_new("Icecast 2");
  if (!backend.version || backend.tls) add_options(destinations, "Icecast 2 (TLS)");
  if (backend_format("mp3")) add_options(destinations, "Icecast 1|Shoutcast");
  add_options(destinations, "File");
  combo_icecast = choices(server, 0, gettext("Streaming Destination: "), destinations);
  entry_server = field(server, 1, gettext("Server: "), "", NULL);
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry_server), "localhost");
  entry_port = field(server, 2, gettext("Port: "), "8000", NULL);
  entry_mountpoint = field(server, 3, gettext("Mount Point: "), "", NULL);
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry_mountpoint), "radio.ogg");
  entry_pass = field(server, 4, gettext("Password: "), "", NULL);
  gtk_entry_set_visibility(GTK_ENTRY(entry_pass), FALSE);
  combo_verbosity = field(server, 5, gettext("Verbosity level: "), "1", "0|1|2|3|4|5|6|7|8|9|10");
  entry_remotedump = field(server, 6, gettext("Remote Dump File: "), "", NULL);
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry_remotedump), gettext("Optional"));
  GtkWidget *browse = gtk_button_new_with_label(gettext("Local Dump File"));
  g_signal_connect(browse, "clicked", G_CALLBACK(browse_recording), NULL);
  entry_localdump = gtk_entry_new();
  gtk_grid_attach(GTK_GRID(server), browse, 0, 7, 1, 1);
  gtk_grid_attach(GTK_GRID(server), entry_localdump, 1, 7, 1, 1);
  checkbutton_adddate = gtk_check_button_new_with_label(gettext("Add date to local dump filename? "));
  gtk_grid_attach(GTK_GRID(server), checkbutton_adddate, 0, 8, 2, 1);

  GtkWidget *audio = page(notebook, gettext("Audio Options"));
  g_autoptr(GString) devices = g_string_new(NULL);
  if (backend_input("alsa")) add_options(devices, "default");
  if (backend_input("pulseaudio")) add_options(devices, "pulseaudio");
  if (backend_input("jack")) add_options(devices, "jack|jack_auto");
  if (backend_input("alsa")) add_options(devices, "hw:0,0|hw:0,1|hw:0,2|hw:1,0|hw:1,1|hw:1,2");
  if (backend_input("oss")) add_options(devices, "/dev/dsp|/dev/dsp0|/dev/dsp1|/dev/dsp2|/dev/dsp3");
  if (backend_input("solaris") && backend.version) add_options(devices, "/dev/audio");
  combo_device = choices(audio, 0, gettext("Input device: "), devices);
  combo_samplerate = field(audio, 1, gettext("Sample rate (Hz): "), "48000",
      "8000|11025|16000|22050|24000|32000|44100|48000|96000");
  combo_bitspersample = field(audio, 2, gettext("Bits per sample: "), "16", "16|24|24 (S24_LE)|24 (S24_3LE)|8");
  combo_channel = field(audio, 3, gettext("Number of channels: "), "1 - Mono", "1 - Mono|2 - Stereo");
  const char *formats[] = {"ogg/vorbis", "ogg/opus", "mp3", "ogg/flac", "aac", "aacp", "xaac", "mp2"};
  g_autoptr(GString) available = g_string_new(NULL);
  for (guint i = 0; i < G_N_ELEMENTS(formats); i++) {
    const char *name = formats[i];
    if (backend_format(g_str_has_prefix(name, "ogg/") ? name + 4 : name))
      add_options(available, name);
  }
  if (backend.faac) add_options(available, "aac (FAAC)|aacp (FAAC)");
  if (backend.faac_ps) add_options(available, "aacp (FAAC PS)");
  if (backend.faac_usac) add_options(available, "xaac (FAAC)");
  combo_format = choices(audio, 4, gettext("Format: "), available);
  g_autofree char *modes = g_strjoin("|", gettext("Constant"), gettext("Average"),
                                     gettext("Variable"), NULL);
  combo_bitratemode = field(audio, 5, gettext("Bitrate mode: "), gettext("Constant"), modes);
  combo_bitrate = field(audio, 6, gettext("Bitrate (kb/s): "), "128",
      "16|24|32|40|48|56|64|72|80|88|96|104|112|120|128|160|192|224|256");
  combo_quality = field(audio, 7, gettext("Quality: "), "0.8",
                        "1.0|0.9|0.8|0.7|0.6|0.5|0.4|0.3|0.2|0.1");
  combo_buffersize = field(audio, 8, gettext("Buffer size (s): "), "10",
                           "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20");

  GtkWidget *description = page(notebook, gettext("Streaming Description"));
  entry_radioname = field(description, 0, gettext("Radio Name: "), "", NULL);
  entry_url = field(description, 1, gettext("URL: "), "", NULL);
  entry_description = field(description, 2, gettext("Description: "), "", NULL);
  entry_genre = field(description, 3, gettext("Genre: "), "", NULL);
  combo_public = field(description, 4, gettext("Public: "), "no", "yes|no");
  g_signal_connect(field_entry(combo_icecast), "changed", G_CALLBACK(update_destination), NULL);
  update_destination(NULL, NULL);
  set_all_tooltips();
}

static GtkWidget *action_button(GtkWidget *box, const char *title, GCallback callback) {
  GtkWidget *button = gtk_button_new_with_label(title);
  gtk_box_append(GTK_BOX(box), button);
  g_signal_connect(button, "clicked", callback, NULL);
  return button;
}

static void create_window(GObject *source, GAsyncResult *result, gpointer data) {
  GtkApplication *app = data;
  backend_finish(G_SUBPROCESS(source), result);
  window = gtk_application_window_new(app);
  g_autofree char *title = backend.version ? g_strdup_printf("DarkSnow — DarkIce %s", backend.version) : NULL;
  gtk_window_set_title(GTK_WINDOW(window), title ? title : "DarkSnow");
  gtk_window_set_icon_name(GTK_WINDOW(window), "darksnow");
  gtk_window_set_default_size(GTK_WINDOW(window), 550, -1);
  g_signal_connect(window, "close-request", G_CALLBACK(main_quit), NULL);
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_window_set_child(GTK_WINDOW(window), box);
  gtk_box_append(GTK_BOX(box), menu_bar());

  GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  margins(content, 14);
  gtk_box_append(GTK_BOX(box), content);
  GtkWidget *notebook = gtk_notebook_new();
  create_form(notebook);
  gtk_box_append(GTK_BOX(content), notebook);

  GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  button_start = action_button(actions, gettext("Start Streaming"), G_CALLBACK(dark_start));
  gtk_widget_add_css_class(button_start, "suggested-action");
  button_stop = action_button(actions, gettext("Stop Streaming"), G_CALLBACK(dark_stop));
  gtk_widget_set_sensitive(button_stop, FALSE);
  GtkWidget *space = gtk_label_new(NULL);
  gtk_widget_set_hexpand(space, TRUE);
  gtk_box_append(GTK_BOX(actions), space);
  button_detail = action_button(actions, gettext("Show Details"), G_CALLBACK(dark_detail));
  gtk_box_append(GTK_BOX(content), actions);

  label_status = gtk_label_new(gettext("Streaming Status: Stopped"));
  gtk_label_set_xalign(GTK_LABEL(label_status), 0);
  gtk_box_append(GTK_BOX(content), label_status);

  text = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(text), FALSE);
  gtk_text_view_set_monospace(GTK_TEXT_VIEW(text), TRUE);
  gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text), 8);
  gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text), 6);
  buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text));
  scroll_text = gtk_scrolled_window_new();
  gtk_scrolled_window_set_has_frame(GTK_SCROLLED_WINDOW(scroll_text), TRUE);
  gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll_text), 130);
  gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll_text), text);
  gtk_widget_set_vexpand(scroll_text, TRUE);
  gtk_widget_set_visible(scroll_text, FALSE);
  gtk_box_append(GTK_BOX(content), scroll_text);

  g_autofree char *dir = g_build_filename(g_get_home_dir(), ".darksnow", NULL);
  darksnow_cfg = g_build_filename(dir, "darksnow.cfg", NULL);
  darkice_cfg = g_build_filename(dir, "darkice.cfg", NULL);

  g_autoptr(GError) error = NULL;
  if (g_mkdir_with_parents(dir, 0700) < 0) {
    dark_error(g_strerror(errno));
  } else if (g_file_test(darksnow_cfg, G_FILE_TEST_EXISTS) &&
             !darksnow_config_load(darksnow_cfg, &error)) {
    dark_error(error->message);
  }
  if (!backend.path) {
    gtk_widget_set_sensitive(button_start, FALSE);
    dark_error(gettext("DarkIce was not found. Check DARKICE_BIN or PATH."));
  } else {
    gtk_widget_set_tooltip_text(button_start, backend.path);
  }
  gtk_window_present(GTK_WINDOW(window));
  g_application_release(G_APPLICATION(app));
}

static void activate(GtkApplication *app, gpointer data) {
  g_application_hold(G_APPLICATION(app));
  backend_probe(data, create_window, app);
}

int darksnow_main(int argc, char **argv) {
  setlocale(LC_ALL, "");
  bindtextdomain("darksnow", LOCALEDIR);
  bind_textdomain_codeset("darksnow", "UTF-8");
  textdomain("darksnow");
  g_set_application_name("DarkSnow");
  g_autoptr(GtkApplication) app = gtk_application_new("org.darkice.darksnow", G_APPLICATION_NON_UNIQUE);
  g_signal_connect(app, "activate", G_CALLBACK(activate), argv[0]);
  int result = g_application_run(G_APPLICATION(app), argc, argv);
  backend_clear();
  g_free(darkice_cfg);
  g_free(darksnow_cfg);
  return result;
}

#ifndef DARKSNOW_TEST
int main(int argc, char **argv) {
  return darksnow_main(argc, argv);
}
#endif
