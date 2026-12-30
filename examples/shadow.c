#include <math.h>
#include <stdlib.h>
#include <gtk/gtk.h>

#include <gthree/gthree.h>
#include "utils.h"
#include "orbitcontrols.h"

static GthreeScene *scene;
static GthreePerspectiveCamera *camera;
static GthreeAmbientLight *ambient_light;
static GthreeDirectionalLight *directional_light;
static GthreeSpotLight *spot_light;
static GthreePointLight *point_light;
static GthreeMesh *ball;
static GthreeMesh *cube;
static GthreeOrbitControls *orbit;

static void
init_scene (void)
{
  GthreeGeometry *floor_geometry, *ball_geometry, *cube_geometry;
  GthreeMeshPhongMaterial *ball_material, *cube_material, *floor_material;
  GthreeMeshBasicMaterial *particle_material;
  GthreeGeometry *particle_geometry;
  GthreeMesh *floor, *dir_particle, *spot_particle, *point_particle;
  GthreeLightShadow *shadow;
  GthreeCamera *shadow_camera;

  particle_geometry = gthree_geometry_new_sphere (4, 8, 8);

  scene = gthree_scene_new ();

  camera = gthree_perspective_camera_new (45, 1, 1, 5000);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (camera));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 200, 1000);

  ball_material = gthree_mesh_phong_material_new ();
  gthree_mesh_phong_material_set_color (ball_material, white ());

  ball_geometry = gthree_geometry_new_sphere (100, 32, 16);
  ball = gthree_mesh_new (ball_geometry, GTHREE_MATERIAL (ball_material));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (ball), TRUE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (ball), 100, 90, 20);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ball));

  cube_material = gthree_mesh_phong_material_new ();
  gthree_mesh_phong_material_set_color (cube_material, light_grey ());

  cube_geometry = gthree_geometry_new_box (150, 150, 150, 1, 1, 1);
  cube = gthree_mesh_new (cube_geometry, GTHREE_MATERIAL (cube_material));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (cube), TRUE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (cube), -200, 50, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (cube));

  floor_geometry = gthree_geometry_new_box (1000, 10, 1000, 40, 1, 40);
  floor_material = gthree_mesh_phong_material_new ();
  gthree_mesh_phong_material_set_color (floor_material, white ());

  floor = gthree_mesh_new (floor_geometry, GTHREE_MATERIAL (floor_material));
  gthree_object_set_receive_shadow (GTHREE_OBJECT (floor), TRUE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -75, 0);

  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (floor));

  ambient_light = gthree_ambient_light_new (dark_grey ());
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient_light));
  gthree_light_set_intensity (GTHREE_LIGHT (ambient_light), G_PI);

  /* Directional light */

  directional_light = gthree_directional_light_new (green (), 0.6);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (directional_light), TRUE);
  gthree_object_set_position_xyz (GTHREE_OBJECT (directional_light), 0, 200, 200);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (directional_light));

  shadow = gthree_light_get_shadow (GTHREE_LIGHT (directional_light));
  gthree_light_shadow_set_bias (shadow, -0.0003);
  gthree_light_shadow_set_normal_bias (shadow, 1.5);
  shadow_camera = gthree_light_shadow_get_camera (shadow);

  gthree_orthographic_camera_set_left (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_camera), -500);
  gthree_orthographic_camera_set_right (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_camera), 500);
  gthree_orthographic_camera_set_top (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_camera), 500);
  gthree_orthographic_camera_set_bottom (GTHREE_ORTHOGRAPHIC_CAMERA (shadow_camera), -500);
  gthree_camera_set_far (shadow_camera, 1000);

  particle_material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (particle_material, green ());
  dir_particle = gthree_mesh_new (particle_geometry, GTHREE_MATERIAL (particle_material));
  gthree_object_add_child (GTHREE_OBJECT (directional_light), GTHREE_OBJECT (dir_particle));

  /* Spot light */

  spot_light = gthree_spot_light_new (blue (), 80000, 0, G_PI / 3, 0.2);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (spot_light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (spot_light));
  shadow = gthree_light_get_shadow (GTHREE_LIGHT (spot_light));
  gthree_light_shadow_set_bias (shadow, -0.00015);

  particle_material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (particle_material, blue ());
  spot_particle = gthree_mesh_new (particle_geometry, GTHREE_MATERIAL (particle_material));
  gthree_object_add_child (GTHREE_OBJECT (spot_light), GTHREE_OBJECT (spot_particle));

  /* Point light */

  point_light = gthree_point_light_new (red (), 0.5 * G_PI * 10000, 0);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (point_light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (point_light));

  particle_material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (particle_material, red ());
  point_particle = gthree_mesh_new (particle_geometry, GTHREE_MATERIAL (particle_material));
  gthree_object_add_child (GTHREE_OBJECT (point_light), GTHREE_OBJECT (point_particle));

  shadow = gthree_light_get_shadow (GTHREE_LIGHT (point_light));
  shadow_camera = gthree_light_shadow_get_camera (shadow);

  gthree_camera_set_far (shadow_camera, 1000);
}

