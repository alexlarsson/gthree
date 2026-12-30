#include <math.h>
#include <epoxy/gl.h>

#include "gthreeprimitives.h"
#include "gthreeattribute.h"

enum {
  AXIS_X,
  AXIS_Y,
  AXIS_Z,
};

static void
push3i (GArray *array, guint16 a, guint16 b, guint16 c)
{
  g_array_append_val (array, a);
  g_array_append_val (array, b);
  g_array_append_val (array, c);
}

static void
push_triangle (GArray *index, guint32 a, guint32 b, guint32 c)
{
  const guint32 triangle[] = { a, b, c };
  g_array_append_vals (index, triangle, G_N_ELEMENTS (triangle));
}

static void
add_mesh_index (GthreeGeometry *geometry, GArray *index, guint n_vertices)
{
  g_autoptr(GthreeAttribute) attribute = NULL;

  if (n_vertices <= G_MAXUINT16 + 1)
    {
      g_autofree guint16 *compact = g_new (guint16, index->len);
      for (guint i = 0; i < index->len; i++)
        compact[i] = g_array_index (index, guint32, i);
      attribute = gthree_attribute_new_from_uint16 ("index", compact, index->len, 1);
    }
  else
    attribute = gthree_attribute_new_from_uint32 ("index", (guint32 *) index->data, index->len, 1);

  gthree_geometry_set_index (geometry, attribute);
}

static void
push3 (GArray *array, float f1, float f2, float f3)
{
  g_array_append_val (array, f1);
  g_array_append_val (array, f2);
  g_array_append_val (array, f3);
}

static void
push3v (GArray *array, float *fs)
{
  push3 (array, fs[0], fs[1], fs[2]);
}

static void
push_vec3 (GArray *array, const graphene_vec3_t *v)
{
  push3 (array, graphene_vec3_get_x (v), graphene_vec3_get_y (v), graphene_vec3_get_z (v));
}

static void
push2 (GArray *array, float f1, float f2)
{
  g_array_append_val (array, f1);
  g_array_append_val (array, f2);
}

/* Takes ownership of index */
static GthreeAttribute *
add_indexv (GthreeGeometry *geometry, GArray *index)
{
  g_autoptr(GthreeAttribute) a =
                gthree_attribute_new_from_uint16 ("index", (guint16 *) index->data, index->len, 1);
  gthree_geometry_set_index (geometry, a);
  g_array_unref (index);

  return a;
}

/* Takes ownership of vects */
static GthreeAttribute *
add_vec3v (GthreeGeometry *geometry, const char *name, GArray *vects)
{
  g_autoptr(GthreeAttribute) a =
                gthree_attribute_new_from_float (name, (float *) vects->data, vects->len / 3, 3);
  gthree_geometry_add_attribute (geometry, name, a);
  g_array_unref (vects);
  return a; /* Ref owned by geometry */
}

/* Takes ownership of vects */
static GthreeAttribute *
add_vec2v (GthreeGeometry *geometry, const char *name, GArray *vects)
{
  g_autoptr(GthreeAttribute) a =
                gthree_attribute_new_from_float (name, (float *) vects->data, vects->len / 2, 2);
  gthree_geometry_add_attribute (geometry, name, a);
  g_array_unref (vects);
  return a; /* Ref owned by geometry */
}

static GthreeAttribute *
add_positionv (GthreeGeometry *geometry, GArray *position)
{
  return add_vec3v (geometry, "position", position);
}

static GthreeAttribute *
add_normalv (GthreeGeometry *geometry, GArray *normal)
{
  return add_vec3v (geometry, "normal", normal);
}

static GthreeAttribute *
add_uvv (GthreeGeometry *geometry, GArray *uv)
{
  return add_vec2v (geometry, "uv", uv);
}

static void
build_plane (GthreeGeometry *geometry,
             GArray *vertices,
             GArray *normals,
             GArray *uvs,
             GArray *index,
             int u,
             int v,
             int udir,
             int vdir,
             float width,
             float height,
             float depth,
             int materialIndex,
             int widthSegments,
             int heightSegments,
             int depthSegments)
{
  int w;
  int ix, iy;
  float gridX = widthSegments;
  float gridY = heightSegments;
  float gridX1, gridY1, segment_width, segment_height;
  float width_half = width / 2;
  float height_half = height / 2;
  float normal[3];
  int index_offset = vertices->len / 3;
  int group_start = index->len;

  if ((u == AXIS_X && v == AXIS_Y) || (u == AXIS_Y && v == AXIS_X))
    {
      w = AXIS_Z;
    }
  else if ((u == AXIS_X && v == AXIS_Z) || (u == AXIS_Z && v == AXIS_X))
    {
      w = AXIS_Y;
      gridY = depthSegments;
    }
  else /* ((u == AXIS_Z && v == AXIS_Y) || (u == AXIS_Y && v == AXIS_Z)) */
    {
      w = AXIS_X;
      gridX = depthSegments;
    }

  gridX1 = gridX + 1;
  gridY1 = gridY + 1;

  segment_width = width / gridX;
  segment_height = height / gridY;

  normal[u] = 0;
  normal[v] = 0;
  normal[w] = depth >= 0 ? 1 : -1;

  for (iy = 0; iy < gridY1; iy++)
    {
      for (ix = 0; ix < gridX1; ix++)
        {
          float vector[3];

          vector[u] = (ix * segment_width - width_half) * udir;
          vector[v] = (iy * segment_height - height_half) * vdir;
          vector[w] = depth;

          push3v (vertices, vector);
          push3v (normals, normal);
          push2 (uvs, ix / (float) gridX, 1 - iy / (float) gridY);
        }
    }

  for (iy = 0; iy < gridY; iy++)
    {
      for (ix = 0; ix < gridX; ix++)
        {
          int a = index_offset + ix + gridX1 * iy;
          int b = index_offset + ix + gridX1 * (iy + 1);
          int c = index_offset + (ix + 1) + gridX1 * (iy + 1);
          int d = index_offset + (ix + 1) + gridX1 * iy;

          /* Each rect has two tris, a, b, d, and b, c, d */
          push3i (index, a, b, d);
          push3i (index, b, c, d);
        }
    }

  gthree_geometry_add_group (geometry, group_start, index->len - group_start, materialIndex);
}

GthreeGeometry *
gthree_geometry_new_box (float width,
                         float height,
                         float depth,
                         int widthSegments,
                         int heightSegments,
                         int depthSegments)
{
  GthreeGeometry *geometry;
  float width_half = width / 2;
  float height_half = height / 2;
  float depth_half = depth / 2;
  GArray *positions, *normals, *uvs, *index;

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  geometry = gthree_geometry_new ();

  build_plane (geometry, positions, normals, uvs, index, AXIS_Z, AXIS_Y, -1, -1, depth, height,
               width_half, 0, widthSegments, heightSegments, depthSegments); // px
  build_plane (geometry, positions, normals, uvs, index, AXIS_Z, AXIS_Y, 1, -1, depth, height,
               -width_half, 1, widthSegments, heightSegments, depthSegments); // nx
  build_plane (geometry, positions, normals, uvs, index, AXIS_X, AXIS_Z, 1, 1, width, depth,
               height_half, 2, widthSegments, heightSegments, depthSegments); // py
  build_plane (geometry, positions, normals, uvs, index, AXIS_X, AXIS_Z, 1, -1, width, depth,
               -height_half, 3, widthSegments, heightSegments, depthSegments); // ny
  build_plane (geometry, positions, normals, uvs, index, AXIS_X, AXIS_Y, 1, -1, width, height,
               depth_half, 4, widthSegments, heightSegments, depthSegments); // pz
  build_plane (geometry, positions, normals, uvs, index, AXIS_X, AXIS_Y, -1, -1, width, height,
               -depth_half, 5, widthSegments, heightSegments, depthSegments); // nz

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
}

