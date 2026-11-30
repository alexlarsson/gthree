#include <gthree/gthree.h>

static void
resized_normals (void)
{
  const float vertices[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0 };
  const int counts[] = { 3, 6, 3 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();

  for (guint i = 0; i < G_N_ELEMENTS (counts); i++)
    {
      g_autoptr(GthreeAttribute) position =
          gthree_attribute_new_from_float ("position", vertices, counts[i], 3);
      gthree_geometry_add_attribute (geometry, "position", position);
      gthree_geometry_compute_vertex_normals (geometry);
      GthreeAttribute *normal = gthree_geometry_get_normal (geometry);
      g_assert_cmpint (gthree_attribute_get_count (normal), ==, counts[i]);
      for (int j = 0; j < counts[i]; j++)
        {
          graphene_vec3_t value;
          gthree_attribute_get_vec3 (normal, j, &value);
          g_assert_true (graphene_vec3_equal (&value, graphene_vec3_z_axis ()));
        }
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/geometry/resized-normals", resized_normals);
  return g_test_run ();
}
