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

#ifndef DARKSNOW_INTERFACE_H
#define DARKSNOW_INTERFACE_H

#include <gtk/gtk.h>

void dark_start(GtkWidget *widget, gpointer data);
void dark_stop(GtkWidget *widget, gpointer data);
void dark_detail(GtkWidget *widget, gpointer data);
void dark_error(const char *message);
void dark_quit(GSimpleAction *action, GVariant *parameter, gpointer data);
void dark_detach(GSimpleAction *action, GVariant *parameter, gpointer data);
gboolean main_quit(GtkWindow *widget, gpointer data);

#endif