typedef enum {
  MAP_WIDTH,
  MAP_HEIGHT,
  INTENSITY,
  BIAS,
  NORMAL_BIAS,
  RADIUS,
  BLUR_SAMPLES,
  SPOT_FOCUS,
  SPOT_ASPECT,
  N_SETTINGS
} ShadowSetting;

typedef struct {
  GtkWidget *area;
  GtkWidget *mode;
  GtkWidget *light;
  GtkWidget *casts_shadow;
  GtkWidget *animate;
  GtkWidget *auto_update;
  GtkWidget *update;
  GtkWidget *mode_note;
  GtkSpinButton *settings[N_SETTINGS];
  gboolean syncing;
  gint64 last_frame;
  double animation_time;
} ShadowControls;

static const GthreeShadowMapType modes[] = {
  GTHREE_SHADOW_MAP_TYPE_BASIC,
  GTHREE_SHADOW_MAP_TYPE_PCF,
  GTHREE_SHADOW_MAP_TYPE_VSM,
};

static guint
selected_item (GtkWidget *selector)
{
#ifdef USE_GTK4
  return gtk_drop_down_get_selected (GTK_DROP_DOWN (selector));
#else
  return gtk_combo_box_get_active (GTK_COMBO_BOX (selector));
#endif
}

static GtkWidget *
new_selector (const char *const *labels,
              guint selected,
              GCallback callback,
              ShadowControls *controls)
{
#ifdef USE_GTK4
  GtkWidget *selector = gtk_drop_down_new_from_strings (labels);
  gtk_drop_down_set_selected (GTK_DROP_DOWN (selector), selected);
  g_signal_connect_swapped (selector, "notify::selected", callback, controls);
#else
  GtkWidget *selector = gtk_combo_box_text_new ();
  for (int i = 0; labels[i] != NULL; i++)
    gtk_combo_box_text_append_text (GTK_COMBO_BOX_TEXT (selector), labels[i]);
  gtk_combo_box_set_active (GTK_COMBO_BOX (selector), selected);
  g_signal_connect_swapped (selector, "changed", callback, controls);
#endif
  return selector;
}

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
set_check_active (GtkWidget *check, gboolean active)
{
#ifdef USE_GTK4
  gtk_check_button_set_active (GTK_CHECK_BUTTON (check), active);
#else
  gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (check), active);
#endif
}

static GthreeLight *
selected_light (ShadowControls *controls)
{
  GthreeLight *lights[] = {
    GTHREE_LIGHT (directional_light),
    GTHREE_LIGHT (spot_light),
    GTHREE_LIGHT (point_light),
  };
  return lights[selected_item (controls->light)];
}

static GthreeShadowMapType
selected_mode (ShadowControls *controls)
{
  return modes[selected_item (controls->mode)];
}

