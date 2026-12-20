#include "utils.h"
#include "config.h"

const graphene_vec3_t *
black (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0, 0, 0);
}

const graphene_vec3_t *
white (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 1, 1, 1);
}

const graphene_vec3_t *
red (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 1, 0, 0);
}

const graphene_vec3_t *
green (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0, 1, 0);
}

const graphene_vec3_t *
blue (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0, 0, 1);
}

const graphene_vec3_t *
yellow (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 1, 1, 0);
}

const graphene_vec3_t *
cyan (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0, 1, 1);
}

const graphene_vec3_t *
magenta (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 1, 0, 1);
}

const graphene_vec3_t *
very_dark_grey (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0.012, 0.012, 0.012);
}

const graphene_vec3_t *
dark_grey (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0.07, 0.07, 0.07);
}

const graphene_vec3_t *
medium_grey (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0.4, 0.4, 0.4);
}

const graphene_vec3_t *
grey (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0.5, 0.5, 0.5);
}

const graphene_vec3_t *
light_grey (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0.87, 0.87, 0.87);
}

const graphene_vec3_t *
dark_green (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 0, 0.6, 0);
}

const graphene_vec3_t *
orange (void)
{
  static graphene_vec3_t v;
  return graphene_vec3_init (&v, 1, 0.67, 0);
}

static const char *
examples_get_data_dir (void)
{
  const char *dir = g_getenv ("GTHREE_EXAMPLES_DIR");
  if (dir)
    return dir;
  if (g_file_test (DATADIR "/gthree-examples", G_FILE_TEST_IS_DIR))
    return DATADIR "/gthree-examples";
  return GTHREE_EXAMPLES_SOURCE_DIR;
}

GdkPixbuf *
examples_load_pixbuf (const char *file, GError **error)
{
  GdkPixbuf *pixbuf;
  char *full;

  full = g_build_filename ("/org/gnome/gthree-examples/textures/", file, NULL);

  pixbuf = gdk_pixbuf_new_from_resource (full, NULL);
  if (pixbuf == NULL)
    {
      g_free (full);
      full = g_build_filename (examples_get_data_dir (), "textures", file, NULL);
      pixbuf = gdk_pixbuf_new_from_file (full, error);
    }

  g_free (full);

  return pixbuf;
}

GthreeTexture *
examples_load_texture (const char *file, GError **error)
{
  g_autoptr(GdkPixbuf) pixbuf = examples_load_pixbuf (file, error);
  if (pixbuf == NULL)
    return NULL;

  GthreeTexture *texture = gthree_texture_new_from_pixbuf (pixbuf);
  gthree_texture_set_encoding (texture, GTHREE_ENCODING_FORMAT_SRGB);
  return texture;
}

GthreeCubeTexture *
examples_load_cube_texture (const char *dir, GError **error)
{
  const char *files[] = { "px.jpg", "nx.jpg", "py.jpg", "ny.jpg", "pz.jpg", "nz.jpg" };
  g_autoptr(GPtrArray) face_bytes = g_ptr_array_new_with_free_func ((GDestroyNotify) g_bytes_unref);
  int size = 0;
  gsize stride = 0;
  GthreeMemoryFormat fmt = GTHREE_MEMORY_FORMAT_R8G8B8;

  for (int i = 0; i < 6; i++)
    {
      g_autofree char *file = g_build_filename (dir, files[i], NULL);
      g_autoptr(GdkPixbuf) pixbuf = examples_load_pixbuf (file, error);
      if (pixbuf == NULL)
        return NULL;
      if (i == 0)
        {
          size = gdk_pixbuf_get_width (pixbuf);
          stride = gdk_pixbuf_get_rowstride (pixbuf);
          fmt = gdk_pixbuf_get_has_alpha (pixbuf) ? GTHREE_MEMORY_FORMAT_R8G8B8A8
                                                  : GTHREE_MEMORY_FORMAT_R8G8B8;
        }
      if (gdk_pixbuf_get_width (pixbuf) != size || gdk_pixbuf_get_height (pixbuf) != size)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                       "Cube texture face %s must be %d by %d pixels", file, size, size);
          return NULL;
        }
      g_ptr_array_add (face_bytes,
                       g_bytes_new (gdk_pixbuf_get_pixels (pixbuf),
                                    gdk_pixbuf_get_height (pixbuf) * stride));
    }

  return gthree_cube_texture_new_from_bytes ((GBytes **) face_bytes->pdata, size, stride, fmt);
}

