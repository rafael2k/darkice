/* DarkSnow - GPL-2.0-or-later */
#ifndef DARKSNOW_BACKEND_H
#define DARKSNOW_BACKEND_H
#include <gio/gio.h>

typedef struct {
  char *path;
  char *version;
  char **formats;
  char **inputs;
  gboolean tls;
  gboolean faac, faac_ps, faac_usac;
} Backend;

extern Backend backend;
void backend_probe(const char *argv0, GAsyncReadyCallback callback, gpointer data);
void backend_finish(GSubprocess *proc, GAsyncResult *result);
void backend_clear(void);
gboolean backend_format(const char *format);
gboolean backend_input(const char *input);
#endif
