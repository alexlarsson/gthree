#include <math.h>

#include "gthreeprimitives.h"
#include "gthreeattribute.h"

struct _GthreeShape {
  GPtrArray *rings;
};

G_DEFINE_BOXED_TYPE (GthreeShape, gthree_shape, gthree_shape_copy, gthree_shape_free)

static double
oriented_area (const graphene_point_t *a, const graphene_point_t *b, const graphene_point_t *c)
{
  return ((double) b->x - a->x) * ((double) c->y - a->y) -
         ((double) b->y - a->y) * ((double) c->x - a->x);
}

static gboolean
points_equal (const graphene_point_t *a, const graphene_point_t *b)
{
  return a->x == b->x && a->y == b->y;
}

static GArray *
new_contour (const graphene_point_t *points, int n_points, gboolean clockwise)
{
  g_return_val_if_fail (points != NULL && n_points >= 3, NULL);

  g_autoptr(GArray) ring = g_array_sized_new (FALSE, FALSE, sizeof (graphene_point_t), n_points);
  for (int i = 0; i < n_points; i++)
    {
      g_return_val_if_fail (isfinite (points[i].x) && isfinite (points[i].y), NULL);
      if (i == 0 || !points_equal (&points[i], &points[i - 1]))
        g_array_append_val (ring, points[i]);
    }
  if (ring->len > 1 && points_equal (&g_array_index (ring, graphene_point_t, 0),
                                     &g_array_index (ring, graphene_point_t, ring->len - 1)))
    g_array_set_size (ring, ring->len - 1);

  g_return_val_if_fail (ring->len >= 3, NULL);
  graphene_point_t *vertices = (graphene_point_t *) ring->data;
  double area = 0;
  for (guint i = 1; i < ring->len - 1; i++)
    area += oriented_area (&vertices[0], &vertices[i], &vertices[i + 1]);

  g_return_val_if_fail (area != 0, NULL);
  if ((area < 0) != clockwise)
    for (guint i = 0; i < ring->len / 2; i++)
      {
        guint j = ring->len - 1 - i;
        graphene_point_t swap = vertices[i];
        vertices[i] = vertices[j];
        vertices[j] = swap;
      }

  return g_steal_pointer (&ring);
}

/**
 * gthree_shape_new:
 * @points: (array length=n_points): ordered samples of a simple outer contour
 * @n_points: number of points in the contour
 *
 * The contour may be concave and may use either winding. The closing point
 * is optional. Curved boundaries can be supplied as sampled points.
 *
 * Returns: (transfer full) (nullable): a shape with no holes
 */
GthreeShape *
gthree_shape_new (const graphene_point_t *points, int n_points)
{
  GArray *outer = new_contour (points, n_points, FALSE);
  if (!outer)
    return NULL;

  GthreeShape *shape = g_new (GthreeShape, 1);
  shape->rings = g_ptr_array_new_with_free_func ((GDestroyNotify) g_array_unref);
  g_ptr_array_add (shape->rings, outer);
  return shape;
}

GthreeShape *
gthree_shape_copy (const GthreeShape *shape)
{
  GthreeShape *copy = g_new (GthreeShape, 1);
  copy->rings = g_ptr_array_new_with_free_func ((GDestroyNotify) g_array_unref);
  for (guint i = 0; i < shape->rings->len; i++)
    g_ptr_array_add (copy->rings, g_array_ref (g_ptr_array_index (shape->rings, i)));
  return copy;
}

void
gthree_shape_free (GthreeShape *shape)
{
  g_ptr_array_unref (shape->rings);
  g_free (shape);
}

/**
 * gthree_shape_add_hole:
 * @shape: a shape
 * @points: (array length=n_points): ordered samples of a simple hole boundary
 * @n_points: number of points in the boundary
 *
 * The hole must be inside the outer contour and disjoint from other holes.
 * The boundary may use either winding.
 *
 * Returns: whether the boundary was added
 */
gboolean
gthree_shape_add_hole (GthreeShape *shape, const graphene_point_t *points, int n_points)
{
  g_return_val_if_fail (shape != NULL, FALSE);

  GArray *ring = new_contour (points, n_points, TRUE);
  if (!ring)
    return FALSE;

  g_ptr_array_add (shape->rings, ring);
  return TRUE;
}

