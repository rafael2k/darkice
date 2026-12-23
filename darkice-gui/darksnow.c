/* Darksnow - A GUI for darkice
 * Copyright (C) 2004-2005 Rafael Diniz <rafael@riseup.net>
 *
 * This source code is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Public License as published 
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * This source code is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * Please refer to the GNU Public License for more details.
 *
 * You should have received a copy of the GNU Public License along with
 * this source code; if not, write to:
 * Free Software Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 *
 */

#include "global.h"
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

static void choose_file(GtkWidget *widget, gpointer data) {
  FileAction action = GPOINTER_TO_INT(data);
  gboolean save = action != OPEN_CONFIG;
  GtkWidget *dialog = gtk_file_chooser_dialog_new(
      action == LOCAL_FILE ? gettext("Local Dump File") :
      save ? gettext("Save Configuration") : gettext("Open Configuration"),
      GTK_WINDOW(window), save ? GTK_FILE_CHOOSER_ACTION_SAVE : GTK_FILE_CHOOSER_ACTION_OPEN,
      gettext("Cancel"), GTK_RESPONSE_CANCEL,
      save ? gettext("Save") : gettext("Open"), GTK_RESPONSE_ACCEPT, NULL);
  GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
  gtk_file_chooser_set_do_overwrite_confirmation(chooser, save);
  if (action == SAVE_CONFIG) gtk_file_chooser_set_current_name(chooser, "darksnow.cfg");
  if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
    g_autofree char *path = gtk_file_chooser_get_filename(chooser);
    g_autoptr(GError) error = NULL;
    if (!path) {
      dark_error(gettext("Select a local file."));
    } else if (action == LOCAL_FILE) {
      g_autofree char *name = g_filename_to_utf8(path, -1, NULL, NULL, &error);
      if (name) gtk_entry_set_text(GTK_ENTRY(entry_localdump), name);
    } else if (action == OPEN_CONFIG) {
      darksnow_config_load(path, &error);
    } else {
      darksnow_config_store(path, &error);
    }
    if (error) dark_error(error->message);
  }
  gtk_widget_destroy(dialog);
}

static void about(GtkWidget *widget, gpointer data) {
  const char *authors[] = {"Rafael Diniz", NULL};
  const char *artists[] = {"Eddy Parris", NULL};
  gtk_show_about_dialog(GTK_WINDOW(window),
      "program-name", "DarkSnow",
      "version", VERSION,
      "logo", gtk_window_get_icon(GTK_WINDOW(window)),
      "comments", gettext("Stream live audio or record to a file with DarkIce."),
      "website", "https://github.com/rafael2k/darkice/tree/master/darkice-gui",
      "website-label", gettext("DarkSnow on GitHub"),
      "license-type", GTK_LICENSE_GPL_2_0,
      "authors", authors,
      "artists", artists,
      NULL);
}

static void menu_item(GtkWidget *menu, const char *title, GCallback callback, gpointer data) {
  GtkWidget *item = gtk_menu_item_new_with_label(title);
  gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
  g_signal_connect(item, "activate", callback, data);
}

static GtkWidget *submenu(GtkWidget *bar, const char *title) {
  GtkWidget *menu = gtk_menu_new();
  GtkWidget *item = gtk_menu_item_new_with_label(title);
  gtk_menu_item_set_submenu(GTK_MENU_ITEM(item), menu);
  gtk_menu_shell_append(GTK_MENU_SHELL(bar), item);
  return menu;
}

static GtkWidget *page(GtkWidget *notebook, const char *title) {
  GtkWidget *grid = gtk_grid_new();
  gtk_container_set_border_width(GTK_CONTAINER(grid), 16);
  gtk_grid_set_row_spacing(GTK_GRID(grid), 8);
  gtk_grid_set_column_spacing(GTK_GRID(grid), 16);
  gtk_notebook_append_page(GTK_NOTEBOOK(notebook), grid, gtk_label_new(title));
  return grid;
}

static GtkWidget *field(GtkWidget *grid, int row, const char *title,
                        const char *value, const char *options) {
  GtkWidget *widget, *entry;
  if (options) {
    widget = gtk_combo_box_text_new_with_entry();
    g_auto(GStrv) items = g_strsplit(options, "|", -1);
    for (char **item = items; *item; item++)
      gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(widget), *item);
    entry = gtk_bin_get_child(GTK_BIN(widget));
  } else {
    widget = entry = gtk_entry_new();
  }
  gtk_entry_set_text(GTK_ENTRY(entry), value);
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
      gettext("Choose xaac for xHE-AAC with FDK 3. Use Constant bitrate and 16-bit input.") :
      gettext("DarkSnow uses MP3 for Icecast 1 and Shoutcast."));
  gtk_entry_set_placeholder_text(GTK_ENTRY(entry_localdump),
                                 file ? gettext("Recording filename") : gettext("Optional"));
}

