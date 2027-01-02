#include <math.h>
#include <stdlib.h>
#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include "utils.h"

#define SUN_INTENSITY 100

typedef enum {
  MOVE_FORWARD = 1 << 0,
  MOVE_BACK = 1 << 1,
  MOVE_LEFT = 1 << 2,
  MOVE_RIGHT = 1 << 3,
  MOVE_DOWN = 1 << 4,
  MOVE_UP = 1 << 5,
} Movement;

typedef struct {
  GthreeScene *scene;
  GthreePerspectiveCamera *camera;
  GthreeDirectionalLight *sun;
  GthreeSky *sky;
  GthreeLightProbeGrid *grid;
  GthreeLightProbeGrid *bounce_grid;
  GthreeInstancedMesh *markers;
  graphene_box_t bounds;
  graphene_point3d_t center;
  float span;
  int nx, ny, nz;
  int sample;
  gboolean rebake;
  gboolean baking;
  gboolean progress_dirty;
  char *bake_error;
  guint movement;
  gint64 frame_time;
  float yaw, pitch;
  float drag_yaw, drag_pitch;
  GtkWidget *area;
  GtkWidget *indirect, *show_probes, *shadows, *bounce;
  GtkSpinButton *density, *azimuth, *elevation, *intensity;
  GtkProgressBar *progress;
} Demo;

static gboolean
check_active (GtkWidget *check)
{
#ifdef USE_GTK4
  return gtk_check_button_get_active (GTK_CHECK_BUTTON (check));
#else
  return gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (check));
#endif
}

static void
request_bake (GtkWidget *widget, Demo *demo)
{
  demo->rebake = TRUE;
  gtk_gl_area_queue_render (GTK_GL_AREA (demo->area));
}

static void
update_visibility (GtkWidget *widget, Demo *demo)
{
  if (demo->grid)
    gthree_object_set_visible (GTHREE_OBJECT (demo->grid), check_active (demo->indirect));
  if (demo->markers)
    gthree_object_set_visible (GTHREE_OBJECT (demo->markers), check_active (demo->show_probes));
  if (widget)
    gtk_gl_area_queue_render (GTK_GL_AREA (demo->area));
}

static void
update_sun (Demo *demo)
{
  float azimuth = gtk_spin_button_get_value (demo->azimuth) * G_PI / 180;
  float elevation = gtk_spin_button_get_value (demo->elevation) * G_PI / 180;
  float x = cosf (elevation) * sinf (azimuth);
  float y = sinf (elevation);
  float z = cosf (elevation) * cosf (azimuth);
  graphene_vec3_t direction;
  gthree_sky_set_sun_position (demo->sky, graphene_vec3_init (&direction, x, y, z));
  gthree_object_set_position_xyz (GTHREE_OBJECT (demo->sun), demo->center.x + demo->span * x,
                                  demo->center.y + demo->span * y, demo->center.z + demo->span * z);
  gthree_light_set_intensity (GTHREE_LIGHT (demo->sun),
                              gtk_spin_button_get_value (demo->intensity));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (demo->sun), check_active (demo->shadows));
  gthree_light_shadow_set_needs_update (gthree_light_get_shadow (GTHREE_LIGHT (demo->sun)), TRUE);
}

static void
sample_coordinates (Demo *demo, int sample, int *x, int *y, int *z)
{
  *x = sample % demo->nx;
  *z = sample / demo->nx % demo->nz;
  *y = sample / (demo->nx * demo->nz);
}

static GthreeLightProbeGrid *
new_grid (Demo *demo, GError **error)
{
  return gthree_light_probe_grid_new_full (&demo->bounds, demo->nx, demo->ny, demo->nz, TRUE, 0.5,
                                           error);
}