GthreeGeometry *
examples_load_geometry (const char *name, GError **error)
{
  g_autofree char *file = NULL;
  g_autoptr(GBytes) bytes = NULL;

  file = g_build_filename ("/org/gnome/gthree-examples/models/", name, NULL);
  bytes = g_resources_lookup_data (file, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (bytes == NULL)
    {
      char *data;
      gsize size;
      g_free (file);
      file = g_build_filename (examples_get_data_dir (), "models", name, NULL);
      if (g_file_get_contents (file, &data, &size, error))
        bytes = g_bytes_new_take (data, size);
    }

  if (bytes == NULL)
    return NULL;

  return gthree_load_geometry_from_json (g_bytes_get_data (bytes, NULL), error);
}

GthreeLoader *
examples_load_gltl (const char *name, GError **error)
{
  g_autofree char *file = NULL;
  g_autoptr(GBytes) bytes = NULL;

  file = g_build_filename ("/org/gnome/gthree-examples/models/", name, NULL);
  bytes = g_resources_lookup_data (file, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (bytes == NULL)
    {
      char *data;
      gsize size;
      g_free (file);
      file = g_build_filename (examples_get_data_dir (), "models", name, NULL);
      if (g_file_get_contents (file, &data, &size, error))
        bytes = g_bytes_new_take (data, size);
    }

  if (bytes == NULL)
    return NULL;

  return gthree_loader_parse_gltf (bytes, NULL, NULL, error);
}

void
examples_quit_cb (GtkWidget *widget, gpointer data)
{
  gboolean *done = data;

  *done = TRUE;

  g_main_context_wakeup (NULL);
}

GtkWidget *
examples_init (const char *title, GtkWidget **box, gboolean *done)
{
  GtkWidget *window, *outer_box, *button;
  g_autofree char *full_title = NULL;

#ifdef USE_GTK4
  gtk_init ();
#else
  gtk_init (NULL, NULL);
#endif

#ifdef USE_GTK4
  window = gtk_window_new ();
#else
  window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
#endif

  full_title = g_strdup_printf ("%s - %s", title,
#ifdef USE_GTK4
                                "gtk 4"
#else
                                "gtk 3"
#endif
  );
  gtk_window_set_title (GTK_WINDOW (window), full_title);
  gtk_window_set_default_size (GTK_WINDOW (window), 800, 600);
#ifdef USE_GTK3
  gtk_container_set_border_width (GTK_CONTAINER (window), 12);
#endif
  g_signal_connect (window, "destroy", G_CALLBACK (examples_quit_cb), done);

  outer_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, FALSE);
  gtk_box_set_spacing (GTK_BOX (outer_box), 6);
#ifdef USE_GTK4
  gtk_widget_set_margin_start (GTK_WIDGET (outer_box), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (outer_box), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (outer_box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (outer_box), 12);
#endif

#ifdef USE_GTK4
  gtk_window_set_child (GTK_WINDOW (window), outer_box);
#else
  gtk_container_add (GTK_CONTAINER (window), outer_box);
#endif

  *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, FALSE);
  gtk_box_set_spacing (GTK_BOX (*box), 6);
  gtk_box_append (GTK_BOX (outer_box), *box);

  button = gtk_button_new_with_label ("Quit");
  gtk_widget_set_hexpand (button, TRUE);
  gtk_box_append (GTK_BOX (outer_box), button);

  g_signal_connect_swapped (button, "clicked",
#ifdef USE_GTK4
                            G_CALLBACK (gtk_window_destroy),
#else
                            G_CALLBACK (gtk_widget_destroy),
#endif
                            window);

  return window;
}

static gboolean
toggle_fps (GtkWindow *window, guint keyval, GdkModifierType modifiers, GthreeArea *area)
{
  GtkWidget *focus = gtk_window_get_focus (window);

  if (keyval != GDK_KEY_f || (modifiers & gtk_accelerator_get_default_mod_mask ()) ||
      (focus != NULL && focus != GTK_WIDGET (area)))
    return FALSE;

  gthree_area_set_show_fps (area, !gthree_area_get_show_fps (area));
  return TRUE;
}

#ifdef USE_GTK4
static gboolean
fps_key_pressed (GtkEventControllerKey *controller,
                 guint keyval,
                 guint keycode,
                 GdkModifierType modifiers,
                 GthreeArea *area)
{
  GtkWidget *window = gtk_event_controller_get_widget (GTK_EVENT_CONTROLLER (controller));

  return toggle_fps (GTK_WINDOW (window), keyval, modifiers, area);
}
#else
static gboolean
fps_key_pressed (GtkWindow *window, GdkEventKey *event, GthreeArea *area)
{
  return toggle_fps (window, event->keyval, event->state, area);
}
#endif

static void
fps_area_mapped (GtkWidget *area, gpointer data)
{
  GtkWidget *window = gtk_widget_get_ancestor (area, GTK_TYPE_WINDOW);

  g_signal_handlers_disconnect_by_func (area, G_CALLBACK (fps_area_mapped), NULL);
  gtk_window_set_focus (GTK_WINDOW (window), area);

#ifdef USE_GTK4
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect_object (keys, "key-pressed", G_CALLBACK (fps_key_pressed), area, 0);
  gtk_widget_add_controller (window, keys);
#else
  g_signal_connect_object (window, "key-press-event", G_CALLBACK (fps_key_pressed), area, 0);
#endif
}

static void
focus_area_on_click (GtkEventController *controller, int n_press, double x, double y, gpointer data)
{
  gtk_widget_grab_focus (gtk_event_controller_get_widget (controller));
}

GtkWidget *
examples_area_new (GthreeScene *scene, GthreeCamera *camera)
{
  GtkWidget *area = gthree_area_new (scene, camera);
  GtkEventController *click = click_controller_for (area);

#ifdef USE_GTK4
  gtk_widget_set_focusable (area, TRUE);
#else
  gtk_widget_set_can_focus (area, TRUE);
  g_object_set_data_full (G_OBJECT (area), "focus-click", click, g_object_unref);
#endif
  gtk_event_controller_set_propagation_phase (click, GTK_PHASE_CAPTURE);
  g_signal_connect (click, "pressed", G_CALLBACK (focus_area_on_click), NULL);
  g_signal_connect (area, "map", G_CALLBACK (fps_area_mapped), NULL);

  return area;
}

GtkEventController *
motion_controller_for (GtkWidget *widget)
{
  GtkEventController *motion;

#ifdef USE_GTK4
  motion = gtk_event_controller_motion_new ();
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (motion));
#else
  motion = gtk_event_controller_motion_new (widget);
  gtk_widget_add_events (widget, GDK_POINTER_MOTION_MASK);
#endif

  return motion;
}