typedef struct {
  guint start;
  guint count;
  guint rightmost;
} Contour;

static void
flatten_shape (const GthreeShape *shape, GArray *points, GArray *contours)
{
  for (guint i = 0; i < shape->rings->len; i++)
    {
      GArray *ring = g_ptr_array_index (shape->rings, i);
      const graphene_point_t *p = (const graphene_point_t *) ring->data;
      Contour contour = { .start = points->len, .count = ring->len };
      for (guint j = 1; j < ring->len; j++)
        if (p[j].x > p[contour.rightmost].x ||
            (p[j].x == p[contour.rightmost].x && p[j].y < p[contour.rightmost].y))
          contour.rightmost = j;
      g_array_append_vals (points, p, ring->len);
      g_array_append_val (contours, contour);
    }
}

static int
compare_holes (gconstpointer a, gconstpointer b, gpointer data)
{
  const graphene_point_t *points = data;
  const Contour *first = a, *second = b;
  if (first->start == 0 || second->start == 0)
    return (first->start != 0) - (second->start != 0);
  const graphene_point_t *p = &points[first->start + first->rightmost];
  const graphene_point_t *q = &points[second->start + second->rightmost];

  if (p->x != q->x)
    return p->x > q->x ? -1 : 1;
  return (p->y > q->y) - (p->y < q->y);
}

static gboolean
contains_point (const graphene_point_t *points, guint count, double x, double y)
{
  gboolean inside = FALSE;
  for (guint i = 0, j = count - 1; i < count; j = i++)
    {
      const graphene_point_t *a = &points[j], *b = &points[i];
      if ((a->y > y) != (b->y > y) &&
          x < a->x + ((double) b->x - a->x) * (y - a->y) / ((double) b->y - a->y))
        inside = !inside;
    }
  return inside;
}

static gboolean
between (const graphene_point_t *a, const graphene_point_t *b, const graphene_point_t *p)
{
  return p->x >= MIN (a->x, b->x) && p->x <= MAX (a->x, b->x) && p->y >= MIN (a->y, b->y) &&
         p->y <= MAX (a->y, b->y);
}

static gboolean
segments_cross (const graphene_point_t *a,
                const graphene_point_t *b,
                const graphene_point_t *c,
                const graphene_point_t *d)
{
  double ac = oriented_area (a, b, c), ad = oriented_area (a, b, d);
  double ca = oriented_area (c, d, a), cb = oriented_area (c, d, b);
  if (ac == 0 && between (a, b, c) && !points_equal (a, c) && !points_equal (b, c))
    return TRUE;
  if (ad == 0 && between (a, b, d) && !points_equal (a, d) && !points_equal (b, d))
    return TRUE;
  return ((ac > 0 && ad < 0) || (ac < 0 && ad > 0)) && ((ca > 0 && cb < 0) || (ca < 0 && cb > 0));
}

static gboolean
bridge_visible (const graphene_point_t *points,
                const Contour *contours,
                guint n_contours,
                GArray *polygon,
                guint a,
                guint b)
{
  const graphene_point_t *p = &points[a], *q = &points[b];
  double x = ((double) p->x + q->x) / 2;
  double y = ((double) p->y + q->y) / 2;

  if (!contains_point (points, contours[0].count, x, y))
    return FALSE;
  for (guint i = 1; i < n_contours; i++)
    {
      const graphene_point_t *ring = &points[contours[i].start];
      if (contains_point (ring, contours[i].count, x, y))
        return FALSE;
      for (guint j = 0, k = contours[i].count - 1; j < contours[i].count; k = j++)
        if (segments_cross (p, q, &ring[k], &ring[j]))
          return FALSE;
    }

  for (guint j = 0, k = polygon->len - 1; j < polygon->len; k = j++)
    if (segments_cross (p, q, &points[g_array_index (polygon, guint, k)],
                        &points[g_array_index (polygon, guint, j)]))
      return FALSE;

  return TRUE;
}

typedef struct {
  guint vertex;
  guint prev;
  guint next;
} Ear;