static GthreeInstancedMesh *
new_markers (Demo *demo, GthreeLightProbeGrid *grid)
{
  g_autoptr(GthreeGeometry) sphere = gthree_geometry_new_sphere (demo->span * 0.0038, 12, 8);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  int count = demo->nx * demo->ny * demo->nz;
  GthreeInstancedMesh *markers =
      gthree_instanced_mesh_new (sphere, GTHREE_MATERIAL (material), count);
  graphene_vec3_t gray;
  graphene_vec3_init (&gray, 0.02, 0.02, 0.02);
  for (int i = 0; i < count; i++)
    {
      int x, y, z;
      graphene_point3d_t position;
      graphene_matrix_t matrix;
      sample_coordinates (demo, i, &x, &y, &z);
      gthree_light_probe_grid_get_probe_position (grid, x, y, z, &position);
      graphene_matrix_init_translate (&matrix, &position);
      gthree_instanced_mesh_set_matrix_at (markers, i, &matrix);
      gthree_instanced_mesh_set_color_at (markers, i, &gray);
    }
  return markers;
}

static gboolean
start_bake (Demo *demo, GError **error)
{
  demo->nx = gtk_spin_button_get_value_as_int (demo->density);
  demo->ny = demo->nz = (7 * demo->nx + 5) / 10;
  g_autoptr(GthreeLightProbeGrid) grid = new_grid (demo, error);
  if (!grid)
    return FALSE;
  g_autoptr(GthreeInstancedMesh) markers = new_markers (demo, grid);

  if (demo->grid)
    gthree_object_remove_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (demo->grid));
  if (demo->markers)
    gthree_object_remove_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (demo->markers));
  g_clear_object (&demo->bounce_grid);
  demo->grid = grid;
  demo->markers = markers;
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (grid));
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (markers));
  update_visibility (NULL, demo);
  update_sun (demo);
  demo->sample = 0;
  demo->baking = TRUE;
  return TRUE;
}

static void
set_marker_color (Demo *demo, int sample, int x, int y, int z)
{
  graphene_vec3_t radiance, marker_base;
  gthree_light_probe_grid_get_probe_coefficient (demo->grid, x, y, z, 0, &radiance);
  graphene_vec3_scale (&radiance, 0.282095f, &radiance);
  graphene_vec3_add (&radiance, graphene_vec3_init (&marker_base, 0.08, 0.08, 0.08), &radiance);
  gthree_instanced_mesh_set_color_at (demo->markers, sample, &radiance);
}

static gboolean
bake_probe (Demo *demo, GthreeRenderer *renderer, GError **error)
{
  gboolean bounce = demo->bounce_grid != NULL;
  GthreeLightProbeGrid *target = bounce ? demo->bounce_grid : demo->grid;
  graphene_point3d_t position;
  graphene_vec3_t capture;
  int x, y, z;
  sample_coordinates (demo, demo->sample, &x, &y, &z);
  gthree_light_probe_grid_get_probe_position (target, x, y, z, &position);
  graphene_point3d_to_vec3 (&position, &capture);

  /* The second pass reads the completed first pass while writing into a separate grid. */
  gthree_object_set_visible (GTHREE_OBJECT (demo->grid), bounce);
  gthree_object_set_visible (GTHREE_OBJECT (demo->markers), FALSE);
  g_autoptr(GthreeLightProbe) probe = gthree_light_probe_new_from_scene (
      renderer, demo->scene, &capture, demo->span * 0.0016, demo->span * 2, 32, error);
  update_visibility (NULL, demo);
  if (!probe)
    return FALSE;
  gthree_light_probe_grid_set_probe (target, x, y, z, probe);
  if (!bounce)
    set_marker_color (demo, demo->sample, x, y, z);

  int count = demo->nx * demo->ny * demo->nz;
  demo->sample++;
  if (demo->sample < count)
    return TRUE;

  if (!bounce && check_active (demo->bounce))
    {
      demo->bounce_grid = new_grid (demo, error);
      demo->sample = 0;
      return demo->bounce_grid != NULL;
    }

  if (bounce)
    {
      gthree_object_remove_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (demo->grid));
      demo->grid = demo->bounce_grid;
      gthree_object_add_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (demo->grid));
      g_clear_object (&demo->bounce_grid);
      for (int i = 0; i < count; i++)
        {
          sample_coordinates (demo, i, &x, &y, &z);
          set_marker_color (demo, i, x, y, z);
        }
      update_visibility (NULL, demo);
    }
  demo->baking = FALSE;
  return TRUE;
}

