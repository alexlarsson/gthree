#include "utils.h"
#include "orbitcontrols.h"

static void
resize (GthreeArea *area, int width, int height, GthreePerspectiveCamera *camera)
{
  gthree_perspective_camera_set_aspect (camera, (float) width / MAX (1, height));
}

int
main (int argc, char **argv)
{
  GtkWidget *box;
  gboolean done = FALSE;
  GtkWidget *window = examples_init ("Level of detail", &box, &done);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (45, 1, 0.1, 100);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 1, 4, 14);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (material), TRUE);

  const float distances[] = { 0, 9, 15, 22 };
  g_autoptr(GPtrArray) geometries = g_ptr_array_new_with_free_func (g_object_unref);
  for (int detail = 3; detail >= 0; detail--)
    g_ptr_array_add (geometries, gthree_geometry_new_icosahedron (1, detail));

  for (int z = -3; z <= 3; z++)
    for (int x = -3; x <= 3; x++)
      {
        g_autoptr(GthreeLOD) lod = gthree_lod_new ();
        for (guint i = 0; i < geometries->len; i++)
          {
            g_autoptr(GthreeMesh) mesh = gthree_mesh_new (g_ptr_array_index (geometries, i),
                                                          GTHREE_MATERIAL (material));
            gthree_lod_add_level (lod, GTHREE_OBJECT (mesh), distances[i], 0.05);
          }
        gthree_object_set_position_xyz (GTHREE_OBJECT (lod), x * 3, 0, z * 3);
        gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (lod));
      }

  GtkWidget *area = examples_area_new (scene, GTHREE_CAMERA (camera));
  g_signal_connect (area, "resize", G_CALLBACK (resize), camera);
  gtk_widget_set_hexpand (area, TRUE);
  gtk_widget_set_vexpand (area, TRUE);
  gtk_box_append (GTK_BOX (box), area);
  g_autoptr(GthreeOrbitControls) orbit = gthree_orbit_controls_new (GTHREE_OBJECT (camera), area);
  gthree_orbit_controls_set_min_distance (orbit, 2);
  gthree_orbit_controls_set_max_distance (orbit, 60);
  gtk_window_present (GTK_WINDOW (window));
  while (!done)
    g_main_context_iteration (NULL, TRUE);
  return 0;
}
