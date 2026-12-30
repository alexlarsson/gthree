#include <math.h>

#include "gthreeprimitives.h"
#include "gthreeattribute.h"
#include "gthreesweepprivate.h"

static gboolean
same_point (const graphene_point3d_t *a, const graphene_point3d_t *b)
{
  return a->x == b->x && a->y == b->y && a->z == b->z;
}

static void
rotate_vector (graphene_vec3_t *vector, const graphene_vec3_t *axis, float angle)
{
  graphene_vec3_t cross, axial;
  graphene_vec3_cross (axis, vector, &cross);
  float c = cosf (angle);
  graphene_vec3_scale (axis, graphene_vec3_dot (axis, vector) * (1 - c), &axial);
  graphene_vec3_scale (&cross, sinf (angle), &cross);
  graphene_vec3_scale (vector, c, vector);
  graphene_vec3_add (vector, &cross, vector);
  graphene_vec3_add (vector, &axial, vector);
}

GArray *
gthree_sweep_frames_new (const graphene_point3d_t *points, int n_points, gboolean closed)
{
  g_return_val_if_fail (points != NULL && n_points >= 2 && n_points < G_MAXINT, NULL);

  g_autoptr(GArray) samples =
                g_array_sized_new (FALSE, FALSE, sizeof (graphene_point3d_t), n_points);
  for (int i = 0; i < n_points; i++)
    {
      g_return_val_if_fail (
          isfinite (points[i].x) && isfinite (points[i].y) && isfinite (points[i].z), NULL);
      if (i == 0 || !same_point (&points[i], &points[i - 1]))
        g_array_append_val (samples, points[i]);
    }
  points = (const graphene_point3d_t *) samples->data;
  n_points = samples->len;
  if (closed && n_points > 1 && same_point (&points[0], &points[n_points - 1]))
    n_points--;

  g_return_val_if_fail (n_points >= (closed ? 3 : 2), NULL);
  g_autoptr(GArray) frames =
                g_array_sized_new (FALSE, FALSE, sizeof (GthreeSweepFrame), n_points + closed);
  g_array_set_size (frames, n_points + closed);
  GthreeSweepFrame *frame = (GthreeSweepFrame *) frames->data;
  g_autofree graphene_vec3_t *directions = g_new (graphene_vec3_t, n_points);
  double distance = 0;

  for (int i = 0; i < n_points; i++)
    {
      graphene_point3d_to_vec3 (&points[i], &frame[i].center);
      frame[i].distance = distance;
      if (i < n_points - 1 || closed)
        {
          const graphene_point3d_t *next = &points[(i + 1) % n_points];
          double x = (double) next->x - points[i].x;
          double y = (double) next->y - points[i].y;
          double z = (double) next->z - points[i].z;
          double length = hypot (hypot (x, y), z);
          graphene_vec3_init (&directions[i], x / length, y / length, z / length);
          distance += length;
        }
    }

  for (int i = 0; i < n_points; i++)
    {
      GthreeSweepFrame *current = &frame[i];
      if (!closed && (i == 0 || i == n_points - 1))
        current->tangent = directions[i == 0 ? 0 : i - 1];
      else
        {
          graphene_vec3_add (&directions[(i + n_points - 1u) % n_points], &directions[i],
                             &current->tangent);
          if (graphene_vec3_length (&current->tangent) > 1e-6f)
            graphene_vec3_normalize (&current->tangent, &current->tangent);
          else
            current->tangent = directions[i];
        }
    }

  const graphene_vec3_t *tangent = &frame[0].tangent;
  float x = fabsf (graphene_vec3_get_x (tangent));
  float y = fabsf (graphene_vec3_get_y (tangent));
  float z = fabsf (graphene_vec3_get_z (tangent));
  const graphene_vec3_t *axis = x <= y && x <= z ? graphene_vec3_x_axis ()
                                : y <= z         ? graphene_vec3_y_axis ()
                                                 : graphene_vec3_z_axis ();
  graphene_vec3_scale (tangent, graphene_vec3_dot (tangent, axis), &frame[0].normal);
  graphene_vec3_subtract (axis, &frame[0].normal, &frame[0].normal);
  graphene_vec3_normalize (&frame[0].normal, &frame[0].normal);
  graphene_vec3_cross (tangent, &frame[0].normal, &frame[0].binormal);

  if (closed)
    {
      frame[n_points] = frame[0];
      frame[n_points].distance = distance;
    }
  for (guint i = 1; i < frames->len; i++)
    {
      GthreeSweepFrame *prev = &frame[i - 1];
      GthreeSweepFrame *current = &frame[i];
      graphene_vec3_t turn;
      graphene_vec3_cross (&prev->tangent, &current->tangent, &turn);
      float sine = graphene_vec3_length (&turn);

      current->normal = prev->normal;
      if (sine > 1e-6f)
        {
          graphene_vec3_scale (&turn, 1 / sine, &turn);
          rotate_vector (&current->normal, &turn,
                         atan2f (sine, graphene_vec3_dot (&prev->tangent, &current->tangent)));
        }
      graphene_vec3_cross (&current->tangent, &current->normal, &current->binormal);
      graphene_vec3_normalize (&current->binormal, &current->binormal);
      graphene_vec3_cross (&current->binormal, &current->tangent, &current->normal);
    }

  if (closed)
    {
      graphene_vec3_t cross;
      graphene_vec3_cross (&frame[n_points].normal, &frame[0].normal, &cross);
      float angle = atan2f (graphene_vec3_dot (&frame[0].tangent, &cross),
                            graphene_vec3_dot (&frame[n_points].normal, &frame[0].normal));
      for (int i = 1; i < n_points; i++)
        {
          rotate_vector (&frame[i].normal, &frame[i].tangent, angle * frame[i].distance / distance);
          graphene_vec3_cross (&frame[i].tangent, &frame[i].normal, &frame[i].binormal);
        }
      frame[n_points].normal = frame[0].normal;
      frame[n_points].binormal = frame[0].binormal;
    }

  return g_steal_pointer (&frames);
}