static void
update_progress (Demo *demo)
{
  int count = demo->nx * demo->ny * demo->nz;
  g_autofree char *text = NULL;
  if (demo->bake_error)
    text = g_strdup ("Bake failed");
  else if (demo->baking)
    text = g_strdup_printf ("%s %d / %d", demo->bounce_grid ? "Bounce" : "Direct", demo->sample,
                            count);
  else
    text = g_strdup_printf ("%d probes baked", count);
  gtk_progress_bar_set_text (demo->progress, text);
  gtk_progress_bar_set_fraction (demo->progress, (double) demo->sample / count);
  gtk_widget_set_tooltip_text (GTK_WIDGET (demo->progress), demo->bake_error);
  demo->progress_dirty = FALSE;
}

static gboolean
render (GtkGLArea *area, GdkGLContext *context, Demo *demo)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (area));
  if (!renderer)
    return FALSE;

  if (demo->rebake || demo->baking)
    {
      gint64 deadline = g_get_monotonic_time () + 8000;
      g_autoptr(GError) error = NULL;
      g_clear_pointer (&demo->bake_error, g_free);
      gboolean ready = !demo->rebake || start_bake (demo, &error);
      demo->rebake = FALSE;
      gthree_renderer_set_shadow_map_enabled (renderer, check_active (demo->shadows));
      for (int i = 0; i < 4 && ready && demo->baking; i++)
        {
          ready = bake_probe (demo, renderer, &error);
          if (g_get_monotonic_time () >= deadline)
            break;
        }
      if (!ready)
        {
          demo->baking = FALSE;
          demo->bake_error = g_strdup (error->message);
          g_warning ("Light probe %d (%s pass): %s", demo->sample + 1,
                     demo->bounce_grid ? "bounce" : "direct", error->message);
        }
      demo->progress_dirty = TRUE;
      gtk_gl_area_attach_buffers (area);
    }
  return FALSE;
}

static void
renderer_changed (GthreeArea *area, GParamSpec *pspec, Demo *demo)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (area);
  if (!renderer)
    return;

  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_ACES_FILMIC);
  gthree_renderer_set_shadow_map_type (renderer, GTHREE_SHADOW_MAP_TYPE_PCF);
  gthree_renderer_set_shadow_map_enabled (renderer, check_active (demo->shadows));
  gthree_light_shadow_set_needs_update (gthree_light_get_shadow (GTHREE_LIGHT (demo->sun)), TRUE);
}

static void
update_view (Demo *demo)
{
  const graphene_vec3_t *p = gthree_object_get_position (GTHREE_OBJECT (demo->camera));
  gthree_object_look_at_xyz (GTHREE_OBJECT (demo->camera),
                             graphene_vec3_get_x (p) + sinf (demo->yaw) * cosf (demo->pitch),
                             graphene_vec3_get_y (p) + sinf (demo->pitch),
                             graphene_vec3_get_z (p) - cosf (demo->yaw) * cosf (demo->pitch));
}

static void
drag_begin (GtkGestureDrag *gesture, double x, double y, Demo *demo)
{
  gtk_widget_grab_focus (demo->area);
  demo->drag_yaw = demo->yaw;
  demo->drag_pitch = demo->pitch;
}

static void
drag_update (GtkGestureDrag *gesture, double x, double y, Demo *demo)
{
  demo->yaw = demo->drag_yaw + x * 0.004;
  demo->pitch = CLAMP (demo->drag_pitch - y * 0.004, -1.55, 1.55);
  update_view (demo);
  gtk_gl_area_queue_render (GTK_GL_AREA (demo->area));
}

static gboolean
movement_key (Demo *demo, guint key, gboolean pressed)
{
  guint direction;
  switch (gdk_keyval_to_lower (key))
    {
    case GDK_KEY_w:
      direction = MOVE_FORWARD;
      break;
    case GDK_KEY_s:
      direction = MOVE_BACK;
      break;
    case GDK_KEY_a:
      direction = MOVE_LEFT;
      break;
    case GDK_KEY_d:
      direction = MOVE_RIGHT;
      break;
    case GDK_KEY_q:
      direction = MOVE_DOWN;
      break;
    case GDK_KEY_e:
      direction = MOVE_UP;
      break;
    default:
      return FALSE;
    }
  if (pressed)
    demo->movement |= direction;
  else
    demo->movement &= ~direction;
  return TRUE;
}

