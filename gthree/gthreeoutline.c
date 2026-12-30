#include <math.h>

#include "gthreeprimitives.h"
#include "gthreeattribute.h"

typedef struct {
  double x, y, z;
} VertexKey;

typedef struct {
  guint a, b;
  graphene_vec3_t normal;
  gboolean shared;
  gboolean visible;
} Edge;

static guint
vertex_hash (gconstpointer data)
{
  const VertexKey *key = data;
  guint64 bits[3];
  memcpy (&bits[0], &key->x, sizeof (double));
  memcpy (&bits[1], &key->y, sizeof (double));
  memcpy (&bits[2], &key->z, sizeof (double));
  guint hash = 0;
  for (guint i = 0; i < G_N_ELEMENTS (bits); i++)
    hash = 31 * hash + (guint) (bits[i] ^ (bits[i] >> 32));
  return hash;
}

static gboolean
vertex_equal (gconstpointer a, gconstpointer b)
{
  const VertexKey *v = a;
  const VertexKey *w = b;
  return v->x == w->x && v->y == w->y && v->z == w->z;
}

static double
vertex_coordinate (float value, gboolean weld)
{
  double result = weld ? floor ((double) value * 10000 + 0.5) : value;
  return result == 0 ? 0 : result;
}

static guint
edge_hash (gconstpointer data)
{
  const Edge *edge = data;
  return edge->a * 31 + edge->b;
}

static gboolean
edge_equal (gconstpointer a, gconstpointer b)
{
  const Edge *e = a;
  const Edge *f = b;
  return e->a == f->a && e->b == f->b;
}

static void
collect_edges (GthreeAttribute *position,
               GthreeAttribute *index,
               const guint *vertex_ids,
               int start,
               int end,
               gboolean wireframe,
               float cutoff,
               GHashTable *lookup,
               GPtrArray *edges)
{
  int n_vertices = gthree_attribute_get_count (position);

  for (int i = start; i <= end - 3; i += 3)
    {
      guint vertices[3];
      gboolean valid = TRUE;
      for (int j = 0; j < 3; j++)
        {
          guint v = index ? gthree_attribute_get_uint (index, i + j) : (guint) (i + j);
          if (v >= n_vertices)
            {
              valid = FALSE;
              break;
            }
          vertices[j] = v;
        }
      if (!valid)
        continue;

      guint ids[] = { vertex_ids[vertices[0]], vertex_ids[vertices[1]], vertex_ids[vertices[2]] };
      graphene_vec3_t normal;
      if (!wireframe)
        {
          if (ids[0] == ids[1] || ids[1] == ids[2] || ids[2] == ids[0])
            continue;

          graphene_vec3_t a, b, c;
          gthree_attribute_get_vec3 (position, vertices[0], &a);
          gthree_attribute_get_vec3 (position, vertices[1], &b);
          gthree_attribute_get_vec3 (position, vertices[2], &c);
          graphene_vec3_subtract (&b, &a, &b);
          graphene_vec3_subtract (&c, &a, &c);
          graphene_vec3_cross (&b, &c, &normal);
          if (!(graphene_vec3_length (&normal) > 0))
            continue;
          graphene_vec3_normalize (&normal, &normal);
        }

      for (int j = 0; j < 3; j++)
        {
          guint a = ids[j], b = ids[(j + 1) % 3];
          if (a == b)
            continue;

          Edge key = { .a = MIN (a, b), .b = MAX (a, b) };
          Edge *edge = g_hash_table_lookup (lookup, &key);
          if (edge == NULL)
            {
              edge = g_new (Edge, 1);
              *edge = key;
              edge->visible = wireframe;
              if (!wireframe)
                edge->normal = normal;
              g_hash_table_add (lookup, edge);
              g_ptr_array_add (edges, edge);
            }
          else if (!wireframe)
            {
              edge->shared = TRUE;
              float dot = graphene_vec3_dot (&edge->normal, &normal);
              edge->visible |= MIN (dot, 1) <= cutoff;
            }
        }
    }
}

