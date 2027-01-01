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
#include <string.h>

/* Keep the legacy key names and write order. Values may be empty or contain '='. */
static const struct {
  const char *key;
  GtkWidget **widget;
} fields[] = {
  {"server", &entry_server}, {"port", &entry_port},
  {"mountpoint", &entry_mountpoint}, {"pass", &entry_pass},
  {"radioname", &entry_radioname}, {"description", &entry_description},
  {"url", &entry_url}, {"genre", &entry_genre},
  {"icecast", &combo_icecast}, {"format", &combo_format},
  {"bitrate", &combo_bitrate}, {"bitratemode", &combo_bitratemode},
  {"samplerate", &combo_samplerate}, {"quality", &combo_quality},
  {"bitspersample", &combo_bitspersample}, {"channel", &combo_channel},
  {"buffersize", &combo_buffersize}, {"device", &combo_device},
  {"public", &combo_public}, {"verbosity", &combo_verbosity},
  {"remotedump", &entry_remotedump}, {"localdump", &entry_localdump}
};

GtkEditable *field_entry(GtkWidget *widget) {
  return GTK_EDITABLE(GTK_IS_BOX(widget) ? gtk_widget_get_first_child(widget) : widget);
}

const char *field_text(GtkWidget *widget) {
  return gtk_editable_get_text(field_entry(widget));
}

static gboolean invalid(GError **error, const char *message) {
  g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_INVAL, message);
  return FALSE;
}

gboolean darksnow_config_load(const char *path, GError **error) {
  g_autofree char *data = NULL;
  gsize length;
  if (!g_file_get_contents(path, &data, &length, error))
    return FALSE;
  if (!g_utf8_validate(data, length, NULL))
    return invalid(error, gettext("The configuration must be UTF-8 text."));

  g_auto(GStrv) lines = g_strsplit(data, "\n", -1);
  g_autoptr(GHashTable) values = g_hash_table_new(g_str_hash, g_str_equal);
  for (char **line = lines; *line; line++) {
    gsize len = strlen(*line);
    if (len && (*line)[len - 1] == '\r') (*line)[len - 1] = '\0';
    if (!**line || **line == '#') continue;
    char *value = strchr(*line, '=');
    if (!value || strchr(*line, '\r'))
      return invalid(error, gettext("Invalid DarkSnow configuration."));
    *value++ = '\0';
    g_hash_table_insert(values, g_strstrip(*line), value);
  }
  /* Validate before changing the form. Older files lack the dump options. */
  for (guint i = 0; i < G_N_ELEMENTS(fields); i++) {
    if (!g_hash_table_contains(values, fields[i].key) &&
        *fields[i].widget != entry_remotedump && *fields[i].widget != entry_localdump)
      return invalid(error, gettext("Incomplete DarkSnow configuration."));
  }
  for (guint i = 0; i < G_N_ELEMENTS(fields); i++) {
    const char *value = g_hash_table_lookup(values, fields[i].key);
    gtk_editable_set_text(field_entry(*fields[i].widget), value ? value : "");
  }
  gtk_check_button_set_active(GTK_CHECK_BUTTON(checkbutton_adddate),
      g_strcmp0(g_hash_table_lookup(values, "adddate"), "1") == 0);
  return TRUE;
}

static gboolean save(const char *path, GString *data, GError **error) {
  /* Both files may contain the station password. */
  g_autoptr(GFile) file = g_file_new_for_path(path);
  return g_file_replace_contents(file, data->str, data->len, NULL, FALSE,
      G_FILE_CREATE_PRIVATE | G_FILE_CREATE_REPLACE_DESTINATION, NULL, NULL, error);
}

static gboolean valid_fields(GError **error) {
  for (guint i = 0; i < G_N_ELEMENTS(fields); i++) {
    const char *value = field_text(*fields[i].widget);
    if (strpbrk(value, "\r\n"))
      return invalid(error, gettext("Each field must fit on one line."));
  }
  return TRUE;
}

