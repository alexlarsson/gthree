#include <math.h>
#include "gthreelinesegmentsgeometry.h"
#include "gthreeattribute.h"

G_DEFINE_TYPE (GthreeLineSegmentsGeometry, gthree_line_segments_geometry, GTHREE_TYPE_GEOMETRY)

static void
gthree_line_segments_geometry_class_init (GthreeLineSegmentsGeometryClass *klass)
{
}

static void
gthree_line_segments_geometry_init (GthreeLineSegmentsGeometry *self)
{
  const float positions[] = { -1, 2, 0, 1, 2, 0, -1, 1,  0, 1, 1,  0,
                              -1, 0, 0, 1, 0, 0, -1, -1, 0, 1, -1, 0 };
  const float uv[] = { -1, 2, 1, 2, -1, 1, 1, 1, -1, -1, 1, -1, -1, -2, 1, -2 };
  const guint16 indices[] = { 0, 2, 1, 2, 3, 1, 2, 4, 3, 4, 5, 3, 4, 6, 5, 6, 7, 5 };
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", positions, 8, 3);
  g_autoptr(GthreeAttribute) texcoord = gthree_attribute_new_from_float ("uv", uv, 8, 2);
  g_autoptr(GthreeAttribute) index = gthree_attribute_new_from_uint16 ("index", indices, 18, 1);
  gthree_geometry_add_attribute (GTHREE_GEOMETRY (self), "position", position);
  gthree_geometry_add_attribute (GTHREE_GEOMETRY (self), "uv", texcoord);
  gthree_geometry_set_index (GTHREE_GEOMETRY (self), index);
  gthree_geometry_set_instance_count (GTHREE_GEOMETRY (self), 0);
}

/**
 * gthree_line_segments_geometry_new:
 *
 * Returns: (transfer full): empty wide-line segment geometry
 */
GthreeLineSegmentsGeometry *
gthree_line_segments_geometry_new (void)
{
  return g_object_new (GTHREE_TYPE_LINE_SEGMENTS_GEOMETRY, NULL);
}

static void
set_pairs (GthreeGeometry *geometry,
           const float *data,
           int count,
           int size,
           const char *start_name,
           const char *end_name)
{
  GthreeAttributeArray *array =
      gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, count, size * 2);
  if (count)
    memcpy (gthree_attribute_array_peek_float (array), data, count * size * 2 * sizeof (float));
  g_autoptr(GthreeAttribute) start = gthree_attribute_new_with_array_interleaved (
      start_name, array, FALSE, size, 0, count);
  g_autoptr(GthreeAttribute) end = gthree_attribute_new_with_array_interleaved (
      end_name, array, FALSE, size, size, count);
  gthree_attribute_set_divisor (start, 1);
  gthree_attribute_set_divisor (end, 1);
  gthree_geometry_add_attribute (geometry, start_name, start);
  gthree_geometry_add_attribute (geometry, end_name, end);
  gthree_attribute_array_unref (array);
}

void
gthree_line_segments_geometry_compute_line_distances (GthreeLineSegmentsGeometry *self)
{
  GthreeGeometry *geometry = GTHREE_GEOMETRY (self);
  GthreeAttribute *start = gthree_geometry_get_attribute (geometry, "instanceStart");
  GthreeAttribute *end = gthree_geometry_get_attribute (geometry, "instanceEnd");
  int count = start ? gthree_attribute_get_count (start) : 0;
  g_autofree float *distances = g_new (float, count * 2);
  float distance = 0;
  for (int i = 0; i < count; i++)
    {
      graphene_point3d_t a, b;
      gthree_attribute_get_point3d (start, i, &a);
      gthree_attribute_get_point3d (end, i, &b);
      distances[2 * i] = distance;
      distance += graphene_point3d_distance (&a, &b, NULL);
      distances[2 * i + 1] = distance;
    }
  set_pairs (geometry, distances, count, 1, "instanceDistanceStart", "instanceDistanceEnd");
}

/**
 * gthree_line_segments_geometry_set_positions:
 * @self: wide-line segment geometry
 * @positions: (array length=n_floats): copied XYZ endpoint pairs
 * @n_floats: number of floats, a multiple of six
 *
 * Updates bounds and cumulative dash distances. Empty arrays clear the lines.
 */
void
gthree_line_segments_geometry_set_positions (GthreeLineSegmentsGeometry *self,
                                             const float *positions,
                                             int n_floats)
{
  g_return_if_fail (n_floats >= 0 && n_floats % 6 == 0);
  g_return_if_fail (positions || n_floats == 0);
  GthreeGeometry *geometry = GTHREE_GEOMETRY (self);
  int count = n_floats / 6;
  set_pairs (geometry, positions, count, 3, "instanceStart", "instanceEnd");
  gthree_geometry_set_instance_count (geometry, count);
  GthreeAttribute *colors = gthree_geometry_get_attribute (geometry, "instanceColorStart");
  if (colors && gthree_attribute_get_count (colors) != count)
    {
      gthree_geometry_remove_attribute (geometry, "instanceColorStart");
      gthree_geometry_remove_attribute (geometry, "instanceColorEnd");
    }
  graphene_box_t box;
  graphene_point3d_t origin = { 0, 0, 0 };
  if (n_floats)
    graphene_box_init_from_points (&box, n_floats / 3, (const graphene_point3d_t *) positions);
  else
    graphene_box_init (&box, &origin, &origin);
  graphene_point3d_t center;
  graphene_box_get_center (&box, &center);
  float radius = 0;
  for (int i = 0; i < n_floats; i += 3)
    {
      graphene_point3d_t point = { positions[i], positions[i + 1], positions[i + 2] };
      radius = MAX (radius, graphene_point3d_distance (&center, &point, NULL));
    }
  graphene_sphere_t sphere;
  graphene_sphere_init (&sphere, &center, radius);
  gthree_geometry_set_bounding_box (geometry, &box);
  gthree_geometry_set_bounding_sphere (geometry, &sphere);
  gthree_line_segments_geometry_compute_line_distances (self);
}

/**
 * gthree_line_segments_geometry_set_colors:
 * @self: wide-line segment geometry
 * @colors: (array length=n_floats): copied linear RGB endpoint pairs
 * @n_floats: six floats per segment
 */
void
gthree_line_segments_geometry_set_colors (GthreeLineSegmentsGeometry *self,
                                          const float *colors,
                                          int n_floats)
{
  g_return_if_fail (n_floats >= 0 && n_floats % 6 == 0);
  g_return_if_fail (colors || n_floats == 0);
  g_return_if_fail (n_floats / 6 == gthree_geometry_get_instance_count (GTHREE_GEOMETRY (self)));
  set_pairs (GTHREE_GEOMETRY (self), colors, n_floats / 6, 3, "instanceColorStart",
             "instanceColorEnd");
}