#ifdef USE_GTK4
static gboolean
key_press (GtkEventControllerKey *controller,
           guint key,
           guint code,
           GdkModifierType modifiers,
           Demo *demo)
{
  return movement_key (demo, key, TRUE);
}

static void
key_release (GtkEventControllerKey *controller,
             guint key,
             guint code,
             GdkModifierType modifiers,
             Demo *demo)
{
  movement_key (demo, key, FALSE);
}
#else
static gboolean
key_event (GtkWidget *widget, GdkEventKey *event, Demo *demo)
{
  return movement_key (demo, event->keyval, event->type == GDK_KEY_PRESS);
}
#endif

static void
focus_changed (GtkWidget *area, GParamSpec *pspec, Demo *demo)
{
  if (!gtk_widget_has_focus (area))
    demo->movement = 0;
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
  Demo *demo = user_data;
  gint64 now = gdk_frame_clock_get_frame_time (clock);
  float dt = demo->frame_time ? MIN (0.1, (now - demo->frame_time) / (double) G_USEC_PER_SEC) : 0;
  demo->frame_time = now;
  if (demo->progress_dirty)
    update_progress (demo);
  if (demo->movement)
    {
      guint keys = demo->movement;
      int forward = !!(keys & MOVE_FORWARD) - !!(keys & MOVE_BACK);
      int right = !!(keys & MOVE_RIGHT) - !!(keys & MOVE_LEFT);
      int up = !!(keys & MOVE_UP) - !!(keys & MOVE_DOWN);
      float step = dt * demo->span * 0.08;
      float sin_yaw = sinf (demo->yaw), cos_yaw = cosf (demo->yaw);
      GthreeObject *camera = GTHREE_OBJECT (demo->camera);
      const graphene_vec3_t *p = gthree_object_get_position (camera);
      gthree_object_set_position_xyz (
          camera, graphene_vec3_get_x (p) + step * (forward * sin_yaw + right * cos_yaw),
          graphene_vec3_get_y (p) + step * up,
          graphene_vec3_get_z (p) + step * (right * sin_yaw - forward * cos_yaw));
      update_view (demo);
    }
  if (demo->movement || demo->rebake || demo->baking)
    gtk_gl_area_queue_render (GTK_GL_AREA (widget));
  return G_SOURCE_CONTINUE;
}

static void
resize (GtkGLArea *area, int width, int height, GthreePerspectiveCamera *camera)
{
  if (width > 0 && height > 0)
    gthree_perspective_camera_set_aspect (camera, (float) width / height);
}

static GtkWidget *
add_check (GtkWidget *box, const char *label, gboolean active, GCallback callback, Demo *demo)
{
  GtkWidget *check = gtk_check_button_new_with_mnemonic (label);
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), active);
#endif
  gtk_box_append (GTK_BOX (box), check);
  g_signal_connect (check, "toggled", callback, demo);
  return check;
}

static GtkSpinButton *
add_setting (GtkGrid *grid, int row, const char *label, int min, int max, int value, Demo *demo)
{
  GtkWidget *caption = gtk_label_new_with_mnemonic (label);
  GtkWidget *spin = gtk_spin_button_new_with_range (min, max, 1);
  gtk_label_set_xalign (GTK_LABEL (caption), 0);
  gtk_label_set_mnemonic_widget (GTK_LABEL (caption), spin);
  gtk_spin_button_set_value (GTK_SPIN_BUTTON (spin), value);
  gtk_grid_attach (grid, caption, 0, row, 1, 1);
  gtk_grid_attach (grid, spin, 1, row, 1, 1);
  g_signal_connect (spin, "value-changed", G_CALLBACK (request_bake), demo);
  return GTK_SPIN_BUTTON (spin);
}