static void create_form(GtkWidget *notebook) {
  GtkWidget *server = page(notebook, gettext("Server Options"));
  combo_icecast = field(server, 0, gettext("Streaming Destination: "), "Icecast 2",
                        "Icecast 2|Icecast 2 (TLS)|Icecast 1|Shoutcast|File");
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
  g_signal_connect(browse, "clicked", G_CALLBACK(choose_file), GINT_TO_POINTER(LOCAL_FILE));
  entry_localdump = gtk_entry_new();
  gtk_grid_attach(GTK_GRID(server), browse, 0, 7, 1, 1);
  gtk_grid_attach(GTK_GRID(server), entry_localdump, 1, 7, 1, 1);
  checkbutton_adddate = gtk_check_button_new_with_label(gettext("Add date to local dump filename? "));
  gtk_grid_attach(GTK_GRID(server), checkbutton_adddate, 0, 8, 2, 1);

  GtkWidget *audio = page(notebook, gettext("Audio Options"));
  combo_device = field(audio, 0, gettext("Device Input: "), "default",
      "default|pulseaudio|jack|jack_auto|hw:0,0|hw:0,1|hw:0,2|hw:1,0|hw:1,1|hw:1,2|/dev/dsp|/dev/dsp0|/dev/dsp1|/dev/dsp2|/dev/dsp3");
  combo_samplerate = field(audio, 1, gettext("SampleRate: "), "48000",
      "8000|11025|16000|22050|24000|32000|44100|48000|96000");
  combo_bitspersample = field(audio, 2, gettext("Bits per Sample: "), "16", "16|24|24 (S24_LE)|24 (S24_3LE)|8");
  combo_channel = field(audio, 3, gettext("Number of channels: "), "1 - Mono", "1 - Mono|2 - Stereo");
  combo_format = field(audio, 4, gettext("Format: "), "ogg/vorbis",
      "mp3|ogg/vorbis|ogg/opus|ogg/flac|aac|aacp|xaac|mp2");
  g_autofree char *modes = g_strjoin("|", gettext("Constant"), gettext("Average"),
                                     gettext("Variable"), NULL);
  combo_bitratemode = field(audio, 5, gettext("BitRateMode: "), gettext("Constant"), modes);
  combo_bitrate = field(audio, 6, gettext("BitRate: "), "128",
      "16|24|32|40|48|56|64|72|80|88|96|104|112|120|128|160|192|224|256");
  combo_quality = field(audio, 7, gettext("Quality: "), "0.8",
                        "1.0|0.9|0.8|0.7|0.6|0.5|0.4|0.3|0.2|0.1");
  combo_buffersize = field(audio, 8, gettext("Buffer Size: "), "10",
                           "1|2|3|4|5|6|7|8|9|10|11|12|13|14|15|16|17|18|19|20");

  GtkWidget *description = page(notebook, gettext("Streaming Description"));
  entry_radioname = field(description, 0, gettext("Radio Name: "), "", NULL);
  entry_url = field(description, 1, gettext("URL: "), "", NULL);
  entry_description = field(description, 2, gettext("Description: "), "", NULL);
  entry_genre = field(description, 3, gettext("Genre: "), "", NULL);
  combo_public = field(description, 4, gettext("Public: "), "no", "yes|no");
  g_signal_connect(combo_icecast, "changed", G_CALLBACK(update_destination), NULL);
  update_destination(NULL, NULL);
  set_all_tooltips();
}

static GtkWidget *action_button(GtkWidget *box, const char *title, GCallback callback) {
  GtkWidget *button = gtk_button_new_with_label(title);
  gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
  g_signal_connect(button, "clicked", callback, NULL);
  return button;
}

/* Decode our bundled PNG even on systems without external pixbuf loaders. */
static cairo_status_t read_icon(void *stream, unsigned char *data, unsigned int length) {
  gsize count;
  if (!g_input_stream_read_all(stream, data, length, &count, NULL, NULL) || count != length)
    return CAIRO_STATUS_READ_ERROR;
  return CAIRO_STATUS_SUCCESS;
}

