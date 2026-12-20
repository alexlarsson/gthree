#include <stdlib.h>
#include <gtk/gtk.h>

#include <gthree/gthree.h>
#include "utils.h"

GthreeScene *scene, *scene_cube;
GthreeMesh *obj1, *obj2, *obj3;
static GthreePerspectiveCamera *camera;

GthreeScene *
init_scene (void)
{
  GthreeGeometry *geometry;
  GthreeMeshLambertMaterial *material, *material2;
  GthreeCubeTexture *reflectionCube, *refractionCube;
  GthreeAmbientLight *ambient_light;
  GthreePointLight *point_light;

  reflectionCube = examples_load_cube_texture ("cube/SwedishRoyalCastle", NULL);
  gthree_texture_set_encoding (GTHREE_TEXTURE (reflectionCube), GTHREE_ENCODING_FORMAT_SRGB);

  refractionCube = examples_load_cube_texture ("cube/SwedishRoyalCastle", NULL);
  gthree_texture_set_encoding (GTHREE_TEXTURE (refractionCube), GTHREE_ENCODING_FORMAT_SRGB);
  gthree_texture_set_mapping (GTHREE_TEXTURE (refractionCube), GTHREE_MAPPING_CUBE_REFRACTION);

  material = gthree_mesh_lambert_material_new ();
  gthree_mesh_lambert_material_set_color (material, white ());
  gthree_mesh_lambert_material_set_env_map (material, GTHREE_TEXTURE (reflectionCube));

  material2 = gthree_mesh_lambert_material_new ();
  gthree_mesh_lambert_material_set_color (material2, yellow ());
  gthree_mesh_lambert_material_set_refraction_ratio (material2, 0.99);
  gthree_mesh_lambert_material_set_env_map (material2, GTHREE_TEXTURE (refractionCube));

  scene = gthree_scene_new ();
  gthree_scene_set_background_texture (scene, GTHREE_TEXTURE (reflectionCube));

  geometry = gthree_geometry_new_sphere (40, 32, 16);
  obj1 = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (obj1), -80, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (obj1));

  geometry = gthree_geometry_new_sphere (40, 32, 16);
  obj2 = gthree_mesh_new (geometry, GTHREE_MATERIAL (material2));
  gthree_object_set_position_xyz (GTHREE_OBJECT (obj2), 0, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (obj2));

  geometry = gthree_geometry_new_box (70, 70, 70, 1, 1, 1);
  obj3 = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (obj3), 80, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (obj3));

  ambient_light = gthree_ambient_light_new (white ());
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient_light));
  gthree_light_set_intensity (GTHREE_LIGHT (ambient_light), G_PI);

  point_light = gthree_point_light_new (white (), 1 * G_PI, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (point_light));

  gthree_object_set_position_xyz (GTHREE_OBJECT (point_light), 1000, 800, 400);

  return scene;
}

static int cursor_x, cursor_y;

static void
motion_cb (GtkEventControllerMotion *controller, gdouble x, gdouble y, gpointer user_data)
{
  cursor_x = x;
  cursor_y = y;
}

static gboolean
tick (GtkWidget *widget, GdkFrameClock *frame_clock, gpointer user_data)
{
  static gint64 first_frame_time = 0;
  gint64 frame_time;
  float relative_time, camera_angle, camera_height;

  frame_time = gdk_frame_clock_get_frame_time (frame_clock);
  if (first_frame_time == 0)
    first_frame_time = frame_time;

  /* This converts to a (float) count of ideal 60hz frames, just so we
     can use some nice numbers when defining animation speed below */
  relative_time = (frame_time - first_frame_time) * 60 / (float) G_USEC_PER_SEC;

  /* Control camera with mouse */
  camera_angle = (cursor_x) * 2.0 * G_PI / gtk_widget_get_width (widget) - G_PI / 2.0;
  camera_height = (((float) cursor_y / gtk_widget_get_height (widget)) - 0.5) * 500;

  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), cos (camera_angle) * 500, camera_height,
                                  sin (camera_angle) * 500);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 0, 0);

  gthree_object_set_rotation_xyz (GTHREE_OBJECT (obj3), 0.5 * relative_time, 0.2 * relative_time,
                                  0.0 * relative_time);

  gtk_widget_queue_draw (widget);

  return G_SOURCE_CONTINUE;
}

static void
resize_area (GthreeArea *area, gint width, gint height, GthreePerspectiveCamera *camera)
{
  gthree_perspective_camera_set_aspect (camera, (float) width / (float) (height));
}

static void
rotation_changed (GtkRange *range, gpointer data)
{
  float angle = gtk_range_get_value (range);
  if (GPOINTER_TO_INT (data))
    gthree_scene_set_background_rotation_xyz (scene, 0, angle, 0);
  else
    {
      gthree_mesh_material_set_env_map_rotation_xyz (
          GTHREE_MESH_MATERIAL (gthree_mesh_get_material (obj1, 0)), 0, angle, 0);
      gthree_mesh_material_set_env_map_rotation_xyz (
          GTHREE_MESH_MATERIAL (gthree_mesh_get_material (obj2, 0)), 0, angle, 0);
    }
}

static void
add_rotation_slider (GtkWidget *box, const char *label, gboolean background)
{
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_box_append (GTK_BOX (row), gtk_label_new (label));
  GtkWidget *scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, -180, 180, 1);
  gtk_scale_set_draw_value (GTK_SCALE (scale), TRUE);
  gtk_scale_set_digits (GTK_SCALE (scale), 0);
  gtk_range_set_value (GTK_RANGE (scale), 0);
  gtk_widget_set_hexpand (scale, TRUE);
  g_signal_connect (scale, "value-changed", G_CALLBACK (rotation_changed),
                    GINT_TO_POINTER (background));
  gtk_box_append (GTK_BOX (row), scale);
  gtk_box_append (GTK_BOX (box), row);
}

int
main (int argc, char *argv[])
{
  GtkWidget *window, *box, *area;
  GthreeScene *scene;
  GtkEventController *motion;
  gboolean done = FALSE;

  window = examples_init ("Environment map", &box, &done);

  scene = init_scene ();
  camera = gthree_perspective_camera_new (30, 1, 1, 5000);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (camera));

  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 500);

  area = examples_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize_area), camera);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  gtk_box_append (GTK_BOX (box), area);

  motion = motion_controller_for (GTK_WIDGET (area));
  g_signal_connect (motion, "motion", (GCallback) motion_cb, NULL);

  gtk_widget_add_tick_callback (GTK_WIDGET (area), tick, area, NULL);

  add_rotation_slider (box, "Material yaw (degrees)", FALSE);
  add_rotation_slider (box, "Background yaw (degrees)", TRUE);
  gtk_window_present (GTK_WINDOW (window));

  while (!done)
    g_main_context_iteration (NULL, TRUE);

  return EXIT_SUCCESS;
}