static gboolean
is_ear (const graphene_point_t *points, const Ear *nodes, guint i)
{
  guint prev = nodes[i].prev, next = nodes[i].next;
  const graphene_point_t *a = &points[nodes[prev].vertex];
  const graphene_point_t *b = &points[nodes[i].vertex];
  const graphene_point_t *c = &points[nodes[next].vertex];

  if (oriented_area (a, b, c) <= 0)
    return FALSE;

  for (guint j = nodes[next].next; j != prev; j = nodes[j].next)
    {
      guint v = nodes[j].vertex;
      const graphene_point_t *p = &points[v];
      if (v != nodes[prev].vertex && v != nodes[i].vertex && v != nodes[next].vertex &&
          oriented_area (a, b, p) >= 0 && oriented_area (b, c, p) >= 0 &&
          oriented_area (c, a, p) >= 0)
        return FALSE;
    }
  return TRUE;
}

static gboolean
clip_polygon (const graphene_point_t *points, GArray *polygon, GArray *triangles)
{
  g_autofree Ear *nodes = g_new (Ear, polygon->len);
  for (guint i = 0; i < polygon->len; i++)
    nodes[i] = (Ear){ g_array_index (polygon, guint, i), i == 0 ? polygon->len - 1 : i - 1,
                      (i + 1) % polygon->len };

  guint i = 0, remaining = polygon->len, scanned = 0;
  while (remaining > 2)
    {
      guint prev = nodes[i].prev, next = nodes[i].next;
      guint triangle[] = { nodes[prev].vertex, nodes[i].vertex, nodes[next].vertex };
      if (is_ear (points, nodes, i))
        g_array_append_vals (triangles, triangle, G_N_ELEMENTS (triangle));
      else if (oriented_area (&points[triangle[0]], &points[triangle[1]], &points[triangle[2]]) !=
                   0 ||
               !between (&points[triangle[0]], &points[triangle[2]], &points[triangle[1]]))
        {
          if (++scanned == remaining)
            return FALSE;
          i = next;
          continue;
        }

      nodes[prev].next = next;
      nodes[next].prev = prev;
      remaining--;
      scanned = 0;
      i = next;
    }

  return TRUE;
}

static gboolean
triangulate (const graphene_point_t *points, GArray *contours, GArray *triangles)
{
  g_autoptr(GArray) sorted = g_array_sized_new (FALSE, FALSE, sizeof (Contour), contours->len);
  g_array_append_vals (sorted, contours->data, contours->len);
  g_array_sort_with_data (sorted, compare_holes, (gpointer) points);
  const Contour *rings = (const Contour *) sorted->data;
  g_autoptr(GArray) polygon = g_array_sized_new (FALSE, FALSE, sizeof (guint), rings[0].count);
  for (guint i = 0; i < rings[0].count; i++)
    g_array_append_val (polygon, i);

  /* Join each hole to a visible boundary vertex with a pair of opposite edges. */
  for (guint i = 1; i < contours->len; i++)
    {
      const Contour *ring = &rings[i];
      guint h = ring->start + ring->rightmost;
      const graphene_point_t *hole = &points[h];
      guint bridge = G_MAXUINT;
      double best_distance = INFINITY;
      for (guint j = 0; j < polygon->len; j++)
        {
          guint v = g_array_index (polygon, guint, j);
          guint prev = g_array_index (polygon, guint, j == 0 ? polygon->len - 1 : j - 1);
          guint next = g_array_index (polygon, guint, (j + 1) % polygon->len);
          gboolean left_in = oriented_area (&points[prev], &points[v], hole) >= 0;
          gboolean right_in = oriented_area (&points[v], &points[next], hole) >= 0;
          gboolean convex = oriented_area (&points[prev], &points[v], &points[next]) > 0;
          if (convex ? !(left_in && right_in) : !(left_in || right_in))
            continue;

          double dx = (double) points[v].x - hole->x, dy = (double) points[v].y - hole->y;
          double distance = dx * dx + dy * dy;
          if (dx >= 0 && distance < best_distance && distance > 0 &&
              bridge_visible (points, rings, contours->len, polygon, h, v))
            {
              bridge = j;
              best_distance = distance;
            }
        }
      if (bridge == G_MAXUINT)
        return FALSE;

      g_autofree guint *splice = g_new (guint, ring->count + 2);
      for (guint j = 0; j <= ring->count; j++)
        splice[j] = ring->start + (ring->rightmost + j) % ring->count;
      splice[ring->count + 1] = g_array_index (polygon, guint, bridge);
      g_array_insert_vals (polygon, bridge + 1, splice, ring->count + 2);
    }

  return clip_polygon (points, polygon, triangles);
}