GthreeGeometry *
gthree_geometry_new_plane (float width, float height, int widthSegments, int heightSegments)
{
  GthreeGeometry *geometry;
  GArray *positions, *normals, *uvs, *index;

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  geometry = gthree_geometry_new ();

  build_plane (geometry, positions, normals, uvs, index, AXIS_X, AXIS_Y, 1, -1, width, height, 0, 0,
               widthSegments, heightSegments, 1); // pz

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
}

GthreeGeometry *
gthree_geometry_new_sphere_full (float radius,
                                 int widthSegments,
                                 int heightSegments,
                                 float phiStart,
                                 float phiLength,
                                 float thetaStart,
                                 float thetaLength)
{
  GthreeGeometry *geometry;
  int x, y, vertex_count, vertices_w, vertices_h;
  g_autofree int *vertices = NULL;
  graphene_sphere_t bound;
  graphene_point3d_t center;
  float thetaEnd;
  GArray *positions, *normals, *uvs, *index;

  geometry = gthree_geometry_new ();

  widthSegments = MAX (3, widthSegments);
  heightSegments = MAX (2, heightSegments);

  thetaEnd = MIN (thetaStart + thetaLength, G_PI);

  vertices_w = widthSegments + 1;
  vertices_h = heightSegments + 1;
  vertices = g_new (int, vertices_w *vertices_h);

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  vertex_count = 0;
  for (y = 0; y <= heightSegments; y++)
    {
      float v, u_offset;

      v = (float) y / heightSegments;

      // special case for the poles
      u_offset = 0;
      if (y == 0 && thetaStart == 0)
        u_offset = 0.5 / widthSegments;
      else if (y == heightSegments && thetaEnd == G_PI)
        u_offset = -0.5 / widthSegments;

      for (x = 0; x <= widthSegments; x++)
        {
          float u;
          float vx, vy, vz;
          graphene_vec3_t normalv;

          u = (float) x / widthSegments;

          vx = -radius * cos (phiStart + u * phiLength) * sin (thetaStart + v * thetaLength);
          vy = radius * cos (thetaStart + v * thetaLength);
          vz = radius * sin (phiStart + u * phiLength) * sin (thetaStart + v * thetaLength);

          push3 (positions, vx, vy, vz);

          graphene_vec3_init (&normalv, vx, vy, vz);
          graphene_vec3_normalize (&normalv, &normalv);

          push_vec3 (normals, &normalv);

          push2 (uvs, u + u_offset, 1 - v);

          vertices[x + y * vertices_w] = vertex_count++;
        }
    }

  for (y = 0; y < heightSegments; y++)
    {
      for (x = 0; x < widthSegments; x++)
        {
          int a = vertices[(y) *vertices_w + (x + 1)];
          int b = vertices[(y) *vertices_w + (x)];
          int c = vertices[(y + 1) * vertices_w + (x)];
          int d = vertices[(y + 1) * vertices_w + (x + 1)];

          if (y != 0 || thetaStart > 0)
            push3i (index, a, b, d);
          if (y != heightSegments - 1 || thetaEnd < G_PI)
            push3i (index, b, c, d);
        }
    }

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  graphene_sphere_init (&bound, graphene_point3d_init (&center, 0, 0, 0), radius);
  gthree_geometry_set_bounding_sphere (geometry, &bound);

  return geometry;
}

GthreeGeometry *
gthree_geometry_new_sphere (float radius, int widthSegments, int heightSegments)
{
  return gthree_geometry_new_sphere_full (radius, widthSegments, heightSegments, 0, 2 * G_PI, 0,
                                          G_PI);
}

static void
generate_cylinder_cap (gboolean top,
                       GthreeGeometry *geometry,
                       float height,
                       float radius,
                       int radialSegments,
                       float thetaStart,
                       float thetaLength,
                       GArray *positions,
                       GArray *normals,
                       GArray *uvs,
                       GArray *index)
{
  int center_index_start, center_index_end, x;
  int group_start;
  float sign = top ? 1 : -1;
  float half_height = top ? 0.5 * height : -0.5 * height;

  // save the index of the first center vertex
  center_index_start = positions->len / 3;

  // first we generate the center vertex data of the cap.
  // because the geometry needs one set of uvs per face,
  // we must generate a center vertex per face/segment

  for (x = 1; x <= radialSegments; x++)
    {
      push3 (positions, 0, half_height, 0);
      push3 (normals, 0, sign, 0);
      push2 (uvs, 0.5, 0.5);
    }

  center_index_end = positions->len / 3;

  // now we generate the surrounding vertices, normals and uvs
  group_start = index->len;

  for (x = 0; x <= radialSegments; x++)
    {
      float u = (float) x / radialSegments;
      float theta = u * thetaLength + thetaStart;

      float cosTheta = cosf (theta);
      float sinTheta = sinf (theta);

      // vertex
      push3 (positions, radius * sinTheta, half_height, radius * cosTheta);

      // normal
      push3 (normals, 0, sign, 0);

      // uv
      push2 (uvs, (cosTheta * 0.5) + 0.5, (sinTheta * 0.5 * sign) + 0.5);
    }

  for (x = 0; x < radialSegments; x++)
    {
      int c = center_index_start + x;
      int i = center_index_end + x;

      if (top)
        push_triangle (index, i, i + 1, c);
      else
        push_triangle (index, i + 1, i, c);
    }

  gthree_geometry_add_group (geometry, group_start, index->len - group_start, top ? 1 : 2);
}

GthreeGeometry *
gthree_geometry_new_cylinder_full (float radiusTop,
                                   float radiusBottom,
                                   float height,
                                   int radialSegments,
                                   int heightSegments,
                                   gboolean openEnded,
                                   float thetaStart,
                                   float thetaLength)
{
  GthreeGeometry *geometry;
  int x, y;
  float tanTheta;
  gboolean has_top, has_bottom;
  g_autofree graphene_vec3_t *the_normals = NULL;
  GArray *positions, *normals, *uvs, *index;
  int group_start;

  radialSegments = MAX (radialSegments, 3);
  heightSegments = MAX (heightSegments, 1);
  g_return_val_if_fail ((guint64) radialSegments * ((guint64) heightSegments + 3) <= G_MAXINT / 12,
                        NULL);

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint32));

  geometry = gthree_geometry_new ();

  has_top = !openEnded && radiusTop > 0;
  has_bottom = !openEnded && radiusBottom > 0;

  the_normals = g_new (graphene_vec3_t, radialSegments + 1);
  tanTheta = height != 0 ? (radiusBottom - radiusTop) / height : 0;

  for (y = 0; y <= heightSegments; y++)
    {
      float v = y * 1.0 / heightSegments;
      float radius = v * (radiusBottom - radiusTop) + radiusTop;
      float vy = (0.5 - v) * height;

      for (x = 0; x <= radialSegments; x++)
        {
          float u = x * 1.0 / radialSegments;
          float angle = u * thetaLength + thetaStart;
          float vx, vz;

          vx = radius * sin (angle);
          vz = radius * cos (angle);

          push3 (positions, vx, vy, vz);

          if (y == 0)
            {
              graphene_vec3_init (&the_normals[x], sin (angle), tanTheta, cos (angle));
              graphene_vec3_normalize (&the_normals[x], &the_normals[x]);
            }
          push_vec3 (normals, &the_normals[x]);
          push2 (uvs, u, v);
        }
    }

  group_start = index->len;

  for (y = 0; y < heightSegments; y++)
    {
      for (x = 0; x < radialSegments; x++)
        {
          int a = x + y * (radialSegments + 1);
          int b = x + (y + 1) * (radialSegments + 1);
          int c = x + 1 + (y + 1) * (radialSegments + 1);
          int d = x + 1 + y * (radialSegments + 1);

          if (y != 0 || radiusTop != 0)
            push_triangle (index, a, b, d);
          if (y != heightSegments - 1 || radiusBottom != 0)
            push_triangle (index, b, c, d);
        }
    }

  gthree_geometry_add_group (geometry, group_start, index->len - group_start, 0);

  if (has_top)
    generate_cylinder_cap (TRUE, geometry, height, radiusTop, radialSegments, thetaStart,
                           thetaLength, positions, normals, uvs, index);

  if (has_bottom)
    generate_cylinder_cap (FALSE, geometry, height, radiusBottom, radialSegments, thetaStart,
                           thetaLength, positions, normals, uvs, index);

  add_mesh_index (geometry, index, positions->len / 3);
  g_array_unref (index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
};