static void
add_controls (GtkWidget *content, Demo *demo)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_box_append (GTK_BOX (content), box);
  demo->indirect =
      add_check (box, "_Indirect lighting", TRUE, G_CALLBACK (update_visibility), demo);
  demo->show_probes = add_check (box, "Show _probes", FALSE, G_CALLBACK (update_visibility), demo);
  demo->shadows = add_check (box, "_Shadows", TRUE, G_CALLBACK (request_bake), demo);
  demo->bounce = add_check (box, "Second _bounce", TRUE, G_CALLBACK (request_bake), demo);

  GtkGrid *settings = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_row_spacing (settings, 6);
  gtk_grid_set_column_spacing (settings, 10);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (settings));
  demo->density = add_setting (settings, 0, "_Probes along X", 4, 16, 10, demo);
  demo->azimuth = add_setting (settings, 1, "Sun _azimuth", -180, 180, -75, demo);
  demo->elevation = add_setting (settings, 2, "Sun _elevation", 5, 85, 60, demo);
  demo->intensity =
      add_setting (settings, 3, "Sun in_tensity", 0, SUN_INTENSITY, SUN_INTENSITY, demo);

  GtkWidget *rebake = gtk_button_new_with_mnemonic ("_Rebake");
  g_signal_connect (rebake, "clicked", G_CALLBACK (request_bake), demo);
  gtk_box_append (GTK_BOX (box), rebake);
  demo->progress = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_progress_bar_set_show_text (demo->progress, TRUE);
  gtk_progress_bar_set_text (demo->progress, "Preparing probes");
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (demo->progress));
}

static gboolean
prepare_object (GthreeObject *object, gpointer data)
{
  if (GTHREE_IS_MESH (object))
    {
      gthree_object_set_cast_shadow (object, TRUE);
      gthree_object_set_receive_shadow (object, TRUE);
    }
  else if (GTHREE_IS_LIGHT (object))
    gthree_object_set_visible (object, FALSE);
  return TRUE;
}

static void
setup_scene (Demo *demo, const graphene_box_t *box)
{
  graphene_point3d_t min;
  graphene_vec3_t size, color;
  graphene_box_get_min (box, &min);
  graphene_box_get_center (box, &demo->center);
  graphene_box_get_size (box, &size);
  float width = graphene_vec3_get_x (&size);
  float height = graphene_vec3_get_y (&size);
  float depth = graphene_vec3_get_z (&size);
  demo->span = MAX (width, MAX (height, depth));

  graphene_box_init (&demo->bounds,
                     &GRAPHENE_POINT3D_INIT (demo->center.x - 0.39 * width, min.y + 0.045 * height,
                                             demo->center.z - 0.29 * depth),
                     &GRAPHENE_POINT3D_INIT (demo->center.x + 0.39 * width, min.y + 1.07 * height,
                                             demo->center.z + 0.29 * depth));
  gthree_object_traverse (GTHREE_OBJECT (demo->scene), prepare_object, NULL);

  g_autoptr(GthreeSky) sky = gthree_sky_new ();
  demo->sky = sky;
  gthree_sky_set_turbidity (sky, 10);
  gthree_sky_set_rayleigh (sky, 2);
  gthree_sky_set_show_sun_disc (sky, FALSE);
  gthree_object_set_scale_uniform (GTHREE_OBJECT (sky), MAX (450000, demo->span * 16));
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (sky));

  gthree_color_from_srgb_hex (0xfff2dc, &color);
  g_autoptr(GthreeDirectionalLight) sun = gthree_directional_light_new (&color, SUN_INTENSITY);
  demo->sun = sun;
  GthreeObject *target = gthree_directional_light_get_target (sun);
  gthree_object_set_position_point3d (target, &demo->center);
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), target);
  gthree_object_add_child (GTHREE_OBJECT (demo->scene), GTHREE_OBJECT (sun));

  GthreeLightShadow *shadow = gthree_light_get_shadow (GTHREE_LIGHT (sun));
  float range = demo->span * 0.70;
  g_autoptr(GthreeOrthographicCamera) shadow_camera =
                gthree_orthographic_camera_new (-range, range, range, -range, 0.05, demo->span * 2);
  gthree_light_shadow_set_camera (shadow, GTHREE_CAMERA (shadow_camera));
  gthree_light_shadow_set_map_size (shadow, 2048, 2048);
  gthree_light_shadow_set_bias (shadow, -0.00015);
  gthree_light_shadow_set_normal_bias (shadow, demo->span * 0.0008);
  gthree_light_shadow_set_auto_update (shadow, FALSE);

  gthree_camera_set_near (GTHREE_CAMERA (demo->camera), demo->span * 0.003);
  gthree_camera_set_far (GTHREE_CAMERA (demo->camera), demo->span * 4);
  gthree_object_set_position_xyz (GTHREE_OBJECT (demo->camera), demo->center.x - 0.24 * width,
                                  min.y + 0.47 * height, demo->center.z + 0.04 * depth);
  demo->yaw = G_PI_2;
  demo->pitch = -0.13;
  update_view (demo);
}