static GthreeGeometry *
build_outline (GthreeGeometry *source, gboolean wireframe, float threshold)
{
  GthreeAttribute *position = gthree_geometry_get_position (source);
  GthreeAttribute *index = gthree_geometry_get_index (source);
  g_autoptr(GArray) lines = g_array_new (FALSE, FALSE, sizeof (float));
  GthreeGeometry *geometry = gthree_geometry_new ();

  if (position != NULL)
    {
      int n_vertices = gthree_attribute_get_count (position);
      g_autofree VertexKey *keys = g_new (VertexKey, n_vertices);
      g_autofree guint *vertex_ids = g_new (guint, n_vertices);
      g_autoptr(GHashTable) vertices = g_hash_table_new (vertex_hash, vertex_equal);
      g_autoptr(GHashTable) lookup = g_hash_table_new (edge_hash, edge_equal);
      g_autoptr(GPtrArray) edges = g_ptr_array_new_with_free_func (g_free);
      float cutoff = cos (threshold * G_PI / 180.0);

      for (int i = 0; i < n_vertices; i++)
        {
          graphene_point3d_t point;
          gthree_attribute_get_point3d (position, i, &point);
          keys[i] = (VertexKey){ vertex_coordinate (point.x, !wireframe),
                                 vertex_coordinate (point.y, !wireframe),
                                 vertex_coordinate (point.z, !wireframe) };
          gpointer existing = g_hash_table_lookup (vertices, &keys[i]);
          vertex_ids[i] = existing ? GPOINTER_TO_UINT (existing) - 1 : (guint) i;
          if (!existing)
            g_hash_table_insert (vertices, &keys[i], GUINT_TO_POINTER (i + 1));
        }

      int count = index ? gthree_attribute_get_count (index) : n_vertices;
      int n_groups = wireframe && index ? gthree_geometry_get_n_groups (source) : 0;
      if (n_groups == 0)
        collect_edges (position, index, vertex_ids, 0, count, wireframe, cutoff, lookup, edges);
      else
        for (int i = 0; i < n_groups; i++)
          {
            GthreeGeometryGroup *group = gthree_geometry_get_group (source, i);
            int start = CLAMP (group->start, 0, count);
            int end = start + CLAMP (group->count, 0, count - start);
            collect_edges (position, index, vertex_ids, start, end, wireframe, cutoff, lookup,
                           edges);
          }

      for (guint i = 0; i < edges->len; i++)
        {
          const Edge *edge = g_ptr_array_index (edges, i);
          if (edge->visible || !edge->shared)
            {
              graphene_point3d_t a, b;
              gthree_attribute_get_point3d (position, edge->a, &a);
              gthree_attribute_get_point3d (position, edge->b, &b);
              const float segment[] = { a.x, a.y, a.z, b.x, b.y, b.z };
              g_array_append_vals (lines, segment, G_N_ELEMENTS (segment));
            }
        }
    }

  g_autoptr(GthreeAttribute) attribute = gthree_attribute_new_from_float (
      "position", (float *) lines->data, lines->len / 3, 3);
  gthree_geometry_add_attribute (geometry, "position", attribute);
  return geometry;
}

/**
 * gthree_geometry_new_edges:
 * @source: a triangle mesh geometry
 * @threshold_angle: minimum angle, in degrees, between adjacent face normals
 *
 * Extracts boundary lines and creases from a triangle mesh. Render the result
 * with #GthreeLineSegments.
 *
 * Returns: (transfer full): the edge lines
 */
GthreeGeometry *
gthree_geometry_new_edges (GthreeGeometry *source, float threshold_angle)
{
  g_return_val_if_fail (GTHREE_IS_GEOMETRY (source), NULL);
  g_return_val_if_fail (isfinite (threshold_angle), NULL);
  return build_outline (source, FALSE, CLAMP (threshold_angle, 0, 180));
}

/**
 * gthree_geometry_new_wireframe:
 * @source: a triangle mesh geometry
 *
 * Extracts unique triangle edges for rendering with #GthreeLineSegments.
 *
 * Returns: (transfer full): the wireframe lines
 */
GthreeGeometry *
gthree_geometry_new_wireframe (GthreeGeometry *source)
{
  g_return_val_if_fail (GTHREE_IS_GEOMETRY (source), NULL);
  return build_outline (source, TRUE, 0);
}