GthreeGeometry *
gthree_geometry_new_cylinder (float radius, float height)
{
  return gthree_geometry_new_cylinder_full (radius, radius, height, 8, 1, FALSE, 0, 2 * G_PI);
}

GthreeGeometry *
gthree_geometry_new_cone_full (float radius,
                               float height,
                               int radial_segments,
                               int height_segments,
                               gboolean open_ended,
                               float theta_start,
                               float theta_length)
{
  return gthree_geometry_new_cylinder_full (0, radius, height, radial_segments, height_segments,
                                            open_ended, theta_start, theta_length);
}

GthreeGeometry *
gthree_geometry_new_cone (float radius, float height)
{
  return gthree_geometry_new_cone_full (radius, height, 8, 1, FALSE, 0, 2 * G_PI);
}

GthreeGeometry *
gthree_geometry_new_torus_full (float radius,
                                float tube,
                                int radialSegments,
                                int tubularSegments,
                                float arc)
{
  GthreeGeometry *geometry;
  GArray *positions, *normals, *uvs, *index;
  int i, j;

  geometry = g_object_new (gthree_geometry_get_type (), NULL);

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  for (j = 0; j <= radialSegments; j++)
    {
      for (i = 0; i <= tubularSegments; i++)
        {
          float u = i * arc / tubularSegments;
          float v = j * 2 * G_PI / radialSegments;
          graphene_vec3_t normal, center;
          graphene_vec3_t vertex;

          graphene_vec3_init (&vertex, (radius + tube * cos (v)) * cos (u),
                              (radius + tube * cos (v)) * sin (u), tube * sin (v));

          push_vec3 (positions, &vertex);

          graphene_vec3_init (&center, radius * cos (u), radius * sin (u), 0);
          graphene_vec3_subtract (&vertex, &center, &normal);
          graphene_vec3_normalize (&normal, &normal);

          push_vec3 (normals, &normal);

          push2 (uvs, i * 1.0 / tubularSegments, j * 1.0 / tubularSegments);
        }
    }

  for (j = 1; j <= radialSegments; j++)
    {
      for (i = 1; i <= tubularSegments; i++)
        {
          int a = (tubularSegments + 1) * j + i - 1;
          int b = (tubularSegments + 1) * (j - 1) + i - 1;
          int c = (tubularSegments + 1) * (j - 1) + i;
          int d = (tubularSegments + 1) * j + i;

          push3i (index, a, b, d);
          push3i (index, b, c, d);
        }
    }

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
};

GthreeGeometry *
gthree_geometry_new_torus (float radius, float tube)
{
  return gthree_geometry_new_torus_full (radius, tube, 8, 6, 2 * G_PI);
}

GthreeGeometry *
gthree_geometry_new_circle_full (float radius, int segments, float thetaStart, float thetaLength)
{
  GthreeGeometry *geometry;
  int s, i;
  GArray *positions, *normals, *uvs, *index;

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  geometry = g_object_new (gthree_geometry_get_type (), NULL);

  segments = MAX (segments, 3);

  // center point

  push3 (positions, 0, 0, 0);
  push3 (normals, 0, 0, 1);
  push2 (uvs, 0.5, 0.5);

  for (s = 0, i = 3; s <= segments; s++, i += 3)
    {
      float segment = thetaStart + (float) s / segments * thetaLength;
      float vx = radius * cosf (segment);
      float vy = radius * sinf (segment);

      // vertex
      push3 (positions, vx, vy, 0);

      // normal
      push3 (normals, 0, 0, 1);

      // uvs
      push2 (uvs, (vx / radius + 1) / 2, (vy / radius + 1) / 2);
    }

  // indices
  for (i = 1; i <= segments; i++)
    push3i (index, i, i + 1, 0);

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
};

GthreeGeometry *
gthree_geometry_new_circle (float radius, int segments)
{
  return gthree_geometry_new_circle_full (radius, segments, 0, 2 * G_PI);
}

static gboolean
grid_fits (guint64 rows, guint64 columns)
{
  return rows <= G_MAXINT / 6 / columns;
}

GthreeGeometry *
gthree_geometry_new_ring (float inner_radius, float outer_radius, int theta_segments)
{
  return gthree_geometry_new_ring_full (inner_radius, outer_radius, theta_segments, 1, 0, 2 * G_PI);
}

GthreeGeometry *
gthree_geometry_new_ring_full (float inner_radius,
                               float outer_radius,
                               int theta_segments,
                               int phi_segments,
                               float theta_start,
                               float theta_length)
{
  theta_segments = MAX (theta_segments, 3);
  phi_segments = MAX (phi_segments, 1);
  g_return_val_if_fail (isfinite (outer_radius) && outer_radius > 0 && inner_radius >= 0 &&
                            inner_radius <= outer_radius,
                        NULL);
  g_return_val_if_fail (isfinite (theta_start) && isfinite (theta_length), NULL);
  g_return_val_if_fail (grid_fits ((guint64) phi_segments + 1, (guint64) theta_segments + 1), NULL);

  GthreeGeometry *geometry = gthree_geometry_new ();
  GArray *positions = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *normals = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *uvs = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) index = g_array_new (FALSE, FALSE, sizeof (guint32));

  for (int j = 0; j <= phi_segments; j++)
    {
      float radius = inner_radius + (outer_radius - inner_radius) * ((float) j / phi_segments);
      gboolean center = j == 1 && inner_radius == 0;
      for (int i = 0; i <= theta_segments; i++)
        {
          double angle = theta_start + theta_length * ((double) i / theta_segments);
          float x = radius * cos (angle);
          float y = radius * sin (angle);
          push3 (positions, x, y, 0);
          push3 (normals, 0, 0, 1);
          push2 (uvs, (x / outer_radius + 1) / 2, (y / outer_radius + 1) / 2);

          if (j > 0 && i < theta_segments)
            {
              guint b = j * (theta_segments + 1) + i;
              guint a = b - theta_segments - 1;
              if (theta_length >= 0)
                {
                  push_triangle (index, a, b, b + 1);
                  if (!center)
                    push_triangle (index, a, b + 1, a + 1);
                }
              else
                {
                  push_triangle (index, a, b + 1, b);
                  if (!center)
                    push_triangle (index, a, a + 1, b + 1);
                }
            }
        }
    }

  add_mesh_index (geometry, index, positions->len / 3);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);
  return geometry;
}

