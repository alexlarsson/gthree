#include <math.h>
#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include "utils.h"
#include "orbitcontrols.h"

static GthreeScene *scene;
static GthreeLineMaterial *material;
static GthreeLine2 *line;
static GthreePerspectiveCamera *perspective;
static GthreeOrthographicCamera *orthographic;
static GthreeCamera *camera;
static GthreeEffectComposer *composer;
static GthreePass *render_pass, *orthographic_pass;
static GthreeOrbitControls *orbit;
static GtkWidget *area, *width_scale, *hit_label;
static gboolean world_units;

static gboolean
active (GtkWidget *check)
{
#ifdef USE_GTK4
  return gtk_check_button_get_active (GTK_CHECK_BUTTON (check));
#else
  return gtk_toggle_button_get_active (GTK_TOGGLE_BUTTON (check));
#endif
}

static void
width_changed (GtkRange *range, gpointer data)
{
  float width = gtk_range_get_value (range);
  gthree_line_material_set_line_width (material, width);
  gtk_widget_queue_draw (area);
}

static void
world_toggled (GtkWidget *check, gpointer data)
{
  float width = gtk_range_get_value (GTK_RANGE (width_scale));
  world_units = active (check);
  gthree_line_material_set_world_units (material, world_units);
  gtk_range_set_range (GTK_RANGE (width_scale), world_units ? 0.02 : 1, world_units ? 0.8 : 40);
  gtk_range_set_increments (GTK_RANGE (width_scale), world_units ? 0.02 : 1, world_units ? 0.1 : 5);
  gtk_scale_set_digits (GTK_SCALE (width_scale), world_units ? 2 : 0);
  gtk_range_set_value (GTK_RANGE (width_scale), world_units ? width * 0.02 : width / 0.02);
  width_changed (GTK_RANGE (width_scale), NULL);
}

static void
dashed_toggled (GtkWidget *check, gpointer data)
{
  gthree_line_material_set_dashed (material, active (check));
  gtk_widget_queue_draw (area);
}

static void
colors_toggled (GtkWidget *check, gpointer data)
{
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), active (check));
  gtk_widget_queue_draw (area);
}

static void
coverage_toggled (GtkWidget *check, gpointer data)
{
  gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), active (check));
  gtk_widget_queue_draw (area);
}

static void
msaa_toggled (GtkWidget *check, gpointer data)
{
  gthree_effect_composer_set_samples (composer, active (check) ? 4 : 0);
  gtk_widget_queue_draw (area);
}

static void
dash_changed (GtkRange *range, gpointer data)
{
  float value = gtk_range_get_value (range);
  if (GPOINTER_TO_INT (data) == 0)
    gthree_line_material_set_dash_size (material, value);
  else if (GPOINTER_TO_INT (data) == 1)
    gthree_line_material_set_gap_size (material, value);
  else
    gthree_line_material_set_dash_offset (material, value);
  gtk_widget_queue_draw (area);
}

static void
projection_toggled (GtkWidget *check, gpointer data)
{
  camera = active (check) ? GTHREE_CAMERA (orthographic) : GTHREE_CAMERA (perspective);
  gthree_pass_set_enabled (render_pass, !active (check));
  gthree_pass_set_enabled (orthographic_pass, active (check));
  g_clear_object (&orbit);
  orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), area);
  gthree_area_set_camera (GTHREE_AREA (area), camera);
  gtk_widget_queue_draw (area);
}

static void
resize_area (GthreeArea *widget, int width, int height, gpointer data)
{
  float aspect = (float) MAX (width, 1) / MAX (height, 1);
  gthree_perspective_camera_set_aspect (perspective, aspect);
  gthree_orthographic_camera_set_left (orthographic, -4 * aspect);
  gthree_orthographic_camera_set_right (orthographic, 4 * aspect);
  int scale = gtk_widget_get_scale_factor (GTK_WIDGET (widget));
  gthree_effect_composer_set_size (composer, MAX (1, width / scale), MAX (1, height / scale));
}