static GdkPixbuf *load_icon(void) {
  g_autoptr(GInputStream) stream = g_resources_open_stream(
      "/org/darkice/darksnow/icon/darksnow_icon.png", G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (!stream) return NULL;
  cairo_surface_t *surface = cairo_image_surface_create_from_png_stream(read_icon, stream);
  GdkPixbuf *icon = NULL;
  if (cairo_surface_status(surface) == CAIRO_STATUS_SUCCESS)
    icon = gdk_pixbuf_get_from_surface(surface, 0, 0,
        cairo_image_surface_get_width(surface), cairo_image_surface_get_height(surface));
  cairo_surface_destroy(surface);
  return icon;
}

static void create_window(void) {
  window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
  gtk_window_set_title(GTK_WINDOW(window), "DarkSnow");
  g_autoptr(GdkPixbuf) icon = load_icon();
  gtk_window_set_icon(GTK_WINDOW(window), icon);
  gtk_window_set_default_size(GTK_WINDOW(window), 550, -1);
  g_signal_connect(window, "delete-event", G_CALLBACK(main_quit), NULL);
  GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_container_add(GTK_CONTAINER(window), box);

  GtkWidget *bar = gtk_menu_bar_new();
  GtkWidget *file = submenu(bar, gettext("File"));
  menu_item(file, gettext("Open Configuration"), G_CALLBACK(choose_file), GINT_TO_POINTER(OPEN_CONFIG));
  menu_item(file, gettext("Save Configuration"), G_CALLBACK(choose_file), GINT_TO_POINTER(SAVE_CONFIG));
  menu_item(file, gettext("Quit and don't stop darkice"), G_CALLBACK(dark_detach), NULL);
  menu_item(file, gettext("Quit"), G_CALLBACK(dark_quit), NULL);
  menu_item(submenu(bar, gettext("Help")), gettext("About"), G_CALLBACK(about), NULL);
  gtk_box_pack_start(GTK_BOX(box), bar, FALSE, FALSE, 0);

  GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
  gtk_container_set_border_width(GTK_CONTAINER(content), 14);
  gtk_box_pack_start(GTK_BOX(box), content, TRUE, TRUE, 0);
  GtkWidget *notebook = gtk_notebook_new();
  create_form(notebook);
  gtk_box_pack_start(GTK_BOX(content), notebook, FALSE, FALSE, 0);

  GtkWidget *actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
  button_start = action_button(actions, gettext("Start Streaming"), G_CALLBACK(dark_start));
  gtk_style_context_add_class(gtk_widget_get_style_context(button_start),
                              GTK_STYLE_CLASS_SUGGESTED_ACTION);
  button_stop = action_button(actions, gettext("Stop Streaming"), G_CALLBACK(dark_stop));
  gtk_widget_set_sensitive(button_stop, FALSE);
  GtkWidget *space = gtk_label_new(NULL);
  gtk_box_pack_start(GTK_BOX(actions), space, TRUE, TRUE, 0);
  button_detail = action_button(actions, gettext("Show Details"), G_CALLBACK(dark_detail));
  gtk_box_pack_start(GTK_BOX(content), actions, FALSE, FALSE, 0);

  label_status = gtk_label_new(gettext("Streaming Status: Stopped"));
  gtk_label_set_xalign(GTK_LABEL(label_status), 0);
  gtk_box_pack_start(GTK_BOX(content), label_status, FALSE, FALSE, 0);

  text = gtk_text_view_new();
  gtk_text_view_set_editable(GTK_TEXT_VIEW(text), FALSE);
  gtk_text_view_set_monospace(GTK_TEXT_VIEW(text), TRUE);
  gtk_text_view_set_left_margin(GTK_TEXT_VIEW(text), 8);
  gtk_text_view_set_top_margin(GTK_TEXT_VIEW(text), 6);
  buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(text));
  scroll_text = gtk_scrolled_window_new(NULL, NULL);
  gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(scroll_text), GTK_SHADOW_IN);
  gtk_scrolled_window_set_min_content_height(GTK_SCROLLED_WINDOW(scroll_text), 130);
  gtk_container_add(GTK_CONTAINER(scroll_text), text);
  gtk_box_pack_start(GTK_BOX(content), scroll_text, TRUE, TRUE, 0);
  gtk_widget_set_no_show_all(scroll_text, TRUE);
  gtk_widget_show(text);
  gtk_widget_show_all(window);
}

int main(int argc, char **argv) {
  setlocale(LC_ALL, "");
  bindtextdomain("darksnow", INTLPREFIX "/share/locale");
  bind_textdomain_codeset("darksnow", "UTF-8");
  textdomain("darksnow");
  gtk_init(&argc, &argv);

  g_autofree char *dir = g_build_filename(g_get_home_dir(), ".darksnow", NULL);
  darksnow_cfg = g_build_filename(dir, "darksnow.cfg", NULL);
  darkice_cfg = g_build_filename(dir, "darkice.cfg", NULL);
  create_window();

  g_autoptr(GError) error = NULL;
  if (g_mkdir_with_parents(dir, 0700) < 0) {
    dark_error(g_strerror(errno));
  } else if (g_file_test(darksnow_cfg, G_FILE_TEST_EXISTS) &&
             !darksnow_config_load(darksnow_cfg, &error)) {
    dark_error(error->message);
  }
  g_autofree char *program = g_find_program_in_path("darkice");
  if (!program) dark_error(gettext("DarkIce is missing from PATH. Install it before starting a stream."));
  gtk_main();
  g_free(darkice_cfg);
  g_free(darksnow_cfg);
  return 0;
}