static void
update_sensitivity (ShadowControls *controls)
{
  GthreeLight *light = selected_light (controls);
  GthreeShadowMapType mode = selected_mode (controls);
  gboolean point = GTHREE_IS_POINT_LIGHT (light);
  gboolean spot = GTHREE_IS_SPOT_LIGHT (light);
  gboolean vsm = mode == GTHREE_SHADOW_MAP_TYPE_VSM;
  gboolean supported = !point || !vsm;

  gtk_widget_set_visible (controls->mode_note, vsm);
  gtk_widget_set_sensitive (controls->casts_shadow, supported);
  gtk_widget_set_sensitive (controls->auto_update, supported);
  gtk_widget_set_sensitive (controls->update, supported);
  for (int i = 0; i < N_SETTINGS; i++)
    gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[i]), supported);
  gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[MAP_HEIGHT]), !point);
  gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[RADIUS]),
                            supported && mode != GTHREE_SHADOW_MAP_TYPE_BASIC);
  gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[BLUR_SAMPLES]), supported && vsm);
  gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[SPOT_FOCUS]), spot);
  gtk_widget_set_sensitive (GTK_WIDGET (controls->settings[SPOT_ASPECT]), spot);
}

static void
sync_light_controls (ShadowControls *controls)
{
  GthreeLight *light = selected_light (controls);
  GthreeLightShadow *shadow = gthree_light_get_shadow (light);
  double values[N_SETTINGS] = {
    [MAP_WIDTH] = gthree_light_shadow_get_map_width (shadow),
    [MAP_HEIGHT] = gthree_light_shadow_get_map_height (shadow),
    [INTENSITY] = gthree_light_shadow_get_intensity (shadow),
    [BIAS] = gthree_light_shadow_get_bias (shadow),
    [NORMAL_BIAS] = gthree_light_shadow_get_normal_bias (shadow),
    [RADIUS] = gthree_light_shadow_get_radius (shadow),
    [BLUR_SAMPLES] = gthree_light_shadow_get_blur_samples (shadow),
    [SPOT_FOCUS] = 1,
    [SPOT_ASPECT] = 1,
  };
  if (GTHREE_IS_SPOT_LIGHT_SHADOW (shadow))
    {
      values[SPOT_FOCUS] = gthree_spot_light_shadow_get_focus (GTHREE_SPOT_LIGHT_SHADOW (shadow));
      values[SPOT_ASPECT] = gthree_spot_light_shadow_get_aspect (GTHREE_SPOT_LIGHT_SHADOW (shadow));
    }

  controls->syncing = TRUE;
  set_check_active (controls->casts_shadow, gthree_object_get_cast_shadow (GTHREE_OBJECT (light)));
  set_check_active (controls->auto_update, gthree_light_shadow_get_auto_update (shadow));
  for (int i = 0; i < N_SETTINGS; i++)
    gtk_spin_button_set_value (controls->settings[i], values[i]);
  controls->syncing = FALSE;
  update_sensitivity (controls);
}

static void
mode_changed (ShadowControls *controls)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (controls->area));
  if (renderer)
    gthree_renderer_set_shadow_map_type (renderer, selected_mode (controls));
  update_sensitivity (controls);
  gtk_widget_queue_draw (controls->area);
}

static void
setting_changed (GtkSpinButton *spin, ShadowControls *controls)
{
  if (controls->syncing)
    return;

  GthreeLight *light = selected_light (controls);
  GthreeLightShadow *shadow = gthree_light_get_shadow (light);
  ShadowSetting setting = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (spin), "shadow-setting"));
  double value = gtk_spin_button_get_value (spin);

  switch (setting)
    {
    case MAP_WIDTH:
      gthree_light_shadow_set_map_size (shadow, value,
                                        GTHREE_IS_POINT_LIGHT (light)
                                            ? (int) value
                                            : gthree_light_shadow_get_map_height (shadow));
      if (GTHREE_IS_POINT_LIGHT (light))
        sync_light_controls (controls);
      break;
    case MAP_HEIGHT:
      gthree_light_shadow_set_map_size (shadow, gthree_light_shadow_get_map_width (shadow), value);
      break;
    case INTENSITY:
      gthree_light_shadow_set_intensity (shadow, value);
      break;
    case BIAS:
      gthree_light_shadow_set_bias (shadow, value);
      break;
    case NORMAL_BIAS:
      gthree_light_shadow_set_normal_bias (shadow, value);
      break;
    case RADIUS:
      gthree_light_shadow_set_radius (shadow, value);
      break;
    case BLUR_SAMPLES:
      gthree_light_shadow_set_blur_samples (shadow, value);
      break;
    case SPOT_FOCUS:
      gthree_spot_light_shadow_set_focus (GTHREE_SPOT_LIGHT_SHADOW (shadow), value);
      break;
    case SPOT_ASPECT:
      gthree_spot_light_shadow_set_aspect (GTHREE_SPOT_LIGHT_SHADOW (shadow), value);
      break;
    case N_SETTINGS:
      g_assert_not_reached ();
    }

  gtk_widget_queue_draw (controls->area);
}