static gboolean
render_area (GtkGLArea *widget, GdkGLContext *context)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (widget));
  gthree_effect_composer_render (composer, renderer, 0);
  gthree_area_draw_fps (GTHREE_AREA (widget));
  return TRUE;
}

static gboolean
motion (GtkWidget *widget, double x, double y)
{
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  float nx = 2 * x / gtk_widget_get_width (area) - 1;
  float ny = 1 - 2 * y / gtk_widget_get_height (area);
  gthree_raycaster_set_from_camera (raycaster, camera, nx, ny);
  g_autoptr(GPtrArray) hits =
                gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (line), FALSE, NULL);
  g_autofree char *text =
      hits->len
          ? g_strdup_printf ("Segment %d", ((GthreeRayIntersection *) hits->pdata[0])->face_index)
          : g_strdup ("Move over the line to pick a segment");
  gtk_label_set_text (GTK_LABEL (hit_label), text);
  return FALSE;
}

#ifdef USE_GTK4
static void
motion_event (GtkEventControllerMotion *controller, double x, double y, gpointer data)
{
  motion (area, x, y);
}
#else
static gboolean
motion_event (GtkWidget *widget, GdkEventMotion *event, gpointer data)
{
  return motion (widget, event->x, event->y);
}
#endif

static void
add_check (GtkWidget *box, const char *label, gboolean value, GCallback callback)
{
  GtkWidget *check = gtk_check_button_new_with_label (label);
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), value);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), value);
#endif
  g_signal_connect (check, "toggled", callback, NULL);
  gtk_box_append (GTK_BOX (box), check);
}

static GtkWidget *
add_slider (GtkWidget *box,
            const char *label,
            float min,
            float max,
            float step,
            float value,
            GCallback callback,
            int data)
{
  gtk_box_append (GTK_BOX (box), gtk_label_new (label));
  GtkWidget *scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, min, max, step);
  gtk_range_set_value (GTK_RANGE (scale), value);
  gtk_scale_set_draw_value (GTK_SCALE (scale), TRUE);
  g_signal_connect (scale, "value-changed", callback, GINT_TO_POINTER (data));
  gtk_box_append (GTK_BOX (box), scale);
  return scale;
}

int
main (int argc, char **argv)
{
  GtkWidget *box;
  gboolean done = FALSE;
  GtkWidget *window = examples_init ("Wide lines", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1000, 700);
  scene = gthree_scene_new ();
  graphene_vec3_t background;
  gthree_color_from_srgb_hex (0x18202b, &background);
  gthree_scene_set_background_color (scene, &background);
  g_autoptr(GthreeLineGeometry) geometry = gthree_line_geometry_new ();
  float positions[240 * 3], colors[240 * 3];
  for (int i = 0; i < 240; i++)
    {
      float t = i / 239.f;
      float angle = t * G_PI * 8;
      positions[3 * i] = 2.5 * cosf (angle);
      positions[3 * i + 1] = (t - 0.5) * 5;
      positions[3 * i + 2] = 2.5 * sinf (angle);
      colors[3 * i] = t;
      colors[3 * i + 1] = 0.6;
      colors[3 * i + 2] = 1 - t;
    }
  gthree_line_geometry_set_positions (geometry, positions, G_N_ELEMENTS (positions));
  gthree_line_geometry_set_colors (geometry, colors, G_N_ELEMENTS (colors));
  material = gthree_line_material_new ();
  gthree_line_material_set_line_width (material, 8);
  gthree_line_material_set_dash_size (material, 0.3);
  gthree_line_material_set_gap_size (material, 0.2);
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), TRUE);
  gthree_material_set_alpha_to_coverage (GTHREE_MATERIAL (material), TRUE);
  line = gthree_line2_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (line));
  perspective = gthree_perspective_camera_new (50, 1, 0.1, 100);
  orthographic = gthree_orthographic_camera_new (-4, 4, 4, -4, 0.1, 100);
  camera = GTHREE_CAMERA (perspective);
  gthree_object_set_position_xyz (GTHREE_OBJECT (perspective), 0, 0, 12);
  gthree_object_set_position_xyz (GTHREE_OBJECT (orthographic), 0, 0, 12);
  composer = gthree_effect_composer_new ();
  gthree_effect_composer_set_samples (composer, 4);
  render_pass = gthree_render_pass_new (scene, camera, NULL);
  gthree_effect_composer_add_pass (composer, render_pass);
  orthographic_pass = gthree_render_pass_new (scene, GTHREE_CAMERA (orthographic), NULL);
  gthree_pass_set_enabled (orthographic_pass, FALSE);
  gthree_effect_composer_add_pass (composer, orthographic_pass);
  g_autoptr(GthreePass) output = gthree_output_pass_new ();
  gthree_effect_composer_add_pass (composer, output);
  GtkWidget *row = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
  gtk_paned_set_position (GTK_PANED (row), 750);
  gtk_widget_set_vexpand (row, TRUE);
  gtk_box_append (GTK_BOX (box), row);
  area = examples_area_new (scene, camera);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