void
gthree_sweep_frame_transform (const GthreeSweepFrame *frame,
                              float x,
                              float y,
                              graphene_vec3_t *result)
{
  graphene_vec3_t offset;
  graphene_vec3_scale (&frame->normal, x, result);
  graphene_vec3_scale (&frame->binormal, y, &offset);
  graphene_vec3_add (result, &offset, result);
  graphene_vec3_add (result, &frame->center, result);
}

/**
 * gthree_geometry_new_tube:
 * @points: (array length=n_points): ordered samples along the tube centerline
 * @n_points: number of path samples
 * @radius: tube radius
 * @radial_segments: segments around the tube
 * @closed: whether to connect the last point back to the first
 *
 * Sweeps a circle along a path with one cross section at each distinct sample.
 * The tube has open ends when @closed is %FALSE. For a closed tube, repeating
 * the first point at the end of the array is optional.
 *
 * Returns: (transfer full) (nullable): the tube geometry
 */
GthreeGeometry *
gthree_geometry_new_tube (const graphene_point3d_t *points,
                          int n_points,
                          float radius,
                          int radial_segments,
                          gboolean closed)
{
  g_return_val_if_fail (isfinite (radius) && radius > 0, NULL);
  radial_segments = MAX (radial_segments, 3);

  g_autoptr(GArray) frames = gthree_sweep_frames_new (points, n_points, !!closed);
  if (!frames)
    return NULL;

  guint stride = (guint) radial_segments + 1;
  g_return_val_if_fail ((guint64) frames->len * stride <= G_MAXINT / 6, NULL);
  guint n_vertices = frames->len * stride;
  guint count = (frames->len - 1) * radial_segments * 6;
  g_autofree float *position = g_new (float, n_vertices * 3);
  g_autofree float *normal = g_new (float, n_vertices * 3);
  g_autofree float *uv = g_new (float, n_vertices * 2);
  g_autofree guint32 *indices = g_new (guint32, count);

  double length = g_array_index (frames, GthreeSweepFrame, frames->len - 1).distance;
  guint index = 0;
  for (guint i = 0; i < frames->len; i++)
    {
      GthreeSweepFrame *frame = &g_array_index (frames, GthreeSweepFrame, i);
      for (guint j = 0; j < stride; j++)
        {
          guint v = i * stride + j;
          double angle = (j % radial_segments) * (2 * G_PI / radial_segments);
          float x = cos (angle), y = sin (angle);
          graphene_vec3_t p, n, b;
          gthree_sweep_frame_transform (frame, x * radius, y * radius, &p);
          graphene_vec3_scale (&frame->normal, x, &n);
          graphene_vec3_scale (&frame->binormal, y, &b);
          graphene_vec3_add (&n, &b, &n);
          graphene_vec3_to_float (&p, &position[v * 3]);
          graphene_vec3_to_float (&n, &normal[v * 3]);
          uv[v * 2] = frame->distance / length;
          uv[v * 2 + 1] = (float) j / radial_segments;

          if (i > 0 && j < stride - 1)
            {
              guint a = v - stride;
              indices[index++] = a;
              indices[index++] = a + 1;
              indices[index++] = v;
              indices[index++] = a + 1;
              indices[index++] = v + 1;
              indices[index++] = v;
            }
        }
    }

  GthreeGeometry *geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) positions =
                gthree_attribute_new_from_float ("position", position, n_vertices, 3);
  g_autoptr(GthreeAttribute) normals =
                gthree_attribute_new_from_float ("normal", normal, n_vertices, 3);
  g_autoptr(GthreeAttribute) uvs = gthree_attribute_new_from_float ("uv", uv, n_vertices, 2);
  g_autoptr(GthreeAttribute) faces = gthree_attribute_new_from_uint32 ("index", indices, count, 1);
  gthree_geometry_add_attribute (geometry, "position", positions);
  gthree_geometry_add_attribute (geometry, "normal", normals);
  gthree_geometry_add_attribute (geometry, "uv", uvs);
  gthree_geometry_set_index (geometry, faces);
  return geometry;
}