static void
add_attribute (GthreeGeometry *geometry, const char *name, GArray *values, guint size)
{
  g_autoptr(GthreeAttribute) attribute = gthree_attribute_new_from_float (
      name, (float *) values->data, values->len / size, size);
  gthree_geometry_add_attribute (geometry, name, attribute);
}

typedef struct {
  GArray *positions;
  GArray *uvs;
} MeshData;

static void
add_vertex (MeshData *mesh, const graphene_vec3_t *p, float u, float v)
{
  float xyz[3];
  graphene_vec3_to_float (p, xyz);
  const float uv[] = { u, v };
  g_array_append_vals (mesh->positions, xyz, G_N_ELEMENTS (xyz));
  g_array_append_vals (mesh->uvs, uv, G_N_ELEMENTS (uv));
}

/**
 * gthree_geometry_new_shape_full:
 * @shapes: (array length=n_shapes): shapes to tessellate
 * @n_shapes: number of shapes
 *
 * Fills each shape in the XY plane. For multiple shapes, each shape gets a
 * material group with its index in @shapes as the material index.
 *
 * Returns: (transfer full) (nullable): the filled shapes
 */
GthreeGeometry *
gthree_geometry_new_shape_full (GthreeShape *const *shapes, int n_shapes)
{
  g_return_val_if_fail (shapes != NULL && n_shapes > 0, NULL);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GArray) positions = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) uvs = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) normals = g_array_new (FALSE, FALSE, sizeof (float));
  g_autoptr(GArray) indices = g_array_new (FALSE, FALSE, sizeof (guint32));
  MeshData mesh = { positions, uvs };

  for (int i = 0; i < n_shapes; i++)
    {
      g_return_val_if_fail (shapes[i] != NULL, NULL);
      g_autoptr(GArray) points = g_array_new (FALSE, FALSE, sizeof (graphene_point_t));
      g_autoptr(GArray) contours = g_array_new (FALSE, FALSE, sizeof (Contour));
      g_autoptr(GArray) triangles = g_array_new (FALSE, FALSE, sizeof (guint));
      flatten_shape (shapes[i], points, contours);
      if (!triangulate ((const graphene_point_t *) points->data, contours, triangles))
        return NULL;

      guint base = positions->len / 3;
      guint start = indices->len;
      g_return_val_if_fail (
          points->len <= G_MAXINT / 3 - base && triangles->len <= G_MAXINT - start, NULL);
      for (guint j = 0; j < points->len; j++)
        {
          const graphene_point_t *point = &g_array_index (points, graphene_point_t, j);
          graphene_vec3_t p;
          const float normal[] = { 0, 0, 1 };
          graphene_vec3_init (&p, point->x, point->y, 0);
          add_vertex (&mesh, &p, point->x, point->y);
          g_array_append_vals (normals, normal, G_N_ELEMENTS (normal));
        }
      for (guint j = 0; j < triangles->len; j++)
        {
          guint32 v = base + g_array_index (triangles, guint, j);
          g_array_append_val (indices, v);
        }

      if (n_shapes > 1)
        gthree_geometry_add_group (geometry, start, indices->len - start, i);
    }

  g_autoptr(GthreeAttribute) index = gthree_attribute_new_from_uint32 (
      "index", (guint32 *) indices->data, indices->len, 1);
  gthree_geometry_set_index (geometry, index);
  add_attribute (geometry, "position", positions, 3);
  add_attribute (geometry, "normal", normals, 3);
  add_attribute (geometry, "uv", uvs, 2);
  return g_steal_pointer (&geometry);
}

/**
 * gthree_geometry_new_shape:
 * @shape: a shape to tessellate
 *
 * Returns: (transfer full) (nullable): the filled shape in the XY plane
 */
GthreeGeometry *
gthree_geometry_new_shape (GthreeShape *shape)
{
  return gthree_geometry_new_shape_full (&shape, 1);
}