static void
casts_shadow_toggled (GtkWidget *check, ShadowControls *controls)
{
  if (controls->syncing)
    return;

  gthree_object_set_cast_shadow (GTHREE_OBJECT (selected_light (controls)), check_active (check));
  gtk_widget_queue_draw (controls->area);
}

static void
auto_update_toggled (GtkWidget *check, ShadowControls *controls)
{
  if (controls->syncing)
    return;

  gthree_light_shadow_set_auto_update (gthree_light_get_shadow (selected_light (controls)),
                                       check_active (check));
  gtk_widget_queue_draw (controls->area);
}

static void
update_shadow (GtkWidget *button, ShadowControls *controls)
{
  gthree_light_shadow_set_needs_update (gthree_light_get_shadow (selected_light (controls)), TRUE);
  gtk_widget_queue_draw (controls->area);
}

static void
attach_control (GtkGrid *grid, int row, const char *name, GtkWidget *control)
{
  GtkWidget *label = gtk_label_new (name);
  gtk_widget_set_halign (label, GTK_ALIGN_START);
  gtk_widget_set_hexpand (control, TRUE);
  gtk_grid_attach (grid, label, 0, row, 1, 1);
  gtk_grid_attach (grid, control, 1, row, 1, 1);
}

static GtkWidget *
new_shadow_panel (ShadowControls *controls)
{
  static const char *const mode_labels[] = { "Basic", "PCF", "VSM", NULL };
  static const char *const light_labels[] = { "Directional", "Spot", "Point", NULL };
  static const struct {
    const char *label;
    double min, max, step;
    guint digits;
  } ranges[] = {
    [MAP_WIDTH] = { "Map width", 64, 2048, 64, 0 },
    [MAP_HEIGHT] = { "Map height", 64, 2048, 64, 0 },
    [INTENSITY] = { "Intensity", 0, 1, 0.05, 2 },
    [BIAS] = { "Bias", -0.02, 0.02, 0.0001, 4 },
    [NORMAL_BIAS] = { "Normal bias", 0, 20, 0.1, 1 },
    [RADIUS] = { "Radius", 0, 16, 0.5, 1 },
    [BLUR_SAMPLES] = { "Blur samples", 1, 32, 1, 0 },
    [SPOT_FOCUS] = { "Spot focus", 0.05, 1, 0.05, 2 },
    [SPOT_ASPECT] = { "Spot aspect", 0.25, 4, 0.05, 2 },
  };

  GtkWidget *panel = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_size_request (panel, 246, -1);
  gtk_widget_set_hexpand (panel, FALSE);

  GtkWidget *grid = gtk_grid_new ();
  gtk_grid_set_row_spacing (GTK_GRID (grid), 6);
  gtk_grid_set_column_spacing (GTK_GRID (grid), 10);
  gtk_box_append (GTK_BOX (panel), grid);
  controls->mode = new_selector (mode_labels, 1, G_CALLBACK (mode_changed), controls);
  controls->light = new_selector (light_labels, 0, G_CALLBACK (sync_light_controls), controls);
  attach_control (GTK_GRID (grid), 0, "Shadow map", controls->mode);
  attach_control (GTK_GRID (grid), 1, "Edit light", controls->light);

  for (int i = 0; i < N_SETTINGS; i++)
    {
      GtkWidget *spin =
          gtk_spin_button_new_with_range (ranges[i].min, ranges[i].max, ranges[i].step);
      controls->settings[i] = GTK_SPIN_BUTTON (spin);
      gtk_spin_button_set_digits (controls->settings[i], ranges[i].digits);
      g_object_set_data (G_OBJECT (spin), "shadow-setting", GINT_TO_POINTER (i));
      g_signal_connect (spin, "value-changed", G_CALLBACK (setting_changed), controls);
      attach_control (GTK_GRID (grid), i + 2, ranges[i].label, spin);
    }

  controls->casts_shadow = gtk_check_button_new_with_label ("Cast shadows");
  controls->auto_update = gtk_check_button_new_with_label ("Automatic updates");
  controls->update = gtk_button_new_with_label ("Update shadow");
  controls->animate = gtk_check_button_new_with_label ("Animate scene");
  set_check_active (controls->animate, TRUE);
  gtk_box_append (GTK_BOX (panel), controls->casts_shadow);
  gtk_box_append (GTK_BOX (panel), controls->auto_update);
  gtk_box_append (GTK_BOX (panel), controls->update);
  gtk_box_append (GTK_BOX (panel), controls->animate);
  g_signal_connect (controls->casts_shadow, "toggled", G_CALLBACK (casts_shadow_toggled), controls);
  g_signal_connect (controls->auto_update, "toggled", G_CALLBACK (auto_update_toggled), controls);
  g_signal_connect (controls->update, "clicked", G_CALLBACK (update_shadow), controls);

  controls->mode_note = gtk_label_new ("VSM shadows use directional and spot lights.");
  g_object_set (controls->mode_note, "wrap", TRUE, NULL);
  gtk_label_set_xalign (GTK_LABEL (controls->mode_note), 0);
  gtk_label_set_max_width_chars (GTK_LABEL (controls->mode_note), 28);
#ifndef USE_GTK4
  gtk_widget_set_no_show_all (controls->mode_note, TRUE);
#endif
  gtk_box_append (GTK_BOX (panel), controls->mode_note);
  sync_light_controls (controls);
  return panel;
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *frame_clock, gpointer user_data)
{
  ShadowControls *controls = user_data;
  if (!check_active (controls->animate))
    {
      controls->last_frame = 0;
      return G_SOURCE_CONTINUE;
    }

  gint64 now = gdk_frame_clock_get_frame_time (frame_clock);
  if (controls->last_frame)
    controls->animation_time += (now - controls->last_frame) / 4000000.0;
  controls->last_frame = now;
  float angle = controls->animation_time;

  gthree_object_set_rotation_xyz (GTHREE_OBJECT (cube), angle * 300, angle * 123, 0);

  gthree_object_set_position_xyz (GTHREE_OBJECT (spot_light), cos (angle * 10) * 150, 200,
                                  cos (angle * 7) * 150);

  gthree_object_set_position_xyz (GTHREE_OBJECT (point_light), 0, 150, cos (angle * 10) * 150);

  gtk_widget_queue_draw (widget);

  return G_SOURCE_CONTINUE;
}