GthreeGeometry *
gthree_geometry_new_capsule (float radius, float height, int cap_segments, int radial_segments)
{
  return gthree_geometry_new_capsule_full (radius, height, cap_segments, radial_segments, 1);
}

/**
 * gthree_geometry_new_capsule_full:
 * @radius: radius of the cylinder and end caps
 * @height: height of the straight section, excluding the caps
 * @cap_segments: rows in each hemispherical cap
 * @radial_segments: segments around the circumference
 * @height_segments: rows in the straight section
 *
 * Returns: (transfer full) (nullable): a capsule centered on the Y axis
 */
GthreeGeometry *
gthree_geometry_new_capsule_full (float radius,
                                  float height,
                                  int cap_segments,
                                  int radial_segments,
                                  int height_segments)
{
  g_return_val_if_fail (radius > 0 && isfinite (radius) && isfinite (height), NULL);
  height = MAX (height, 0);
  cap_segments = MAX (cap_segments, 1);
  radial_segments = MAX (radial_segments, 3);
  height_segments = height > 0 ? MAX (height_segments, 1) : 0;
  guint64 rows = 2 * (guint64) cap_segments + height_segments + 1;
  g_return_val_if_fail (grid_fits (rows, (guint64) radial_segments + 1), NULL);
  int segments = rows - 1;
  double cap_length = radius * G_PI_2;
  double total_length = 2 * cap_length + height;

  GthreeGeometry *geometry = gthree_geometry_new ();
  GArray *positions = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *normals = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *uvs = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) index = g_array_new (FALSE, FALSE, sizeof (guint32));

  for (int j = 0; j <= segments; j++)
    {
      double y, radial, normal_y, distance;
      if (j <= cap_segments)
        {
          double t = (double) j / cap_segments;
          radial = sin (t * G_PI_2);
          normal_y = -cos (t * G_PI_2);
          y = -height / 2 + radius * normal_y;
          distance = t * cap_length;
        }
      else if (j <= cap_segments + height_segments)
        {
          double t = (double) (j - cap_segments) / height_segments;
          radial = 1;
          normal_y = 0;
          y = (t - 0.5) * height;
          distance = cap_length + t * height;
        }
      else
        {
          double t = (double) (j - cap_segments - height_segments) / cap_segments;
          radial = j == segments ? 0 : cos (t * G_PI_2);
          normal_y = sin (t * G_PI_2);
          y = height / 2 + radius * normal_y;
          distance = (1 + t) * cap_length + height;
        }

      float u_offset = j == 0 ? 0.5f : j == segments ? -0.5f : 0;
      for (int i = 0; i <= radial_segments; i++)
        {
          double theta = (i % radial_segments) * (2 * G_PI / radial_segments);
          float nx = -radial * cos (theta);
          float nz = radial * sin (theta);
          push3 (positions, radius * nx, y, radius * nz);
          push3 (normals, nx, normal_y, nz);
          push2 (uvs, (i + u_offset) / radial_segments, distance / total_length);

          if (j > 0 && i < radial_segments)
            {
              guint b = j * (radial_segments + 1) + i;
              guint a = b - radial_segments - 1;
              if (j > 1)
                push_triangle (index, a, a + 1, b);
              if (j < segments)
                push_triangle (index, a + 1, b + 1, b);
            }
        }
    }

  add_mesh_index (geometry, index, positions->len / 3);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);
  return geometry;
}

/**
 * gthree_geometry_new_lathe:
 * @points: (array length=n_points): profile points, from bottom to top
 * @n_points: number of points in the profile
 * @segments: segments around the axis
 * @phi_start: start angle in radians
 * @phi_length: sweep angle in radians
 *
 * Rotates a profile around the Y axis. Each point's X coordinate is its
 * distance from the axis.
 *
 * Returns: (transfer full) (nullable): the surface of revolution
 */
GthreeGeometry *
gthree_geometry_new_lathe (const graphene_point_t *points,
                           int n_points,
                           int segments,
                           float phi_start,
                           float phi_length)
{
  segments = MAX (segments, 3);
  g_return_val_if_fail (points != NULL && n_points >= 2, NULL);
  g_return_val_if_fail (isfinite (phi_start) && isfinite (phi_length), NULL);
  g_return_val_if_fail (grid_fits ((guint64) segments + 1, n_points), NULL);
  phi_length = CLAMP (phi_length, 0, (float) (2 * G_PI));

  g_autofree graphene_point_t *profile_normals = g_new (graphene_point_t, n_points);
  for (int i = 0; i < n_points; i++)
    {
      g_return_val_if_fail (isfinite (points[i].x) && points[i].x >= 0 && isfinite (points[i].y),
                            NULL);
      const graphene_point_t *prev = &points[MAX (0, i - 1)];
      const graphene_point_t *next = &points[MIN (n_points - 1, i + 1)];
      float nx = next->y - prev->y;
      float ny = prev->x - next->x;
      float length = hypotf (nx, ny);
      profile_normals[i] =
          length > 0 ? GRAPHENE_POINT_INIT (nx / length, ny / length) : GRAPHENE_POINT_INIT (1, 0);
    }

  GthreeGeometry *geometry = gthree_geometry_new ();
  GArray *positions = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *normals = g_array_new (FALSE, FALSE, sizeof (float));
  GArray *uvs = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) index = g_array_new (FALSE, FALSE, sizeof (guint32));

  for (int i = 0; i <= segments; i++)
    {
      float u = (float) i / segments;
      double phi =
          phi_start + (i == segments && phi_length == (float) (2 * G_PI) ? 0 : u * phi_length);
      float sin_phi = sin (phi);
      float cos_phi = cos (phi);
      for (int j = 0; j < n_points; j++)
        {
          push3 (positions, points[j].x * sin_phi, points[j].y, points[j].x * cos_phi);
          push3 (normals, profile_normals[j].x * sin_phi, profile_normals[j].y,
                 profile_normals[j].x * cos_phi);
          push2 (uvs, u, (float) j / (n_points - 1));
          if (i > 0 && j < n_points - 1)
            {
              guint b = i * n_points + j;
              guint a = b - n_points;
              if (points[j].x != 0)
                push_triangle (index, a, b, a + 1);
              if (points[j + 1].x != 0)
                push_triangle (index, b + 1, a + 1, b);
            }
        }
    }

  add_mesh_index (geometry, index, positions->len / 3);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);
  return geometry;
}

static void
polyhedron_getVertexByIndex (const float *vertices, int index, graphene_vec3_t *vertex)
{
  int stride = index * 3;

  graphene_vec3_init (vertex, vertices[stride + 0], vertices[stride + 1], vertices[stride + 2]);
}

