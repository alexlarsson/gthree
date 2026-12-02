#include "gthreeline2.h"

G_DEFINE_TYPE (GthreeLine2, gthree_line2, GTHREE_TYPE_LINE_SEGMENTS2)

static void
gthree_line2_class_init (GthreeLine2Class *klass)
{
}

static void
gthree_line2_init (GthreeLine2 *self)
{
}

/**
 * gthree_line2_new:
 * @geometry: wide polyline geometry
 * @material: wide-line material
 *
 * Returns: (transfer full): a wide polyline with round caps and joins
 */
GthreeLine2 *
gthree_line2_new (GthreeLineGeometry *geometry, GthreeLineMaterial *material)
{
  GthreeLine2 *line = g_object_new (GTHREE_TYPE_LINE2, "geometry", geometry, NULL);
  gthree_mesh_set_material (GTHREE_MESH (line), 0, GTHREE_MATERIAL (material));
  return line;
}