static void
resize_area (GthreeArea *area, gint width, gint height)
{
  gthree_perspective_camera_set_aspect (camera, (float) MAX (width, 1) / MAX (height, 1));
}

static void
realize_area (GthreeArea *area, ShadowControls *controls)
{
  GthreeRenderer *renderer = gthree_area_get_renderer (area);

  if (renderer)
    {
      gthree_renderer_set_shadow_map_enabled (renderer, TRUE);
      gthree_renderer_set_shadow_map_type (renderer, selected_mode (controls));
    }
}

int
main (int argc, char *argv[])
{
  GtkWidget *window, *box, *area;
  gboolean done = FALSE;

  window = examples_init ("Shadows", &box, &done);
  gtk_window_set_default_size (GTK_WINDOW (window), 1080, 720);

  init_scene ();
  area = examples_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize_area), NULL);
  ShadowControls controls = { .area = area };
  g_signal_connect_after (area, "realize", G_CALLBACK (realize_area), &controls);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  gtk_widget_set_vexpand (row, TRUE);
  gtk_box_append (GTK_BOX (box), row);
  gtk_box_append (GTK_BOX (row), area);
  gtk_box_append (GTK_BOX (row), new_shadow_panel (&controls));

  orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), GTK_WIDGET (area));

  gtk_widget_add_tick_callback (GTK_WIDGET (area), tick, &controls, NULL);

  gtk_window_present (GTK_WINDOW (window));

  while (!done)
    g_main_context_iteration (NULL, TRUE);

  return EXIT_SUCCESS;
}