static void
polyhedron_subdivideFace (GArray *positions,
                          const graphene_vec3_t *a,
                          const graphene_vec3_t *b,
                          const graphene_vec3_t *c,
                          int cols)
{
  int size = cols + 1;
  // we use this multidimensional array as a data structure for creating the subdivision
  g_autofree graphene_vec3_t *v = g_new0 (graphene_vec3_t, size * size);
  int i, j;

  // construct all of the vertices for this subdivision
  for (i = 0; i <= cols; i++)
    {
      int rows = cols - i;

      graphene_vec3_t aj, bj;

      graphene_vec3_interpolate (a, c, (float) i / cols, &aj);
      graphene_vec3_interpolate (b, c, (float) i / cols, &bj);

      for (j = 0; j <= rows; j++)
        {
          graphene_vec3_t r;

          if (j == 0 && i == cols)
            r = aj;
          else
            graphene_vec3_interpolate (&aj, &bj, (float) j / rows, &r);
          v[i * size + j] = r;
        }
    }

  // construct all of the faces
  for (i = 0; i < cols; i++)
    {
      for (j = 0; j < 2 * (cols - i) - 1; j++)
        {
          int k = j / 2;

          if (j % 2 == 0)
            {
              push_vec3 (positions, &v[i * size + k + 1]);
              push_vec3 (positions, &v[(i + 1) * size + k]);
              push_vec3 (positions, &v[i * size + k]);
            }
          else
            {
              push_vec3 (positions, &v[i * size + k + 1]);
              push_vec3 (positions, &v[(i + 1) * size + k + 1]);
              push_vec3 (positions, &v[(i + 1) * size + k]);
            }
        }
    }
}

static void
polyhedron_subdivide (const float *vertices,
                      const int *indices,
                      int n_indices,
                      GArray *positions,
                      int cols)
{
  graphene_vec3_t a, b, c;

  // iterate over all faces and apply a subdivison with the given detail value
  for (int i = 0; i < n_indices; i += 3)
    {
      // get the vertices of the face
      polyhedron_getVertexByIndex (vertices, indices[i + 0], &a);
      polyhedron_getVertexByIndex (vertices, indices[i + 1], &b);
      polyhedron_getVertexByIndex (vertices, indices[i + 2], &c);

      // perform subdivision
      polyhedron_subdivideFace (positions, &a, &b, &c, cols);
    }
}

static void
polyhedron_appplyRadius (GArray *points, float radius)
{
  graphene_vec3_t v;
  int i;

  for (i = 0; i < points->len; i += 3)
    {
      graphene_vec3_init (&v, g_array_index (points, float, i + 0),
                          g_array_index (points, float, i + 1),
                          g_array_index (points, float, i + 2));

      graphene_vec3_normalize (&v, &v);
      graphene_vec3_scale (&v, radius, &v);

      g_array_index (points, float, i + 0) = graphene_vec3_get_x (&v);
      g_array_index (points, float, i + 1) = graphene_vec3_get_y (&v);
      g_array_index (points, float, i + 2) = graphene_vec3_get_z (&v);
    }
}

// Angle around the Y axis, counter-clockwise when looking from above.
static float
azimuth (const graphene_vec3_t *v)
{
  return atan2f (graphene_vec3_get_z (v), -graphene_vec3_get_x (v));
}

// Angle above the XZ plane.
static float
inclination (const graphene_vec3_t *v)
{
  return atan2f (-graphene_vec3_get_y (v),
                 sqrtf (graphene_vec3_get_x (v) * graphene_vec3_get_x (v) +
                        graphene_vec3_get_z (v) * graphene_vec3_get_z (v)));
}

static void
polyhedron_correctUV (GArray *uvs,
                      graphene_vec2_t *uv,
                      int stride,
                      const graphene_vec3_t *vector,
                      float azimuth)
{
  if ((azimuth < 0) && (graphene_vec2_get_x (uv) == 1))
    g_array_index (uvs, float, stride) = graphene_vec2_get_x (uv) - 1;

  if (graphene_vec3_get_x (vector) == 0 && graphene_vec3_get_z (vector) == 0)
    g_array_index (uvs, float, stride) = azimuth / 2.0 / G_PI + 0.5;
}

static void
polyhedron_correctUVs (GArray *points, GArray *uvs)
{
  graphene_vec3_t a, b, c, centroid;
  graphene_vec2_t uvA, uvB, uvC;
  int i, j;

  for (i = 0, j = 0; i < points->len; i += 9, j += 6)
    {
      graphene_vec3_init (&a, g_array_index (points, float, i + 0),
                          g_array_index (points, float, i + 1),
                          g_array_index (points, float, i + 2));
      graphene_vec3_init (&b, g_array_index (points, float, i + 3),
                          g_array_index (points, float, i + 4),
                          g_array_index (points, float, i + 5));
      graphene_vec3_init (&c, g_array_index (points, float, i + 6),
                          g_array_index (points, float, i + 7),
                          g_array_index (points, float, i + 8));

      graphene_vec2_init (&uvA, g_array_index (uvs, float, j + 0),
                          g_array_index (uvs, float, j + 1));
      graphene_vec2_init (&uvB, g_array_index (uvs, float, j + 2),
                          g_array_index (uvs, float, j + 3));
      graphene_vec2_init (&uvC, g_array_index (uvs, float, j + 4),
                          g_array_index (uvs, float, j + 5));

      graphene_vec3_add (&a, &b, &centroid);
      graphene_vec3_add (&centroid, &c, &centroid);
      graphene_vec3_scale (&centroid, 1 / 3.0f, &centroid);

      float azi = azimuth (&centroid);

      polyhedron_correctUV (uvs, &uvA, j + 0, &a, azi);
      polyhedron_correctUV (uvs, &uvB, j + 2, &b, azi);
      polyhedron_correctUV (uvs, &uvC, j + 4, &c, azi);
    }
}

static void
polyhedron_correctSeam (GArray *uvs)
{
  int i;

  // handle case when face straddles the seam, see #3269
  for (i = 0; i < uvs->len; i += 6)
    {
      // uv data of a single face

      float x0 = g_array_index (uvs, float, i + 0);
      float x1 = g_array_index (uvs, float, i + 2);
      float x2 = g_array_index (uvs, float, i + 4);

      float max = fmaxf (fmaxf (x0, x1), x2);
      float min = fminf (fminf (x0, x1), x2);

      // 0.9 is somewhat arbitrary
      if (max > 0.9 && min < 0.1)
        {
          if (x0 < 0.2)
            g_array_index (uvs, float, i + 0) += 1;
          if (x1 < 0.2)
            g_array_index (uvs, float, i + 2) += 1;
          if (x2 < 0.2)
            g_array_index (uvs, float, i + 4) += 1;
        }
    }
}

static void
polyhedron_generateUVs (GArray *points, GArray *uvs)
{
  graphene_vec3_t vec;

  for (int i = 0; i < points->len; i += 3)
    {
      graphene_vec3_init (&vec, g_array_index (points, float, i + 0),
                          g_array_index (points, float, i + 1),
                          g_array_index (points, float, i + 2));

      float u = azimuth (&vec) / 2.0 / G_PI + 0.5;
      float v = inclination (&vec) / G_PI + 0.5;
      push2 (uvs, u, 1 - v);
    }

  polyhedron_correctUVs (points, uvs);
  polyhedron_correctSeam (uvs);
}