#ifdef USE_GTK4
  gtk_paned_set_start_child (GTK_PANED (row), area);
#else
  gtk_paned_pack1 (GTK_PANED (row), area, TRUE, TRUE);
#endif
  g_signal_connect (area, "render", G_CALLBACK (render_area), NULL);
  g_signal_connect (area, "resize", G_CALLBACK (resize_area), NULL);
  GtkWidget *controls = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  gtk_widget_set_size_request (controls, 250, -1);
#ifdef USE_GTK4
  gtk_paned_set_end_child (GTK_PANED (row), controls);
  gtk_paned_set_resize_end_child (GTK_PANED (row), FALSE);
#else
  gtk_paned_pack2 (GTK_PANED (row), controls, FALSE, TRUE);
#endif
  width_scale = add_slider (controls, "Width", 1, 40, 1, 8, G_CALLBACK (width_changed), 0);
  add_check (controls, "World units", FALSE, G_CALLBACK (world_toggled));
  add_check (controls, "Dashed", FALSE, G_CALLBACK (dashed_toggled));
  add_check (controls, "Endpoint colors", TRUE, G_CALLBACK (colors_toggled));
  add_check (controls, "Alpha to coverage", TRUE, G_CALLBACK (coverage_toggled));
  add_check (controls, "4× MSAA", TRUE, G_CALLBACK (msaa_toggled));
  add_check (controls, "Orthographic camera", FALSE, G_CALLBACK (projection_toggled));
  add_slider (controls, "Dash length", 0.05, 2, 0.05, 0.3, G_CALLBACK (dash_changed), 0);
  add_slider (controls, "Gap length", 0.05, 2, 0.05, 0.2, G_CALLBACK (dash_changed), 1);
  add_slider (controls, "Dash offset", -2, 2, 0.05, 0, G_CALLBACK (dash_changed), 2);
  hit_label = gtk_label_new ("Move over the line to pick a segment");
#ifdef USE_GTK4
  gtk_label_set_wrap (GTK_LABEL (hit_label), TRUE);
#else
  gtk_label_set_line_wrap (GTK_LABEL (hit_label), TRUE);
#endif
  gtk_box_append (GTK_BOX (controls), hit_label);
#ifdef USE_GTK4
  GtkEventController *controller = gtk_event_controller_motion_new ();
  g_signal_connect (controller, "motion", G_CALLBACK (motion_event), NULL);
  gtk_widget_add_controller (area, controller);
#else
  gtk_widget_add_events (area, GDK_POINTER_MOTION_MASK);
  g_signal_connect (area, "motion-notify-event", G_CALLBACK (motion_event), NULL);
#endif
  orbit = gthree_orbit_controls_new (GTHREE_OBJECT (perspective), area);
  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  g_clear_object (&orbit);
  return 0;
}