gboolean darksnow_config_store(const char *path, GError **error) {
  if (!valid_fields(error)) return FALSE;
  g_autoptr(GString) data = g_string_new(NULL);
  for (guint i = 0; i < G_N_ELEMENTS(fields); i++) {
    g_string_append_printf(data, "%s=%s\n", fields[i].key, field_text(*fields[i].widget));
  }
  g_string_append_printf(data, "adddate=%d\n",
      gtk_check_button_get_active(GTK_CHECK_BUTTON(checkbutton_adddate)));
  return save(path, data, error);
}

static const char *bitrate_mode(void) {
  const char *mode = field_text(combo_bitratemode);
  if (!strcmp(mode, "Constant") || !strcmp(mode, gettext("Constant")) ||
      !strcmp(mode, "Constante") || !strcmp(mode, "cbr")) return "cbr";
  if (!strcmp(mode, "Average") || !strcmp(mode, gettext("Average")) ||
      !strcmp(mode, "Media") || !strcmp(mode, "Média") || !strcmp(mode, "abr")) return "abr";
  if (!strcmp(mode, "Variable") || !strcmp(mode, gettext("Variable")) ||
      !strcmp(mode, "Variavel") || !strcmp(mode, "Variável") || !strcmp(mode, "vbr")) return "vbr";
  return NULL;
}