static GthreeGeometry *
build_polyhedron (const float *vertices, const int *indices, int n_indices, float radius, int cols)
{
  GthreeGeometry *geometry;
  GArray *positions, *uvs;

  g_return_val_if_fail (
      cols > 0 && cols < G_MAXINT && (guint64) cols * cols <= G_MAXINT / 3 / n_indices, NULL);

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));

  geometry = gthree_geometry_new ();

  // the subdivision creates the vertex buffer data
  polyhedron_subdivide (vertices, indices, n_indices, positions, cols);

  // all vertices should lie on a conceptual sphere with a given radius
  polyhedron_appplyRadius (positions, radius);

  // finally, create the uv data
  polyhedron_generateUVs (positions, uvs);

  g_array_ref (positions); // Sometimes reuse for normals
  add_positionv (geometry, positions);
  add_uvv (geometry, uvs);

  if (cols == 1)
    {
      gthree_geometry_compute_vertex_normals (geometry);
      g_array_unref (positions); // Don't reuse
    }
  else
    {
      add_normalv (geometry, positions);
      gthree_geometry_normalize_normals (geometry);
    }

  return geometry;
}

/**
 * gthree_geometry_new_polyhedron:
 * @vertices: (array length=n_coordinates): packed XYZ vertex coordinates
 * @n_coordinates: the number of floats in @vertices
 * @indices: (array length=n_indices): vertex indices in groups of three
 * @n_indices: the number of indices
 * @radius: radius of the circumscribed sphere
 * @detail: number of subdivisions along each triangle edge
 *
 * Projects a subdivided triangle mesh onto a sphere. Each input triangle
 * becomes (detail + 1)² triangles.
 *
 * Returns: (transfer full) (nullable): the polyhedron, or %NULL for invalid input
 */
GthreeGeometry *
gthree_geometry_new_polyhedron (const float *vertices,
                                int n_coordinates,
                                const int *indices,
                                int n_indices,
                                float radius,
                                int detail)
{
  g_return_val_if_fail (vertices != NULL && n_coordinates >= 3 && n_coordinates % 3 == 0, NULL);
  g_return_val_if_fail (indices != NULL && n_indices >= 3 && n_indices % 3 == 0, NULL);
  g_return_val_if_fail (detail >= 0 && detail < G_MAXINT - 1, NULL);

  for (int i = 0; i < n_indices; i++)
    g_return_val_if_fail (indices[i] >= 0 && indices[i] < n_coordinates / 3, NULL);

  return build_polyhedron (vertices, indices, n_indices, radius, detail + 1);
}

GthreeGeometry *
gthree_geometry_new_dodecahedron (float radius, int detail)
{
  float t = (1.0f + sqrtf (5.0f)) / 2.0f;
  float r = 1.0f / t;

  float vertices[] = { // (±1, ±1, ±1)
                       -1, -1, -1, -1, -1, 1, -1, 1, -1, -1, 1, 1, 1, -1, -1, 1, -1, 1, 1, 1, -1, 1,
                       1, 1,

                       // (0, ±1/φ, ±φ)
                       0, -r, -t, 0, -r, t, 0, r, -t, 0, r, t,

                       // (±1/φ, ±φ, 0)
                       -r, -t, 0, -r, t, 0, r, -t, 0, r, t, 0,

                       // (±φ, 0, ±1/φ)
                       -t, 0, -r, t, 0, -r, -t, 0, r, t, 0, r
  };

  int indices[] = { 3,  11, 7,  3,  7,  15, 3,  15, 13, 7,  19, 17, 7,  17, 6,  7,  6,  15,
                    17, 4,  8,  17, 8,  10, 17, 10, 6,  8,  0,  16, 8,  16, 2,  8,  2,  10,
                    0,  12, 1,  0,  1,  18, 0,  18, 16, 6,  10, 2,  6,  2,  13, 6,  13, 15,
                    2,  16, 18, 2,  18, 3,  2,  3,  13, 18, 1,  9,  18, 9,  11, 18, 11, 3,
                    4,  14, 12, 4,  12, 0,  4,  0,  8,  11, 9,  5,  11, 5,  19, 11, 19, 7,
                    19, 5,  14, 19, 14, 4,  19, 4,  17, 1,  12, 14, 1,  14, 5,  1,  5,  9 };

  g_return_val_if_fail (detail >= 0 && detail < 30, NULL);
  return build_polyhedron (vertices, indices, G_N_ELEMENTS (indices), radius, 1 << detail);
}

GthreeGeometry *
gthree_geometry_new_icosahedron (float radius, int detail)
{
  float t = (1.0f + sqrtf (5.0f)) / 2.0f;

  float vertices[] = { -1, t,  0,  1, t, 0,  -1, -t, 0,  1, -t, 0, 0,  -1, t,  0,  1, t,
                       0,  -1, -t, 0, 1, -t, t,  0,  -1, t, 0,  1, -t, 0,  -1, -t, 0, 1 };

  int indices[] = { 0, 11, 5,  0, 5,  1, 0, 1, 7, 0, 7,  10, 0, 10, 11, 1, 5, 9, 5, 11,
                    4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3,  9,  4, 3,  4,  2, 3, 2, 6, 3,
                    6, 8,  3,  8, 9,  4, 9, 5, 2, 4, 11, 6,  2, 10, 8,  6, 7, 9, 8, 1 };

  g_return_val_if_fail (detail >= 0 && detail < 30, NULL);
  return build_polyhedron (vertices, indices, G_N_ELEMENTS (indices), radius, 1 << detail);
}

GthreeGeometry *
gthree_geometry_new_octahedron (float radius, int detail)
{
  float vertices[] = { 1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1, 0, 0, 0, 1, 0, 0, -1 };

  int indices[] = { 0, 2, 4, 0, 4, 3, 0, 3, 5, 0, 5, 2, 1, 2, 5, 1, 5, 3, 1, 3, 4, 1, 4, 2 };

  g_return_val_if_fail (detail >= 0 && detail < 30, NULL);
  return build_polyhedron (vertices, indices, G_N_ELEMENTS (indices), radius, 1 << detail);
}

GthreeGeometry *
gthree_geometry_new_tetrahedron (float radius, int detail)
{
  float vertices[] = { 1, 1, 1, -1, -1, 1, -1, 1, -1, 1, -1, -1 };

  int indices[] = { 2, 1, 0, 0, 3, 2, 1, 3, 0, 2, 3, 1 };

  g_return_val_if_fail (detail >= 0 && detail < 30, NULL);
  return build_polyhedron (vertices, indices, G_N_ELEMENTS (indices), radius, 1 << detail);
}

graphene_vec3_t *
knot_calculatePositionOnCurve (float u, int p, int q, float radius, graphene_vec3_t *position)
{
  float cu = cosf (u);
  float su = sinf (u);
  float quOverP = (float) q / p * u;
  float cs = cosf (quOverP);

  return graphene_vec3_init (position, radius * (2 + cs) * 0.5 * cu, radius * (2 + cs) * su * 0.5,
                             radius * sinf (quOverP) * 0.5);
}