int
main (int argc, char *argv[])
{
  if (argc != 2 || g_str_equal (argv[1], "--help"))
    {
      g_print ("Usage: %s /path/to/Sponza.gltf\n", argv[0]);
      return argc == 2 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

  g_autoptr(GFile) file = g_file_new_for_commandline_arg (argv[1]);
  g_autoptr(GFile) parent = g_file_get_parent (file);
  g_autoptr(GError) error = NULL;
  g_autoptr(GBytes) bytes = g_file_load_bytes (file, NULL, NULL, &error);
  g_autoptr(GthreeLoader) loader =
                bytes ? gthree_loader_parse_gltf (bytes, parent, NULL, &error) : NULL;
  if (!loader)
    {
      g_printerr ("Cannot load %s: %s\n", argv[1], error->message);
      return EXIT_FAILURE;
    }
  GthreeScene *scene =
      gthree_loader_get_scene (loader, MAX (0, gthree_loader_get_default_scene_index (loader)));
  if (!scene)
    {
      g_printerr ("No scene found in %s\n", argv[1]);
      return EXIT_FAILURE;
    }

  graphene_box_t bounds;
  gthree_object_update_matrix_world (GTHREE_OBJECT (scene), TRUE);
  gthree_object_get_mesh_extents (GTHREE_OBJECT (scene), &bounds);
  graphene_vec3_t size;
  graphene_box_get_size (&bounds, &size);
  if (!(graphene_vec3_get_x (&size) > 0 && graphene_vec3_get_y (&size) > 0 &&
        graphene_vec3_get_z (&size) > 0 && isfinite (graphene_vec3_length (&size))))
    {
      g_printerr ("The scene needs finite three-dimensional mesh bounds\n");
      return EXIT_FAILURE;
    }

  gboolean done = FALSE;
  GtkWidget *box;
  GtkWidget *window = examples_init ("Sponza light probes", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1100, 710);
  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (60, 1, 0.1, 100);
  Demo demo = { .scene = scene, .camera = camera, .rebake = TRUE };
  setup_scene (&demo, &bounds);

  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_vexpand (content, TRUE);
  gtk_box_append (GTK_BOX (box), content);
  demo.area = examples_area_new (scene, GTHREE_CAMERA (camera));
  gtk_widget_set_hexpand (demo.area, TRUE);
  gtk_widget_set_vexpand (demo.area, TRUE);
  gtk_box_append (GTK_BOX (content), demo.area);
  add_controls (content, &demo);

  GtkEventController *drag = drag_controller_for (demo.area);
  g_signal_connect (drag, "drag-begin", G_CALLBACK (drag_begin), &demo);
  g_signal_connect (drag, "drag-update", G_CALLBACK (drag_update), &demo);
#ifdef USE_GTK4
  GtkEventController *keys = gtk_event_controller_key_new ();
  g_signal_connect (keys, "key-pressed", G_CALLBACK (key_press), &demo);
  g_signal_connect (keys, "key-released", G_CALLBACK (key_release), &demo);
  gtk_widget_add_controller (demo.area, keys);
#else
  g_autoptr(GtkEventController) drag_owner = drag;
  g_signal_connect (demo.area, "key-press-event", G_CALLBACK (key_event), &demo);
  g_signal_connect (demo.area, "key-release-event", G_CALLBACK (key_event), &demo);
#endif
  g_signal_connect (demo.area, "notify::has-focus", G_CALLBACK (focus_changed), &demo);
  g_signal_connect (demo.area, "notify::renderer", G_CALLBACK (renderer_changed), &demo);
  g_signal_connect (demo.area, "resize", G_CALLBACK (resize), camera);
  g_signal_connect (demo.area, "render", G_CALLBACK (render), &demo);
  gtk_widget_add_tick_callback (demo.area, tick, &demo, NULL);

  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_clear_object (&demo.bounce_grid);
  g_free (demo.bake_error);
  return EXIT_SUCCESS;
}
