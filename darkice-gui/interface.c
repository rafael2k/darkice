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

#include <errno.h>
#include <fcntl.h>
#include <glib-unix.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#if !GLIB_CHECK_VERSION(2, 70, 0)
#define g_spawn_check_wait_status g_spawn_check_exit_status
#endif

static GPid child;
static int output_fd = -1;
static guint output_watch, stop_timer, status_watch;
static gboolean input_retry, output_retry;
static gboolean quitting, stopping, asking;
static GString *pending;

static void show_details(gboolean show) {
  gtk_widget_set_visible(scroll_text, show);
  gtk_button_set_label(GTK_BUTTON(button_detail),
                       show ? gettext("Hide Details") : gettext("Show Details"));
  if (!show)
    gtk_window_set_default_size(GTK_WINDOW(window), gtk_widget_get_width(window), -1);
}

void dark_detail(GtkWidget *widget, gpointer data) {
  show_details(!gtk_widget_get_visible(scroll_text));
}

static void append_log(const char *message) {
  GtkTextIter start, end;
  gtk_text_buffer_get_end_iter(buffer, &end);
  gtk_text_buffer_insert(buffer, &end, message, -1);
  /* Bound the log even if the encoder prints a single very long line. */
  int count = gtk_text_buffer_get_char_count(buffer);
  if (count > 128 * 1024) {
    gtk_text_buffer_get_start_iter(buffer, &start);
    gtk_text_buffer_get_iter_at_offset(buffer, &end, count - 96 * 1024);
    gtk_text_buffer_delete(buffer, &start, &end);
  }
  gtk_text_buffer_get_end_iter(buffer, &end);
  gtk_text_view_scroll_to_iter(GTK_TEXT_VIEW(text), &end, 0, FALSE, 0, 0);
}

void dark_error(const char *message) {
  show_details(TRUE);
  append_log(message);
  append_log("\n");
}

/* Keep an incomplete UTF-8 character for the next read. */
static void flush_output(gboolean final) {
  const char *end = pending->str + pending->len;
  if (!final && pending->len) {
    const char *last = g_utf8_find_prev_char(pending->str, end);
    if (last && g_utf8_get_char_validated(last, end - last) == (gunichar)-2)
      end = last;
  }
  gsize length = end - pending->str;
  if (length) {
    g_autofree char *valid = g_utf8_make_valid(pending->str, length);
    append_log(valid);
    g_string_erase(pending, 0, length);
  }
}

/* One bounded read per dispatch leaves time for GTK even during a log burst. */
static gboolean read_output(gint fd, GIOCondition condition, gpointer data) {
  char chunk[16384];
  ssize_t n = read(fd, chunk, sizeof(chunk));
  if (n > 0) {
    g_string_append_len(pending, chunk, n);
    flush_output(FALSE);
    return G_SOURCE_CONTINUE;
  }
  if (n < 0 && (errno == EINTR || errno == EAGAIN))
    return G_SOURCE_CONTINUE;
  flush_output(TRUE);
  output_watch = 0;
  close(output_fd);
  output_fd = -1;
  return G_SOURCE_REMOVE;
}

// DarkSnow generates one output (index 0). Do not interpret diagnostics as
// events: those are free-form text, and can contain user-controlled strings.
static gboolean read_status(GIOChannel *pipe, GIOCondition condition, gpointer data) {
  g_autofree char *line = NULL;
  GIOStatus result = g_io_channel_read_line(pipe, &line, NULL, NULL, NULL);
  if (result == G_IO_STATUS_AGAIN) return G_SOURCE_CONTINUE;
  if (result != G_IO_STATUS_NORMAL) {
    status_watch = 0;
    return G_SOURCE_REMOVE;
  }
  if (stopping) return G_SOURCE_CONTINUE;
  if (!strcmp(line, "input-retrying\n")) input_retry = TRUE;
  else if (!strcmp(line, "input-ready\n")) input_retry = FALSE;
  else if (!strcmp(line, "output-retrying 0\n")) output_retry = TRUE;
  else if (!strcmp(line, "output-ready 0\n")) output_retry = FALSE;
  else if (strcmp(line, "ready\n")) return G_SOURCE_CONTINUE;
  gtk_label_set_text(GTK_LABEL(label_status),
      input_retry ? gettext("Reconnecting audio input…") :
      output_retry ? gettext("Reconnecting output…") : gettext("Streaming Status: Started"));
  return G_SOURCE_CONTINUE;
}

static void child_exited(GPid pid, gint status, gpointer data) {
  g_clear_handle_id(&status_watch, g_source_remove);
  gboolean stopped = stopping;
  stopping = FALSE;
  if (stop_timer) {
    g_source_remove(stop_timer);
    stop_timer = 0;
  }
  if (output_watch) {
    g_source_remove(output_watch);
    output_watch = 0;
    /* The child watch can fire before the pipe's final notification. */
    for (int i = 0; i < 16; i++) {
      if (!read_output(output_fd, G_IO_IN, NULL)) break;
    }
    if (output_fd >= 0) {
      flush_output(TRUE);
      close(output_fd);
      output_fd = -1;
    }
  }
  g_string_free(pending, TRUE);
  pending = NULL;
  g_spawn_close_pid(pid);
  child = 0;
  gtk_widget_set_sensitive(button_start, TRUE);
  gtk_widget_set_sensitive(button_stop, FALSE);
  gtk_label_set_text(GTK_LABEL(label_status), gettext("Streaming Status: Stopped"));
  g_autoptr(GError) error = NULL;
  if (!stopped && !g_spawn_check_wait_status(status, &error))
    dark_error(error->message);
  if (quitting) g_application_quit(g_application_get_default());
}

