#include "gthreelinegeometry.h"

G_DEFINE_TYPE (GthreeLineGeometry, gthree_line_geometry, GTHREE_TYPE_LINE_SEGMENTS_GEOMETRY)

static void
gthree_line_geometry_class_init (GthreeLineGeometryClass *klass)
{
}

static void
gthree_line_geometry_init (GthreeLineGeometry *self)
{
}

/**
 * gthree_line_geometry_new:
 *
 * Returns: (transfer full): empty wide polyline geometry
 */
GthreeLineGeometry *
gthree_line_geometry_new (void)
{
  return g_object_new (GTHREE_TYPE_LINE_GEOMETRY, NULL);
}

static float *
points_to_pairs (const float *points, int n_floats)
{
  int count = MAX (0, n_floats / 3 - 1);
  float *pairs = g_new (float, count * 6);
  for (int i = 0; i < count; i++)
    memcpy (pairs + i * 6, points + i * 3, sizeof (float) * 6);
  return pairs;
}

/**
 * gthree_line_geometry_set_positions:
 * @self: polyline geometry
 * @positions: (array length=n_floats): copied XYZ vertices in line order
 * @n_floats: number of floats, a multiple of three
 */
void
gthree_line_geometry_set_positions (GthreeLineGeometry *self, const float *positions, int n_floats)
{
  g_return_if_fail (n_floats >= 0 && n_floats % 3 == 0);
  g_return_if_fail (positions || n_floats == 0);
  g_autofree float *pairs = points_to_pairs (positions, n_floats);
  gthree_line_segments_geometry_set_positions (GTHREE_LINE_SEGMENTS_GEOMETRY (self), pairs,
                                               MAX (0, n_floats / 3 - 1) * 6);
}

/**
 * gthree_line_geometry_set_colors:
 * @self: polyline geometry
 * @colors: (array length=n_floats): copied linear RGB colors in vertex order
 * @n_floats: number of floats, three per vertex
 */
void
gthree_line_geometry_set_colors (GthreeLineGeometry *self, const float *colors, int n_floats)
{
  g_return_if_fail (n_floats >= 0 && n_floats % 3 == 0);
  g_return_if_fail (colors || n_floats == 0);
  g_autofree float *pairs = points_to_pairs (colors, n_floats);
  gthree_line_segments_geometry_set_colors (GTHREE_LINE_SEGMENTS_GEOMETRY (self), pairs,
                                            MAX (0, n_floats / 3 - 1) * 6);
}