GthreeGeometry *
gthree_geometry_new_torus_knot (float radius,
                                float tube_radius,
                                int tube_segments,
                                int radial_segments,
                                int p,
                                int q)
{
  GthreeGeometry *geometry;
  GArray *positions, *normals, *uvs, *index;
  int i, j;
  graphene_vec3_t P1, P2, B, T, N, vertex, normal, cxN, cyB;

  geometry = g_object_new (gthree_geometry_get_type (), NULL);

  positions = g_array_new (FALSE, FALSE, sizeof (float));
  normals = g_array_new (FALSE, FALSE, sizeof (float));
  uvs = g_array_new (FALSE, FALSE, sizeof (float));
  index = g_array_new (FALSE, FALSE, sizeof (guint16));

  // generate vertices, normals and uvs
  for (i = 0; i <= tube_segments; ++i)
    {
      // the radian "u" is used to calculate the position on the torus curve of the current tubular segement
      float u = (float) i / tube_segments * p * G_PI * 2.0f;

      // now we calculate two points. P1 is our current position on the curve, P2 is a little farther ahead.
      // these points are used to create a special "coordinate space", which is necessary to calculate the correct vertex positions

      knot_calculatePositionOnCurve (u, p, q, radius, &P1);
      knot_calculatePositionOnCurve (u + 0.01, p, q, radius, &P2);

      // calculate orthonormal basis

      graphene_vec3_subtract (&P2, &P1, &T);
      graphene_vec3_add (&P2, &P1, &N);
      graphene_vec3_cross (&T, &N, &B);
      graphene_vec3_cross (&B, &T, &N);

      // normalize B, N. T can be ignored, we don't use it
      graphene_vec3_normalize (&B, &B);
      graphene_vec3_normalize (&N, &N);

      for (j = 0; j <= radial_segments; ++j)
        {
          // now calculate the vertices. they are nothing more than an extrusion of the torus curve.
          // because we extrude a shape in the xy-plane, there is no need to calculate a z-value.

          float v = (float) j / radial_segments * G_PI * 2.0f;
          float cx = -tube_radius * cosf (v);
          float cy = tube_radius * sinf (v);

          // now calculate the final vertex position.
          // first we orient the extrusion with our basis vectos, then we add it to the current position on the curve

          graphene_vec3_scale (&N, cx, &cxN);
          graphene_vec3_scale (&B, cy, &cyB);

          graphene_vec3_add (&P1, &cxN, &vertex);
          graphene_vec3_add (&vertex, &cyB, &vertex);

          push_vec3 (positions, &vertex);

          // normal (P1 is always the center/origin of the extrusion, thus we can use it to calculate the normal)

          graphene_vec3_subtract (&vertex, &P1, &normal);
          graphene_vec3_normalize (&normal, &normal);
          push_vec3 (normals, &normal);

          // uv

          push2 (uvs, (float) i / tube_segments, (float) j / radial_segments);
        }
    }

  // generate indices
  for (j = 1; j <= tube_segments; j++)
    {
      for (i = 1; i <= radial_segments; i++)
        {
          // indices
          int a = (radial_segments + 1) * (j - 1) + (i - 1);
          int b = (radial_segments + 1) * j + (i - 1);
          int c = (radial_segments + 1) * j + i;
          int d = (radial_segments + 1) * (j - 1) + i;

          // faces
          push3i (index, a, b, d);
          push3i (index, b, c, d);
        }
    }

  add_indexv (geometry, index);
  add_positionv (geometry, positions);
  add_normalv (geometry, normals);
  add_uvv (geometry, uvs);

  return geometry;
}

typedef struct {
  graphene_vec3_t position;
  graphene_vec3_t normal;
} DecalVertex;

static void
push_decal_vertex (GArray *decal_vertices,
                   const graphene_matrix_t *matrix_world,
                   const graphene_matrix_t *object_to_projector_matrix,
                   DecalVertex v)
{
  graphene_vec4_t v4;

  /* Transform to projection space */
  graphene_vec4_init_from_vec3 (&v4, &v.position, 1.0);
  graphene_matrix_transform_vec4 (object_to_projector_matrix, &v4, &v4);
  graphene_vec4_get_xyz (&v4, &v.position);

  graphene_matrix_transform_vec3 (matrix_world, &v.normal, &v.normal);

  g_array_append_val (decal_vertices, v);
}

static GArray *
get_decal_vertices_from_geometry (GthreeGeometry *geometry,
                                  const graphene_matrix_t *matrix_world,
                                  const graphene_matrix_t *projector_matrix)
{
  GArray *decal_vertices = g_array_new (FALSE, TRUE, sizeof (DecalVertex));
  GthreeAttribute *position_attribute = gthree_geometry_get_position (geometry);
  GthreeAttribute *normal_attribute = gthree_geometry_get_normal (geometry);
  GthreeAttribute *index = gthree_geometry_get_index (geometry);
  graphene_matrix_t projector_matrix_inverse;
  graphene_matrix_t object_to_projector_matrix;
  int i;

  graphene_matrix_inverse (projector_matrix, &projector_matrix_inverse);

  // transform the vertex to world space, then to projector space
  graphene_matrix_multiply (matrix_world, &projector_matrix_inverse, &object_to_projector_matrix);

  if (index != NULL)
    {
      // indexed geometry
      int count = gthree_attribute_get_count (index);

      for (i = 0; i < count; i++)
        {
          int idx = gthree_attribute_get_uint (index, i);
          DecalVertex v = { 0 };

          gthree_attribute_get_vec3 (position_attribute, idx, &v.position);
          if (normal_attribute)
            gthree_attribute_get_vec3 (normal_attribute, idx, &v.normal);

          push_decal_vertex (decal_vertices, matrix_world, &object_to_projector_matrix, v);
        }
    }
  else
    {
      // non-indexed geometry
      int count = gthree_attribute_get_count (position_attribute);
      int idx;

      for (idx = 0; idx < count; idx++)
        {
          DecalVertex v = { 0 };

          gthree_attribute_get_vec3 (position_attribute, idx, &v.position);
          if (normal_attribute)
            gthree_attribute_get_vec3 (normal_attribute, idx, &v.normal);

          push_decal_vertex (decal_vertices, matrix_world, &object_to_projector_matrix, v);
        }
    }

  return decal_vertices;
}

static DecalVertex
clip (const DecalVertex *v0, const DecalVertex *v1, const graphene_vec3_t *plane, float s)
{
  DecalVertex v;

  float d0 = graphene_vec3_dot (&v0->position, plane) - s;
  float d1 = graphene_vec3_dot (&v1->position, plane) - s;

  float s0 = d0 / (d0 - d1);

  graphene_vec3_interpolate (&v0->position, &v1->position, s0, &v.position);
  graphene_vec3_interpolate (&v0->normal, &v1->normal, s0, &v.normal);

  return v;
}