GtkEventController *
scroll_controller_for (GtkWidget *widget)
{
  GtkEventController *controller;

#ifdef USE_GTK4
  controller = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
  gtk_widget_add_controller (widget, controller);
#else
  controller = gtk_event_controller_scroll_new (widget, GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
  gtk_widget_add_events (widget, GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
#endif

  return controller;
}

GtkEventController *
click_controller_for (GtkWidget *widget)
{
  GtkEventController *controller;

#ifdef USE_GTK4
  controller = GTK_EVENT_CONTROLLER (gtk_gesture_click_new ());
  gtk_widget_add_controller (widget, controller);
#else
  controller = GTK_EVENT_CONTROLLER (gtk_gesture_multi_press_new (widget));
  gtk_widget_add_events (widget, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK);
#endif

  return controller;
}

GtkEventController *
drag_controller_for (GtkWidget *widget)
{
  GtkEventController *controller;

#ifdef USE_GTK4
  controller = GTK_EVENT_CONTROLLER (gtk_gesture_drag_new ());
  gtk_widget_add_controller (widget, controller);
#else
  controller = GTK_EVENT_CONTROLLER (gtk_gesture_drag_new (widget));
  gtk_widget_add_events (widget,
                         GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
#endif

  return controller;
}

void
rgb_init_from_hsl (graphene_vec3_t *color, double hue, double saturation, double lightness)
{
  gdouble original_hue;
  gdouble m1, m2;
  float red, green, blue;

  if (hue >= 0)
    hue = fmod (hue, 360);
  else
    hue = fmod (hue, 360) + 360;
  saturation = CLAMP (saturation, 0, 1);
  lightness = CLAMP (lightness, 0, 1);

  original_hue = hue;

  if (lightness <= 0.5)
    m2 = lightness * (1 + saturation);
  else
    m2 = lightness + saturation - lightness * saturation;
  m1 = 2 * lightness - m2;

  if (saturation == 0)
    {
      red = lightness;
      green = lightness;
      blue = lightness;
    }
  else
    {
      hue = original_hue + 120;
      while (hue > 360)
        hue -= 360;
      while (hue < 0)
        hue += 360;

      if (hue < 60)
        red = m1 + (m2 - m1) * hue / 60;
      else if (hue < 180)
        red = m2;
      else if (hue < 240)
        red = m1 + (m2 - m1) * (240 - hue) / 60;
      else
        red = m1;

      hue = original_hue;
      while (hue > 360)
        hue -= 360;
      while (hue < 0)
        hue += 360;

      if (hue < 60)
        green = m1 + (m2 - m1) * hue / 60;
      else if (hue < 180)
        green = m2;
      else if (hue < 240)
        green = m1 + (m2 - m1) * (240 - hue) / 60;
      else
        green = m1;

      hue = original_hue - 120;
      while (hue > 360)
        hue -= 360;
      while (hue < 0)
        hue += 360;

      if (hue < 60)
        blue = m1 + (m2 - m1) * hue / 60;
      else if (hue < 180)
        blue = m2;
      else if (hue < 240)
        blue = m1 + (m2 - m1) * (240 - hue) / 60;
      else
        blue = m1;
    }

  graphene_vec3_init (color, red, green, blue);
}

void
quaternion_from_unit_vectors (graphene_quaternion_t *q,
                              const graphene_vec3_t *from,
                              const graphene_vec3_t *to)
{
  // assumes direction vectors from and to are normalized
  float EPS = 0.000001;
  float r = graphene_vec3_dot (from, to) + 1.0;
  graphene_vec3_t cross;

  if (r < EPS)
    {
      r = 0;
      if (fabs (graphene_vec3_get_x (from)) > fabs (graphene_vec3_get_z (from)))
        graphene_quaternion_init (q, -graphene_vec3_get_y (from), graphene_vec3_get_x (from), 0, r);
      else
        graphene_quaternion_init (q, 0, -graphene_vec3_get_z (from), graphene_vec3_get_y (from), r);
    }
  else
    {
      graphene_vec3_cross (from, to, &cross);
      graphene_quaternion_init (q, graphene_vec3_get_x (&cross), graphene_vec3_get_y (&cross),
                                graphene_vec3_get_z (&cross), r);
    }

  graphene_quaternion_normalize (q, q);
}

void
vec3_apply_quaternion (const graphene_vec3_t *v,
                       const graphene_quaternion_t *q,
                       graphene_vec3_t *res)
{
  float x, y, z;
  float qx, qy, qz, qw;
  graphene_vec4_t qv;

  x = graphene_vec3_get_x (v);
  y = graphene_vec3_get_y (v);
  z = graphene_vec3_get_z (v);

  graphene_quaternion_to_vec4 (q, &qv);

  qx = graphene_vec4_get_x (&qv);
  qy = graphene_vec4_get_y (&qv);
  qz = graphene_vec4_get_z (&qv);
  qw = graphene_vec4_get_w (&qv);

  // calculate quat * vector

  float ix = qw * x + qy * z - qz * y;
  float iy = qw * y + qz * x - qx * z;
  float iz = qw * z + qx * y - qy * x;
  float iw = -qx * x - qy * y - qz * z;

  // calculate result * inverse quat

  graphene_vec3_init (res, ix * qw + iw * -qx + iy * -qz - iz * -qy,
                      iy * qw + iw * -qy + iz * -qx - ix * -qz,
                      iz * qw + iw * -qz + ix * -qy - iy * -qx);
}

graphene_vec3_t *
vec3_init_from_spherical (graphene_vec3_t *v, const Spherical *s)
{
  float radius = s->radius;
  float sinPhiRadius = sinf (s->phi) * radius;
  graphene_vec3_init (v, sinPhiRadius * sinf (s->theta), cosf (s->phi) * radius,
                      sinPhiRadius * cosf (s->theta));
  return v;
}

Spherical *
spherical_init (Spherical *s, float radius, float phi, float theta)
{
  s->radius = radius;
  s->phi = phi;
  s->theta = theta;
  return s;
}

void
spherical_set_from_vec3 (Spherical *s, const graphene_vec3_t *v)
{
  float radius = graphene_vec3_length (v);
  float theta = 0;
  float phi = 0;

  if (radius != 0)
    {
      theta = atan2f (graphene_vec3_get_x (v), graphene_vec3_get_z (v));
      phi = acosf (CLAMP (graphene_vec3_get_y (v) / radius, -1.0, 1.0));
    }
  s->radius = radius;
  s->phi = phi;
  s->theta = theta;
}

// restrict phi to be betwee EPS and PI-EPS
void
spherical_make_safe (Spherical *s)
{
  float EPS = 0.000001;

  s->phi = fmaxf (EPS, fminf (G_PI - EPS, s->phi));
}
