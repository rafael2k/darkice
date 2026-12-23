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

#ifndef DARKSNOW_GLOBAL_H
#define DARKSNOW_GLOBAL_H

#include <gtk/gtk.h>
#include <libintl.h>

extern char *darksnow_cfg;
extern char *darkice_cfg;
extern GtkTextBuffer *buffer;
extern GtkWidget *window;
extern GtkWidget *button_start;
extern GtkWidget *button_stop;
extern GtkWidget *button_detail;
extern GtkWidget *label_status;
extern GtkWidget *scroll_text;
extern GtkWidget *text;
extern GtkWidget *entry_localdump;
extern GtkWidget *checkbutton_adddate;
extern GtkWidget *entry_remotedump;
extern GtkWidget *entry_server;
extern GtkWidget *entry_port;
extern GtkWidget *entry_mountpoint;
extern GtkWidget *entry_pass;
extern GtkWidget *entry_radioname;
extern GtkWidget *entry_description;
extern GtkWidget *entry_url;
extern GtkWidget *entry_genre;
extern GtkWidget *combo_icecast;
extern GtkWidget *combo_format;
extern GtkWidget *combo_bitrate;
extern GtkWidget *combo_bitratemode;
extern GtkWidget *combo_samplerate;
extern GtkWidget *combo_quality;
extern GtkWidget *combo_bitspersample;
extern GtkWidget *combo_channel;
extern GtkWidget *combo_buffersize;
extern GtkWidget *combo_device;
extern GtkWidget *combo_public;
extern GtkWidget *combo_verbosity;

#endif
