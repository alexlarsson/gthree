#pragma once

#include <glib.h>

typedef struct {
  guint program;
  guint vao;
  int digits_location;
  gboolean initialized;
  gint64 sample_start;
  guint frames;
  int fps;
  int drawn_fps;
} GthreeGtkFps;

G_GNUC_INTERNAL void gthree_gtk_fps_reset (GthreeGtkFps *meter);
G_GNUC_INTERNAL void gthree_gtk_fps_clear (GthreeGtkFps *meter);
G_GNUC_INTERNAL void
gthree_gtk_fps_draw (GthreeGtkFps *meter, int width, int height, int scale, gint64 now);