static void
clip_geometry (GArray *in,
               GArray *out,
               const graphene_vec3_t *size,
               float plane_x,
               float plane_y,
               float plane_z)
{
  graphene_vec3_t plane;
  int i;

  graphene_vec3_init (&plane, plane_x, plane_y, plane_z);
  g_array_set_size (out, 0);

  float s = 0.5 * fabsf (graphene_vec3_dot (size, &plane));

  for (i = 0; i < in->len; i += 3)
    {
      int total = 0;
      DecalVertex nV1, nV2, nV3, nV4;

      float d1 = graphene_vec3_dot (&g_array_index (in, DecalVertex, i + 0).position, &plane) - s;
      float d2 = graphene_vec3_dot (&g_array_index (in, DecalVertex, i + 1).position, &plane) - s;
      float d3 = graphene_vec3_dot (&g_array_index (in, DecalVertex, i + 2).position, &plane) - s;

      gboolean v1Out = d1 > 0;
      gboolean v2Out = d2 > 0;
      gboolean v3Out = d3 > 0;

      // calculate, how many vertices of the face lie outside of the clipping plane
      total = (v1Out ? 1 : 0) + (v2Out ? 1 : 0) + (v3Out ? 1 : 0);
      switch (total)
        {
        case 0:
          // the entire face lies inside of the plane, no clipping needed

          g_array_append_val (out, g_array_index (in, DecalVertex, i));
          g_array_append_val (out, g_array_index (in, DecalVertex, i + 1));
          g_array_append_val (out, g_array_index (in, DecalVertex, i + 2));
          break;

        case 1:
          // one vertex lies outside of the plane, perform clipping

          if (v1Out)
            {
              nV1 = g_array_index (in, DecalVertex, i + 1);
              nV2 = g_array_index (in, DecalVertex, i + 2);
              nV3 = clip (&g_array_index (in, DecalVertex, i), &nV1, &plane, s);
              nV4 = clip (&g_array_index (in, DecalVertex, i), &nV2, &plane, s);
            }

          if (v2Out)
            {
              nV1 = g_array_index (in, DecalVertex, i);
              nV2 = g_array_index (in, DecalVertex, i + 2);
              nV3 = clip (&g_array_index (in, DecalVertex, i + 1), &nV1, &plane, s);
              nV4 = clip (&g_array_index (in, DecalVertex, i + 1), &nV2, &plane, s);

              g_array_append_val (out, nV3);
              g_array_append_val (out, nV2);
              g_array_append_val (out, nV1);

              g_array_append_val (out, nV2);
              g_array_append_val (out, nV3);
              g_array_append_val (out, nV4);
              break;
            }

          if (v3Out)
            {
              nV1 = g_array_index (in, DecalVertex, i);
              nV2 = g_array_index (in, DecalVertex, i + 1);
              nV3 = clip (&g_array_index (in, DecalVertex, i + 2), &nV1, &plane, s);
              nV4 = clip (&g_array_index (in, DecalVertex, i + 2), &nV2, &plane, s);
            }

          g_array_append_val (out, nV1);
          g_array_append_val (out, nV2);
          g_array_append_val (out, nV3);

          g_array_append_val (out, nV4);
          g_array_append_val (out, nV3);
          g_array_append_val (out, nV2);

          break;

        case 2:
          // two vertices lies outside of the plane, perform clipping
          if (!v1Out)
            {
              nV1 = g_array_index (in, DecalVertex, i);
              nV2 = clip (&nV1, &g_array_index (in, DecalVertex, i + 1), &plane, s);
              nV3 = clip (&nV1, &g_array_index (in, DecalVertex, i + 2), &plane, s);
            }

          if (!v2Out)
            {
              nV1 = g_array_index (in, DecalVertex, i + 1);
              nV2 = clip (&nV1, &g_array_index (in, DecalVertex, i + 2), &plane, s);
              nV3 = clip (&nV1, &g_array_index (in, DecalVertex, i), &plane, s);
            }

          if (!v3Out)
            {
              nV1 = g_array_index (in, DecalVertex, i + 2);
              nV2 = clip (&nV1, &g_array_index (in, DecalVertex, i), &plane, s);
              nV3 = clip (&nV1, &g_array_index (in, DecalVertex, i + 1), &plane, s);
            }

          g_array_append_val (out, nV1);
          g_array_append_val (out, nV2);
          g_array_append_val (out, nV3);
          break;

        case 3:
          // the entire face lies outside of the plane, so let's discard the corresponding vertices
          break;
        }
    }
}

/**
 * gthree_geometry_new_decal:
 *
 * Returns: (transfer full):
 */
GthreeGeometry *
gthree_geometry_new_decal (GthreeGeometry *original_geometry,
                           const graphene_matrix_t *matrix_world,
                           const graphene_vec3_t *position,
                           const graphene_quaternion_t *orientation,
                           const graphene_vec3_t *size)
{
  GthreeGeometry *geometry;
  g_autoptr(GArray) decal_vertices = NULL;
  g_autoptr(GArray) decal_vertices2 = NULL;
  graphene_matrix_t projector_matrix;
  graphene_point3d_t p3d;
  g_autoptr(GthreeAttribute) a_position = NULL;
  g_autoptr(GthreeAttribute) a_normal = NULL;
  g_autoptr(GthreeAttribute) a_uv = NULL;
  int len;

  graphene_matrix_init_identity (&projector_matrix);
  graphene_matrix_rotate_quaternion (&projector_matrix, orientation);
  graphene_matrix_translate (&projector_matrix, graphene_point3d_init_from_vec3 (&p3d, position));

  // first, create an array of 'DecalVertex'
  // three consecutive 'DecalVertex' represent a single face
  //
  // this data structure will be later used to perform the clipping
  decal_vertices =
      get_decal_vertices_from_geometry (original_geometry, matrix_world, &projector_matrix);

  // second, clip the geometry so that it doesn't extend out from the projector
  // We swap between the two arrays to avoid reallocating
  decal_vertices2 = g_array_new (FALSE, TRUE, sizeof (DecalVertex));

  clip_geometry (decal_vertices, decal_vertices2, size, 1, 0, 0);
  clip_geometry (decal_vertices2, decal_vertices, size, -1, 0, 0);
  clip_geometry (decal_vertices, decal_vertices2, size, 0, 1, 0);
  clip_geometry (decal_vertices2, decal_vertices, size, 0, -1, 0);
  clip_geometry (decal_vertices, decal_vertices2, size, 0, 0, 1);
  clip_geometry (decal_vertices2, decal_vertices, size, 0, 0, -1);

  // third, generate final vertices, normals and uvs
  geometry = gthree_geometry_new ();

  len = decal_vertices->len;
  a_position = gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_FLOAT, len, 3, FALSE);
  gthree_geometry_add_attribute (geometry, "position", a_position);

  if (gthree_geometry_get_normal (original_geometry) != NULL)
    {
      a_normal = gthree_attribute_new ("normal", GTHREE_ATTRIBUTE_TYPE_FLOAT, len, 3, FALSE);
      gthree_geometry_add_attribute (geometry, "normal", a_normal);
    }

  a_uv = gthree_attribute_new ("uv", GTHREE_ATTRIBUTE_TYPE_FLOAT, len, 2, FALSE);
  gthree_geometry_add_attribute (geometry, "uv", a_uv);

  for (int i = 0; i < decal_vertices->len; i++)
    {
      const DecalVertex *decalVertex = &g_array_index (decal_vertices, DecalVertex, i);
      graphene_vec4_t v4;
      graphene_vec3_t world;

      // create texture coordinates (we are still in projector space)
      gthree_attribute_set_xy (
          a_uv, i,
          0.5 + (graphene_vec3_get_x (&decalVertex->position) / graphene_vec3_get_x (size)),
          0.5 + (graphene_vec3_get_y (&decalVertex->position) / graphene_vec3_get_y (size)));

      // transform the vertex back to world space
      graphene_vec4_init_from_vec3 (&v4, &decalVertex->position, 1.0);
      graphene_matrix_transform_vec4 (&projector_matrix, &v4, &v4);
      graphene_vec4_get_xyz (&v4, &world);

      // now create vertex and normal buffer data
      gthree_attribute_set_vec3 (a_position, i, &world);
      if (a_normal)
        gthree_attribute_set_vec3 (a_normal, i, &decalVertex->normal);
    }

  return geometry;
}

GthreeGeometry *
gthree_geometry_new_decal_from_mesh (GthreeMesh *mesh,
                                     const graphene_vec3_t *position,
                                     const graphene_quaternion_t *orientation,
                                     const graphene_vec3_t *size)
{
  return gthree_geometry_new_decal (gthree_mesh_get_geometry (mesh),
                                    gthree_object_get_world_matrix (GTHREE_OBJECT (mesh)), position,
                                    orientation, size);
}