gboolean darkice_config_store(GError **error) {
  if (!valid_fields(error)) return FALSE;
  const char *dest = field_text(combo_icecast);
  const char *mode = bitrate_mode();
  const char *format = field_text(combo_format);
  const char *device = field_text(combo_device);
  const char *channel = field_text(combo_channel);
  const char *mount = field_text(entry_mountpoint);
  const char *local = field_text(entry_localdump);
  const char *remote = field_text(entry_remotedump);
  const char *pub = field_text(combo_public);
  const char *section;

  const char *server = field_text(entry_server);
  gboolean tls = !strcmp(dest, "Icecast 2 (TLS)");
  if (tls || !strcmp(dest, "Icecast 2")) section = "icecast2";
  else if (!strcmp(dest, "Icecast 1")) section = "icecast";
  else if (!strcmp(dest, "Shoutcast")) section = "shoutcast";
  else if (!strcmp(dest, "File")) section = "file";
  else return invalid(error, gettext("Choose a streaming destination."));

  if (backend.version && backend_input("stdin") && !strcmp(device, "stdin"))
    return invalid(error, gettext("To pipe audio through stdin, run DarkIce from the command line."));
  if (!mode) return invalid(error, gettext("Choose a bitrate mode."));
  if (!strcmp(format, "ogg/vorbis")) format = "vorbis";
  if (!strcmp(format, "ogg/opus")) format = "opus";
  if (!strcmp(format, "ogg/flac")) format = "flac";
  if (!strcmp(format, "xheaac")) format = "xaac";
  gboolean use_format = !strcmp(section, "icecast2") || !strcmp(section, "file");
  gboolean ps = !strcmp(format, "aacp (FAAC PS)");
  gboolean faac = ps || !strcmp(format, "aac (FAAC)") ||
                  !strcmp(format, "aacp (FAAC)") || !strcmp(format, "xaac (FAAC)");
  if (faac) {
    format = ps || g_str_has_prefix(format, "aacp") ? "aacp" :
             g_str_has_prefix(format, "xaac") ? "xaac" : "aac";
    if (use_format && (!backend.faac || (ps && !backend.faac_ps) ||
        (!strcmp(format, "xaac") && !backend.faac_usac)))
      return invalid(error, gettext("The selected encoder is unavailable in this DarkIce build."));
    if (use_format && ps && channel[0] != '2')
      return invalid(error, gettext("Parametric stereo requires stereo input."));
  }
  if (!backend_format(use_format ? format : "mp3"))
    return invalid(error, gettext("The selected encoder is unavailable in this DarkIce build."));
  if (backend.version && !backend.tls && (tls || (!strcmp(dest, "Icecast 2") && g_str_has_prefix(server, "tls://"))))
    return invalid(error, gettext("This DarkIce build does not support TLS."));
  const char *bits = field_text(combo_bitspersample);
  const char *layout = NULL;
  if (!strcmp(bits, "24 (S24_LE)")) layout = "S24_LE";
  if (!strcmp(bits, "24 (S24_3LE)")) layout = "S24_3LE";
  if (layout) bits = "24";
  if (!strcmp(bits, "24") && (!use_format || (strcmp(format, "vorbis") && strcmp(format, "flac")) ||
      !strcmp(device, "pulseaudio") || g_str_has_prefix(device, "jack") ||
      g_str_has_prefix(device, "/dev/")))
    return invalid(error, gettext("For 24-bit input, choose ALSA and Ogg Vorbis or Ogg FLAC."));
  if (use_format && !strcmp(format, "xaac") && strcmp(mode, "cbr"))
    return invalid(error, gettext("xHE-AAC requires Constant bitrate."));
  if (strcmp(channel, "1 - Mono") && strcmp(channel, "2 - Stereo") &&
      strcmp(channel, "1") && strcmp(channel, "2"))
    return invalid(error, gettext("Choose mono or stereo."));

  g_autoptr(GString) cfg = g_string_new("[general]\nduration = 0\n");
  g_string_append_printf(cfg, "bufferSecs = %s\n\n[input]\ndevice = %s\n",
                         field_text(combo_buffersize), device);
  if (!strcmp(device, "pulseaudio"))
    g_string_append(cfg, "paSourceName = default\n");
  if (layout) g_string_append_printf(cfg, "sampleFormat = %s\n", layout);
  g_string_append_printf(cfg, "sampleRate = %s\nbitsPerSample = %s\nchannel = %c\n"
                         "\n[%s-0]\nbitrateMode = %s\n",
                         field_text(combo_samplerate), bits,
                         channel[0], section, mode);
  if (use_format)
    g_string_append_printf(cfg, "format = %s\n", format);
  else if (!strcmp(section, "icecast"))
    g_string_append(cfg, "format = mp3\n");
  if (use_format && faac) {
    g_string_append(cfg, "aacEncoder = faac\n");
    if (ps) g_string_append(cfg, "ps = yes\n");
  }
  g_string_append_printf(cfg, "bitrate = %s\nquality = %s\n",
                         field_text(combo_bitrate), field_text(combo_quality));

  if (!strcmp(dest, "File")) {
    if (!*local) return invalid(error, gettext("Choose a local file for recording."));
    g_string_append_printf(cfg, "fileName = %s\n", local);
  } else {
    mount += strspn(mount, " /");
    if (!*field_text(entry_server) || !*field_text(entry_port) ||
        (!*mount && strcmp(dest, "Shoutcast")))
      return invalid(error, gettext("Enter the server, port and mount point."));
    gboolean is_public = !strcmp(pub, "yes") || !strcmp(pub, gettext("yes")) || !strcmp(pub, "sim");
    const char *prefix = tls && !g_str_has_prefix(server, "tls://") ? "tls://" : "";
    g_string_append_printf(cfg, "server = %s%s\nport = %s\npassword = %s\nmountPoint = %s\n"
                           "name = %s\ndescription = %s\nurl = %s\ngenre = %s\npublic = %s\n",
                           prefix, server, field_text(entry_port),
                           field_text(entry_pass), mount, field_text(entry_radioname),
                           field_text(entry_description), field_text(entry_url),
                           field_text(entry_genre), is_public ? "yes" : "no");
    if (*remote) g_string_append_printf(cfg, "remoteDumpFile = %s\n", remote);
    if (*local) g_string_append_printf(cfg, "localDumpFile = %s\n", local);
  }
  if (*local)
    g_string_append_printf(cfg, "fileAddDate = %s\n",
        gtk_check_button_get_active(GTK_CHECK_BUTTON(checkbutton_adddate)) ? "yes" : "no");

  /* DarkIce reads a maximum of 255 bytes per configuration line. */
  for (const char *line = cfg->str; *line; ) {
    gsize length = strcspn(line, "\n");
    if (length > 255) {
      g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
                  gettext("DarkIce configuration line too long for %.*s."),
                  (int)strcspn(line, " ="), line);
      return FALSE;
    }
    line += length + 1;
  }
  return save(darkice_cfg, cfg, error);
}
