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

#ifndef __GTK_H__
#include <gtk/gtk.h>
#endif

#ifndef __GLOBAL_H__
#include "global.h"
#endif

#ifdef USE_TOOLTIP
#define TOOLTIP 1
#else 
#define TOOLTIP 0
#endif

#include <stdio.h>
#include <stdlib.h>
#include <libintl.h>

void set_all_tooltips(void) {
  if (!TOOLTIP) return;
  gtk_widget_set_tooltip_text(entry_server,
      gettext("Enter a hostname or address without a port or path. For TLS, use the name on the certificate."));
  gtk_widget_set_tooltip_text(entry_port,
      gettext("Enter the source port. For Icecast 2 (TLS), use the TLS source port."));
  gtk_widget_set_tooltip_text(entry_mountpoint,
      gettext("Enter a mount point such as radio.opus, radio.ogg or radio.loas."));
  gtk_widget_set_tooltip_text(entry_pass,
      gettext("Use the source password. Saved profiles contain this password in plain text."));
  gtk_widget_set_tooltip_text(entry_remotedump,
      gettext("Optional recording path on an Icecast 1 server."));
  gtk_widget_set_tooltip_text(entry_localdump,
      gettext("Choose a recording path for File or save a copy of the outgoing stream. An existing file may be overwritten."));
  gtk_widget_set_tooltip_text(checkbutton_adddate,
      gettext("Insert the local date and time before the file extension."));
  gtk_widget_set_tooltip_text(combo_verbosity,
      gettext("Set the DarkIce log level from 0 to 10. Try 3 and open Show Details."));
  gtk_widget_set_tooltip_text(combo_device,
      gettext("For ALSA, try default or a stable device name such as hw:CARD=Audio,DEV=1. Use jack_auto for automatic JACK connections."));
  gtk_widget_set_tooltip_text(combo_bitspersample,
      gettext("Use 16 for Opus and AAC. For ALSA with Ogg Vorbis or FLAC, 24 detects the layout automatically."));
}