static void setup_child(gpointer data) {
  /* Only async-signal-safe operations are allowed between fork and exec. */
  dup2(STDOUT_FILENO, STDERR_FILENO);
  /* If the user detaches, closing the log reader must not end the stream. */
  signal(SIGPIPE, SIG_IGN);
}

void dark_start(GtkWidget *widget, gpointer data) {
  if (child) return;

  gtk_text_buffer_set_text(buffer, "", 0);
  const char *verbosity = field_text(combo_verbosity);
  if (!*verbosity || strspn(verbosity, "0123456789") != strlen(verbosity) ||
      g_ascii_strtoull(verbosity, NULL, 10) > 10) {
    dark_error(gettext("Verbosity must be between 0 and 10."));
    return;
  }

  g_autoptr(GError) error = NULL;
  if (!darkice_config_store(&error) || !darksnow_config_store(darksnow_cfg, &error)) {
    dark_error(error->message);
    return;
  }

  int events[2] = {-1, -1};
  const int status_fd = 3;
  const char *argv[] = {backend.path, "-v", verbosity, "-c", darkice_cfg,
                        backend.version ? "-s" : NULL, "3", NULL};
  if (backend.version && !g_unix_open_pipe(events, FD_CLOEXEC, &error)) {
    dark_error(error->message);
    return;
  }
  gboolean started = g_spawn_async_with_pipes_and_fds(NULL, argv, NULL,
      G_SPAWN_DO_NOT_REAP_CHILD, setup_child, NULL, -1, -1, -1,
      &events[1], &status_fd, backend.version ? 1 : 0,
      &child, NULL, &output_fd, NULL, &error);
  if (events[1] >= 0) close(events[1]);
  if (!started) {
    if (events[0] >= 0) close(events[0]);
    dark_error(error->message);
    return;
  }
  if (backend.version) {
    input_retry = output_retry = FALSE;
    g_autoptr(GIOChannel) pipe = g_io_channel_unix_new(events[0]);
    g_io_channel_set_close_on_unref(pipe, TRUE);
    g_io_channel_set_encoding(pipe, NULL, NULL);
    g_io_channel_set_flags(pipe, G_IO_FLAG_NONBLOCK, NULL);
    status_watch = g_io_add_watch(pipe, G_IO_IN | G_IO_HUP | G_IO_ERR, read_status, NULL);
  }

  g_autofree char *command = g_strjoinv(" ", (char **)argv);
  append_log(command);
  append_log("\n");
  pending = g_string_new(NULL);
  g_child_watch_add(child, child_exited, NULL);
  gtk_widget_set_sensitive(button_start, FALSE);
  gtk_widget_set_sensitive(button_stop, TRUE);
  gtk_label_set_text(GTK_LABEL(label_status), backend.version ?
      gettext("Starting DarkIce…") : gettext("Streaming Status: Started"));
  if (!g_unix_set_fd_nonblocking(output_fd, TRUE, &error)) {
    close(output_fd);
    output_fd = -1;
    dark_error(error->message);
    return;
  }
  output_watch = g_unix_fd_add_full(G_PRIORITY_DEFAULT_IDLE, output_fd,
      G_IO_IN | G_IO_HUP | G_IO_ERR, read_output, NULL, NULL);
}

static gboolean force_stop(gpointer data) {
  if (child) kill(child, SIGKILL);
  stop_timer = 0;
  return G_SOURCE_REMOVE;
}

void dark_stop(GtkWidget *widget, gpointer data) {
  if (!child || stopping) return;
  stopping = TRUE;
  gtk_widget_set_sensitive(button_stop, FALSE);
  gtk_label_set_text(GTK_LABEL(label_status), gettext("Stopping DarkIce…"));
  kill(child, SIGTERM);
  stop_timer = g_timeout_add_seconds(5, force_stop, NULL);
}

void dark_detach(GSimpleAction *action, GVariant *parameter, gpointer data) {
  g_application_quit(g_application_get_default());
}

static void quit_response(GObject *source, GAsyncResult *result, gpointer data) {
  int response = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source), result, NULL);
  asking = FALSE;
  if (response == 2 && child) {
    quitting = TRUE;
    dark_stop(NULL, NULL);
  } else if (response == 1 || response == 2) {
    g_application_quit(g_application_get_default());
  }
}

void dark_quit(GSimpleAction *action, GVariant *parameter, gpointer data) {
  if (!child) {
    g_application_quit(g_application_get_default());
    return;
  }
  if (quitting || asking) return;
  asking = TRUE;
  g_autoptr(GtkAlertDialog) dialog = gtk_alert_dialog_new("%s", gettext("Stop DarkIce before quitting?"));
  const char *buttons[] = {gettext("Cancel"), gettext("Keep streaming"),
                           gettext("Stop Streaming"), NULL};
  gtk_alert_dialog_set_buttons(dialog, buttons);
  gtk_alert_dialog_set_cancel_button(dialog, 0);
  gtk_alert_dialog_set_default_button(dialog, 0);
  gtk_alert_dialog_choose(dialog, GTK_WINDOW(window), NULL, quit_response, NULL);
}

gboolean main_quit(GtkWindow *widget, gpointer data) {
  dark_quit(NULL, NULL, NULL);
  return TRUE;
}
