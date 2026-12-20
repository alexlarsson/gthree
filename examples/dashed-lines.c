#include "utils.h"
#include "orbitcontrols.h"

static GthreeLineSegments *
create_dashed_box (GthreeLineDashedMaterial *material)
{
  static const float vertices[] = { -1, -1, -1, -1, 1,  -1, -1, 1,  -1, 1,  1,  -1, 1,  1,  -1,
                                    1,  -1, -1, 1,  -1, -1, -1, -1, -1, -1, -1, 1,  -1, 1,  1,
                                    -1, 1,  1,  1,  1,  1,  1,  1,  1,  1,  -1, 1,  1,  -1, 1,
                                    -1, -1, 1,  -1, -1, -1, -1, -1, 1,  -1, 1,  -1, -1, 1,  1,
                                    1,  1,  -1, 1,  1,  1,  1,  -1, -1, 1,  -1, 1 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position = gthree_attribute_new_from_float (
      "position", vertices, G_N_ELEMENTS (vertices) / 3, 3);
  gthree_geometry_add_attribute (geometry, "position", position);
  GthreeLineSegments *box = gthree_line_segments_new (geometry, GTHREE_MATERIAL (material));
  gthree_line_compute_line_distances (GTHREE_LINE (box));
  return box;
}

static void
add_slider (GtkWidget *row,
            const char *label,
            gpointer material,
            const char *property,
            double min,
            double max)
{
  GtkWidget *scale = gtk_scale_new_with_range (GTK_ORIENTATION_HORIZONTAL, min, max, 0.01);
  gtk_widget_set_hexpand (scale, TRUE);
  gtk_box_append (GTK_BOX (row), gtk_label_new (label));
  gtk_box_append (GTK_BOX (row), scale);
  g_object_bind_property (material, property, gtk_range_get_adjustment (GTK_RANGE (scale)), "value",
                          G_BINDING_BIDIRECTIONAL | G_BINDING_SYNC_CREATE);
}

static gboolean
tick (GtkWidget *area, GdkFrameClock *clock, gpointer group)
{
  static gint64 start;
  gint64 now = gdk_frame_clock_get_frame_time (clock);
  if (!start)
    start = now;
  float angle = (now - start) * 15.0 / G_USEC_PER_SEC;
  gthree_object_set_rotation_xyz (group, angle, angle, 0);
  gtk_widget_queue_draw (area);
  return G_SOURCE_CONTINUE;
}

static void
resize (GthreeArea *area, int width, int height, GthreePerspectiveCamera *camera)
{
  gthree_perspective_camera_set_aspect (camera, (float) width / MAX (1, height));
}

static void
enable_shadows (GthreeArea *area)
{
  gthree_renderer_set_shadow_map_enabled (gthree_area_get_renderer (area), TRUE);
}

int
main (int argc, char **argv)
{
  GtkWidget *box;
  gboolean done = FALSE;
  GtkWidget *window = examples_init ("Dashed lines and matcap", &box, &done);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  graphene_vec3_t background;
  gthree_scene_set_background_color (scene, graphene_vec3_init (&background, 0.35, 0.45, 0.54));
  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (45, 1, 0.1, 50);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 1.2, 1.6, 5);

  g_autoptr(GthreeGroup) group = gthree_group_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (group));
  g_autoptr(GthreeLineDashedMaterial) dashed = gthree_line_dashed_material_new ();
  gthree_line_dashed_material_set_dash_size (dashed, 0.13);
  gthree_line_dashed_material_set_gap_size (dashed, 0.05);
  g_autoptr(GthreeLineSegments) frame = create_dashed_box (dashed);
  gthree_object_add_child (GTHREE_OBJECT (group), GTHREE_OBJECT (frame));

  static const guint8 colors[] = { 12,  20, 45, 255, 35,  68,  105, 255,
                                   140, 62, 18, 255, 255, 205, 132, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (colors, sizeof colors);
  g_autoptr(GthreeTexture) texture =
                gthree_texture_new_from_bytes (bytes, 2, 2, 8, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  g_autoptr(GthreeMeshMatcapMaterial) matcap = gthree_mesh_matcap_material_new ();
  gthree_mesh_matcap_material_set_matcap (matcap, texture);
  g_autoptr(GthreeGeometry) knot_geometry =
                gthree_geometry_new_torus_knot (0.50, 0.18, 128, 24, 2, 3);
  g_autoptr(GthreeMesh) knot = gthree_mesh_new (knot_geometry, GTHREE_MATERIAL (matcap));
  gthree_object_add_child (GTHREE_OBJECT (group), GTHREE_OBJECT (knot));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (knot), TRUE);

  g_autoptr(GthreeDirectionalLight) light = gthree_directional_light_new (white (), 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 2, 5, 3);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  g_autoptr(GthreeShadowMaterial) shadow = gthree_shadow_material_new ();
  gthree_material_set_opacity (GTHREE_MATERIAL (shadow), 0.65);
  g_autoptr(GthreeGeometry) floor_geometry = gthree_geometry_new_plane (20, 20, 1, 1);
  g_autoptr(GthreeMesh) floor = gthree_mesh_new (floor_geometry, GTHREE_MATERIAL (shadow));
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (floor), -90, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (floor), 0, -1.75, 0);
  gthree_object_set_receive_shadow (GTHREE_OBJECT (floor), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (floor));

  GtkWidget *area = examples_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize), camera);
  g_signal_connect_after (area, "realize", G_CALLBACK (enable_shadows), NULL);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  gtk_box_append (GTK_BOX (box), area);
  g_autoptr(GthreeOrbitControls) orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), area);
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_box_append (GTK_BOX (box), row);
  add_slider (row, "Dash scale", dashed, "scale", 0.25, 3);
  add_slider (row, "Shadow opacity", shadow, "opacity", 0, 1);
  gtk_widget_add_tick_callback (area, tick, group, NULL);
  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  return 0;
}
