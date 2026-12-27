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
