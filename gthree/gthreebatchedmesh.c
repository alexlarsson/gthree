#include <math.h>
#include <gio/gio.h>
#include <epoxy/gl.h>

#include "gthreebatchedmeshprivate.h"
#include "gthreecamera.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"
#include "gthreeraycaster.h"

/**
 * GthreeBatchedMesh:
 *
 * A mesh that draws independently transformed triangle geometries with one
 * shared material. Geometry and instance IDs are reusable after deletion.
 */

typedef struct {
  int vertex_start;
  int reserved_vertices;
  int index_start;
  int reserved_indices;
  int index_count;
  graphene_box_t box;
  graphene_sphere_t sphere;
} BatchGeometry;

typedef struct {
  float matrix[16];
  float color[4];
  int geometry_id;
  gboolean visible;
  gboolean mirrored;
} BatchInstance;

typedef struct {
  int instance_id;
  float depth;
} BatchDraw;

typedef struct {
  GArray *geometries;
  GArray *instances;
  GArray *free_geometries;
  GArray *free_instances;
  GArray *draws;
  int max_instances;
  int max_vertices;
  int max_indices;
  int used_vertices;
  int used_indices;
  int instance_count;
  graphene_sphere_t bounds;
  gboolean bounds_dirty;
  gboolean has_bounds;
  gboolean per_object_frustum_culled;
  gboolean sort_objects;

  GthreeRawTexture *draw_texture;
  int draw_texture_width;
  int draw_texture_height;
  GArray *draw_counts;
  GArray *draw_offsets;
} GthreeBatchedMeshPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeBatchedMesh, gthree_batched_mesh, GTHREE_TYPE_MESH)

static BatchGeometry *
get_geometry (GthreeBatchedMeshPrivate *priv, int id)
{
  if (id < 0 || (guint) id >= priv->geometries->len)
    return NULL;

  BatchGeometry *geometry = &g_array_index (priv->geometries, BatchGeometry, id);
  return geometry->reserved_vertices > 0 ? geometry : NULL;
}

static BatchInstance *
get_instance (GthreeBatchedMeshPrivate *priv, int id)
{
  if (id < 0 || (guint) id >= priv->instances->len)
    return NULL;

  BatchInstance *instance = &g_array_index (priv->instances, BatchInstance, id);
  return instance->geometry_id >= 0 ? instance : NULL;
}

static void
gthree_batched_mesh_init (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  priv->geometries = g_array_new (FALSE, FALSE, sizeof (BatchGeometry));
  priv->instances = g_array_new (FALSE, FALSE, sizeof (BatchInstance));
  priv->free_geometries = g_array_new (FALSE, FALSE, sizeof (int));
  priv->free_instances = g_array_new (FALSE, FALSE, sizeof (int));
  priv->draws = g_array_new (FALSE, FALSE, sizeof (BatchDraw));
  priv->draw_counts = g_array_new (FALSE, FALSE, sizeof (GLsizei));
  priv->draw_offsets = g_array_new (FALSE, FALSE, sizeof (gpointer));
  priv->per_object_frustum_culled = TRUE;
  priv->sort_objects = TRUE;
  priv->bounds_dirty = TRUE;
}

static void
gthree_batched_mesh_finalize (GObject *object)
{
  GthreeBatchedMeshPrivate *priv =
      gthree_batched_mesh_get_instance_private (GTHREE_BATCHED_MESH (object));
  g_array_unref (priv->geometries);
  g_array_unref (priv->instances);
  g_array_unref (priv->free_geometries);
  g_array_unref (priv->free_instances);
  g_array_unref (priv->draws);
  g_array_unref (priv->draw_counts);
  g_array_unref (priv->draw_offsets);
  g_clear_object (&priv->draw_texture);
  G_OBJECT_CLASS (gthree_batched_mesh_parent_class)->finalize (object);
}

const graphene_sphere_t *
gthree_batched_mesh_get_bounding_sphere (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  if (priv->bounds_dirty)
    {
      graphene_box_t bounds = *graphene_box_empty ();
      priv->has_bounds = FALSE;
      for (guint id = 0; id < priv->instances->len; id++)
        {
          BatchInstance *instance = get_instance (priv, id);
          if (!instance || !instance->visible)
            continue;

          BatchGeometry *range = get_geometry (priv, instance->geometry_id);
          graphene_matrix_t matrix;
          graphene_box_t box;
          graphene_matrix_init_from_float (&matrix, instance->matrix);
          graphene_matrix_transform_box (&matrix, &range->box, &box);
          graphene_box_union (&bounds, &box, &bounds);
          priv->has_bounds = TRUE;
        }
      if (priv->has_bounds)
        graphene_box_get_bounding_sphere (&bounds, &priv->bounds);
      priv->bounds_dirty = FALSE;
    }

  return priv->has_bounds ? &priv->bounds : NULL;
}

static gboolean
gthree_batched_mesh_in_frustum (GthreeObject *object, const graphene_frustum_t *frustum)
{
  const graphene_sphere_t *bounds =
      gthree_batched_mesh_get_bounding_sphere (GTHREE_BATCHED_MESH (object));
  if (!bounds)
    return FALSE;
  graphene_sphere_t world;
  graphene_matrix_transform_sphere (gthree_object_get_world_matrix (object), bounds, &world);
  return graphene_frustum_intersects_sphere (frustum, &world);
}

static void
gthree_batched_mesh_raycast (GthreeObject *object,
                             GthreeRaycaster *raycaster,
                             GPtrArray *intersections)
{
  GthreeBatchedMesh *mesh = GTHREE_BATCHED_MESH (object);
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  GthreeGeometry *packed = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  GthreeMaterial *material = gthree_mesh_get_material (GTHREE_MESH (mesh), 0);
  if (!material || priv->instance_count == 0)
    return;

  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  gthree_geometry_set_index (geometry, gthree_geometry_get_index (packed));
  gthree_geometry_add_attribute (geometry, "position", gthree_geometry_get_position (packed));
  GthreeAttribute *uv = gthree_geometry_get_uv (packed);
  if (uv)
    gthree_geometry_add_attribute (geometry, "uv", uv);
  g_autoptr(GthreeMesh) proxy = gthree_mesh_new (geometry, material);

  for (guint id = 0; id < priv->instances->len; id++)
    {
      BatchInstance *instance = get_instance (priv, id);
      if (!instance || !instance->visible)
        continue;

      BatchGeometry *range = get_geometry (priv, instance->geometry_id);
      graphene_matrix_t matrix;
      graphene_matrix_init_from_float (&matrix, instance->matrix);
      graphene_matrix_multiply (&matrix, gthree_object_get_world_matrix (object), &matrix);
      gthree_object_set_world_matrix (GTHREE_OBJECT (proxy), &matrix);
      gthree_geometry_set_draw_range (geometry, range->index_start, range->index_count);
      gthree_geometry_set_bounding_box (geometry, &range->box);
      gthree_geometry_set_bounding_sphere (geometry, &range->sphere);

      guint start = intersections->len;
      GTHREE_OBJECT_CLASS (gthree_batched_mesh_parent_class)
          ->raycast (GTHREE_OBJECT (proxy), raycaster, intersections);
      for (guint i = start; i < intersections->len; i++)
        {
          GthreeRayIntersection *hit = g_ptr_array_index (intersections, i);
          g_set_object (&hit->object, object);
          hit->instance_id = id;
        }
    }
}

static void
gthree_batched_mesh_class_init (GthreeBatchedMeshClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_batched_mesh_finalize;
  GTHREE_OBJECT_CLASS (klass)->in_frustum = gthree_batched_mesh_in_frustum;
  GTHREE_OBJECT_CLASS (klass)->raycast = gthree_batched_mesh_raycast;
}

/**
 * gthree_batched_mesh_new:
 * @max_instance_count: maximum number of instances
 * @max_vertex_count: capacity of the shared vertex buffers
 * @max_index_count: capacity of the shared index buffer
 * @material: the material shared by the batch
 *
 * Creates an empty batch of triangle meshes. Add geometries with
 * gthree_batched_mesh_add_geometry() and place them with
 * gthree_batched_mesh_add_instance(). The batch manages its #GthreeMesh
 * geometry. Custom shaders can use the batching vertex chunks.
 *
 * Returns: (transfer full): the new batch
 */
GthreeBatchedMesh *
gthree_batched_mesh_new (int max_instance_count,
                         int max_vertex_count,
                         int max_index_count,
                         GthreeMaterial *material)
{
  g_return_val_if_fail (max_instance_count > 0, NULL);
  g_return_val_if_fail (max_vertex_count > 0, NULL);
  g_return_val_if_fail (max_index_count > 0 && max_index_count <= G_MAXINT / 2, NULL);
  g_return_val_if_fail (GTHREE_IS_MATERIAL (material), NULL);

  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  GthreeBatchedMesh *mesh = g_object_new (GTHREE_TYPE_BATCHED_MESH, "geometry", geometry, NULL);
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  priv->max_instances = max_instance_count;
  priv->max_vertices = max_vertex_count;
  priv->max_indices = max_index_count;
  gthree_mesh_set_material (GTHREE_MESH (mesh), 0, material);
  return mesh;
}

static void
allocate_geometry (GthreeGeometry *packed,
                   GthreeGeometry *layout,
                   int max_vertices,
                   int max_indices)
{
  g_autoptr(GList) names = gthree_geometry_get_attribute_names (layout);
  for (GList *l = names; l; l = l->next)
    {
      const char *name = l->data;
      GthreeAttribute *source = gthree_geometry_get_attribute (layout, name);
      g_autoptr(GthreeAttribute) attribute = gthree_attribute_new (
          name, gthree_attribute_get_attribute_type (source), max_vertices,
          gthree_attribute_get_item_size (source), gthree_attribute_get_normalized (source));
      gthree_attribute_set_dynamic (attribute, TRUE);
      gthree_geometry_add_attribute (packed, name, attribute);
    }

  g_autoptr(GthreeAttribute) index =
                gthree_attribute_new ("index", GTHREE_ATTRIBUTE_TYPE_UINT32, max_indices, 1, FALSE);
  gthree_attribute_set_dynamic (index, TRUE);
  gthree_geometry_set_index (packed, index);
}

static gboolean
check_geometry (GthreeGeometry *packed,
                GthreeGeometry *geometry,
                int max_vertices,
                int *vertices,
                int *start,
                int *count,
                GError **error)
{
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  if (!position || gthree_attribute_get_item_size (position) != 3 ||
      (*vertices = gthree_attribute_get_count (position)) <= 0 ||
      gthree_geometry_has_morph_attributes (geometry) ||
      gthree_geometry_get_instance_count (geometry) >= 0)
    {
      g_set_error_literal (
          error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
          "A batch requires triangle geometry with positions and without morph targets or instancing");
      return FALSE;
    }

  GthreeAttribute *index = gthree_geometry_get_index (geometry);
  if (index &&
      (!gthree_attribute_get_array (index) || gthree_attribute_get_item_size (index) != 1 ||
       gthree_attribute_get_stride (index) != 1 || gthree_attribute_get_divisor (index) ||
       gthree_attribute_get_normalized (index) ||
       (gthree_attribute_get_attribute_type (index) != GTHREE_ATTRIBUTE_TYPE_UINT8 &&
        gthree_attribute_get_attribute_type (index) != GTHREE_ATTRIBUTE_TYPE_UINT16 &&
        gthree_attribute_get_attribute_type (index) != GTHREE_ATTRIBUTE_TYPE_UINT32)))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "A batch requires a scalar unsigned index buffer");
      return FALSE;
    }

  int available = index ? gthree_attribute_get_count (index) : *vertices;
  *start = CLAMP (gthree_geometry_get_draw_range_start (geometry), 0, available);
  int length = gthree_geometry_get_draw_range_count (geometry);
  *count = length < 0 ? available - *start : MIN (length, available - *start);
  *count -= *count % 3;
  if (*count == 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "The geometry draw range contains no complete triangles");
      return FALSE;
    }
  for (int i = 0; index && i < *count; i++)
    if (gthree_attribute_get_uint (index, *start + i) >= (guint) *vertices)
      {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                             "A geometry index is out of bounds");
        return FALSE;
      }

  g_autoptr(GList) names = gthree_geometry_get_attribute_names (geometry);
  g_autoptr(GList) packed_names = gthree_geometry_get_attribute_names (packed);
  if (packed_names && g_list_length (names) != g_list_length (packed_names))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "Geometry attributes must match the batch layout");
      return FALSE;
    }
  for (GList *l = names; l; l = l->next)
    {
      const char *name = l->data;
      GthreeAttribute *source = gthree_geometry_get_attribute (geometry, name);
      GthreeAttribute *dest = gthree_geometry_get_attribute (packed, name);
      int size = gthree_attribute_get_item_size (source);
      if (!gthree_attribute_get_array (source) || size <= 0 || max_vertices > G_MAXINT / size ||
          gthree_attribute_get_count (source) != *vertices ||
          gthree_attribute_get_divisor (source) ||
          (packed_names &&
           (!dest || size != gthree_attribute_get_item_size (dest) ||
            gthree_attribute_get_attribute_type (source) !=
                gthree_attribute_get_attribute_type (dest) ||
            gthree_attribute_get_normalized (source) != gthree_attribute_get_normalized (dest))))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                       "Geometry attribute '%s' is incompatible with the batch layout", name);
          return FALSE;
        }
    }

  return TRUE;
}

static void
mark_attribute_range (GthreeAttribute *attribute, int start, int count)
{
  int stride = gthree_attribute_get_stride (attribute);
  gthree_attribute_array_set_needs_update_range (gthree_attribute_get_array (attribute),
                                                 start * stride, count * stride);
}

static void
copy_geometry (GthreeGeometry *packed,
               BatchGeometry *range,
               GthreeGeometry *geometry,
               int vertices,
               int start,
               int count)
{
  g_autoptr(GList) names = gthree_geometry_get_attribute_names (geometry);
  for (GList *l = names; l; l = l->next)
    {
      const char *name = l->data;
      GthreeAttribute *dest = gthree_geometry_get_attribute (packed, name);
      gthree_attribute_copy_at (dest, range->vertex_start,
                                gthree_geometry_get_attribute (geometry, name), 0, vertices);
      mark_attribute_range (dest, range->vertex_start, vertices);
    }

  GthreeAttribute *index = gthree_geometry_get_index (geometry);
  GthreeAttribute *dest = gthree_geometry_get_index (packed);
  for (int i = 0; i < count; i++)
    {
      guint vertex = index ? gthree_attribute_get_uint (index, start + i) : (guint) (start + i);
      gthree_attribute_set_uint32 (dest, range->index_start + i, range->vertex_start + vertex);
    }
  mark_attribute_range (dest, range->index_start, count);
  range->index_count = count;
  range->box = *gthree_geometry_get_bounding_box (geometry);
  range->sphere = *gthree_geometry_get_bounding_sphere (geometry);
}

/**
 * gthree_batched_mesh_add_geometry:
 * @mesh: a batched mesh
 * @geometry: geometry to copy, using its current draw range
 * @reserved_vertex_count: space for replacement vertices, or -1 for the current count
 * @reserved_index_count: space for replacement indices, or -1 for the current count
 * @error: return location for a layout or capacity error
 *
 * Copies the geometry into the batch. The first geometry defines the vertex
 * attribute layout. Both indexed and non-indexed geometries use the shared
 * index buffer. Index reservations are rounded up to whole triangles.
 *
 * Returns: the geometry ID, or -1 on failure
 */
int
gthree_batched_mesh_add_geometry (GthreeBatchedMesh *mesh,
                                  GthreeGeometry *geometry,
                                  int reserved_vertex_count,
                                  int reserved_index_count,
                                  GError **error)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  GthreeGeometry *packed = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  int vertices, start, count;
  g_return_val_if_fail (GTHREE_IS_GEOMETRY (geometry) && geometry != packed, -1);

  if (!check_geometry (packed, geometry, priv->max_vertices, &vertices, &start, &count, error))
    return -1;

  int reserved_vertices = reserved_vertex_count == -1 ? vertices : reserved_vertex_count;
  int reserved_indices = reserved_index_count == -1 ? count : reserved_index_count;
  if (reserved_vertices < vertices || reserved_indices < count ||
      reserved_vertices > priv->max_vertices - priv->used_vertices ||
      (reserved_indices + 2LL) / 3 * 3 > priv->max_indices - priv->used_indices)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                           "The geometry does not fit in the batch reservation");
      return -1;
    }
  reserved_indices = (reserved_indices + 2) / 3 * 3;

  if (!gthree_geometry_get_index (packed))
    allocate_geometry (packed, geometry, priv->max_vertices, priv->max_indices);

  BatchGeometry range = { .vertex_start = priv->used_vertices,
                          .reserved_vertices = reserved_vertices,
                          .index_start = priv->used_indices,
                          .reserved_indices = reserved_indices };
  copy_geometry (packed, &range, geometry, vertices, start, count);
  priv->used_vertices += reserved_vertices;
  priv->used_indices += reserved_indices;

  if (priv->free_geometries->len)
    {
      guint last = priv->free_geometries->len - 1;
      int id = g_array_index (priv->free_geometries, int, last);
      g_array_set_size (priv->free_geometries, last);
      g_array_index (priv->geometries, BatchGeometry, id) = range;
      return id;
    }

  g_array_append_val (priv->geometries, range);
  return priv->geometries->len - 1;
}

/**
 * gthree_batched_mesh_set_geometry_at:
 * @mesh: a batched mesh
 * @geometry_id: the geometry to replace
 * @geometry: replacement geometry with the batch's attribute layout
 * @error: return location for a layout or capacity error
 *
 * Copies new geometry into the existing reservation. All instances referencing
 * @geometry_id draw the replacement on the next render.
 *
 * Returns: whether the geometry was replaced
 */
gboolean
gthree_batched_mesh_set_geometry_at (GthreeBatchedMesh *mesh,
                                     int geometry_id,
                                     GthreeGeometry *geometry,
                                     GError **error)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  GthreeGeometry *packed = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  g_return_val_if_fail (GTHREE_IS_GEOMETRY (geometry) && geometry != packed, FALSE);

  BatchGeometry *range = get_geometry (priv, geometry_id);
  if (range == NULL)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unknown geometry ID");
      return FALSE;
    }

  int vertices, start, count;
  if (!check_geometry (packed, geometry, priv->max_vertices, &vertices, &start, &count, error))
    return FALSE;
  if (vertices > range->reserved_vertices || count > range->reserved_indices)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                           "The replacement geometry exceeds the reservation");
      return FALSE;
    }
  copy_geometry (packed, range, geometry, vertices, start, count);
  priv->bounds_dirty = TRUE;
  return TRUE;
}

/**
 * gthree_batched_mesh_delete_geometry:
 * @mesh: a batched mesh
 * @geometry_id: the geometry to delete
 *
 * Deletes the geometry and its instances. Call gthree_batched_mesh_optimize()
 * to reclaim the space in the packed buffers.
 */
void
gthree_batched_mesh_delete_geometry (GthreeBatchedMesh *mesh, int geometry_id)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchGeometry *range = get_geometry (priv, geometry_id);
  g_return_if_fail (range != NULL);

  for (guint id = 0; id < priv->instances->len; id++)
    if (g_array_index (priv->instances, BatchInstance, id).geometry_id == geometry_id)
      gthree_batched_mesh_delete_instance (mesh, id);
  range->reserved_vertices = 0;
  g_array_append_val (priv->free_geometries, geometry_id);
}

static int
compare_geometry_starts (gconstpointer a, gconstpointer b)
{
  const BatchGeometry *first = *(BatchGeometry *const *) a;
  const BatchGeometry *second = *(BatchGeometry *const *) b;
  return first->vertex_start - second->vertex_start;
}

/**
 * gthree_batched_mesh_optimize:
 * @mesh: a batched mesh
 *
 * Compacts the packed buffers while preserving live geometry and instance IDs.
 */
void
gthree_batched_mesh_optimize (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  GthreeGeometry *packed = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  g_autoptr(GPtrArray) ranges = g_ptr_array_new ();
  for (guint id = 0; id < priv->geometries->len; id++)
    {
      BatchGeometry *range = get_geometry (priv, id);
      if (range)
        g_ptr_array_add (ranges, range);
    }
  g_ptr_array_sort (ranges, compare_geometry_starts);

  g_autoptr(GList) names = gthree_geometry_get_attribute_names (packed);
  GthreeAttribute *index = gthree_geometry_get_index (packed);
  int vertex_start = 0, index_start = 0;
  for (guint i = 0; i < ranges->len; i++)
    {
      BatchGeometry *range = g_ptr_array_index (ranges, i);
      if (vertex_start != range->vertex_start)
        for (GList *l = names; l; l = l->next)
          {
            GthreeAttribute *attribute = gthree_geometry_get_attribute (packed, l->data);
            gthree_attribute_copy_at (attribute, vertex_start, attribute, range->vertex_start,
                                      range->reserved_vertices);
            mark_attribute_range (attribute, vertex_start, range->reserved_vertices);
          }
      if (index_start != range->index_start || vertex_start != range->vertex_start)
        {
          int delta = range->vertex_start - vertex_start;
          for (int j = 0; j < range->index_count; j++)
            gthree_attribute_set_uint32 (
                index, index_start + j,
                gthree_attribute_get_uint32 (index, range->index_start + j) - delta);
          mark_attribute_range (index, index_start, range->index_count);
        }
      range->vertex_start = vertex_start;
      range->index_start = index_start;
      vertex_start += range->reserved_vertices;
      index_start += range->reserved_indices;
    }
  priv->used_vertices = vertex_start;
  priv->used_indices = index_start;
}

/**
 * gthree_batched_mesh_set_geometry_size:
 * @mesh: a batched mesh
 * @max_vertex_count: new vertex buffer capacity
 * @max_index_count: new index buffer capacity
 * @error: return location for a capacity error
 *
 * Resizes the packed buffers after compaction. The new capacities must fit all
 * live reservations.
 *
 * Returns: whether the capacities were set
 */
gboolean
gthree_batched_mesh_set_geometry_size (GthreeBatchedMesh *mesh,
                                       int max_vertex_count,
                                       int max_index_count,
                                       GError **error)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  if (max_vertex_count == priv->max_vertices && max_index_count == priv->max_indices)
    return TRUE;

  GthreeGeometry *packed = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  g_autoptr(GList) names = gthree_geometry_get_attribute_names (packed);
  int vertices = 0, indices = 0;
  for (guint id = 0; id < priv->geometries->len; id++)
    {
      BatchGeometry *range = get_geometry (priv, id);
      if (range)
        {
          vertices += range->reserved_vertices;
          indices += range->reserved_indices;
        }
    }

  if (max_vertex_count <= 0 || max_index_count <= 0 || max_index_count > G_MAXINT / 2 ||
      vertices > max_vertex_count || indices > max_index_count)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "The requested capacity cannot hold the batch reservations");
      return FALSE;
    }
  for (GList *l = names; l; l = l->next)
    {
      GthreeAttribute *attribute = gthree_geometry_get_attribute (packed, l->data);
      if (max_vertex_count > G_MAXINT / gthree_attribute_get_item_size (attribute))
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                               "The requested capacity exceeds the attribute size limit");
          return FALSE;
        }
    }

  if (names)
    {
      gthree_batched_mesh_optimize (mesh);
      g_autoptr(GthreeGeometry) resized = gthree_geometry_new ();
      allocate_geometry (resized, packed, max_vertex_count, max_index_count);
      for (GList *l = names; vertices > 0 && l; l = l->next)
        gthree_attribute_copy_at (gthree_geometry_get_attribute (resized, l->data), 0,
                                  gthree_geometry_get_attribute (packed, l->data), 0, vertices);
      if (indices > 0)
        gthree_attribute_copy_at (gthree_geometry_get_index (resized), 0,
                                  gthree_geometry_get_index (packed), 0, indices);
      for (GList *l = names; l; l = l->next)
        gthree_geometry_add_attribute (packed, l->data,
                                       gthree_geometry_get_attribute (resized, l->data));
      gthree_geometry_set_index (packed, gthree_geometry_get_index (resized));
      gthree_geometry_invalidate_bounds (packed);
    }
  priv->max_vertices = max_vertex_count;
  priv->max_indices = max_index_count;
  return TRUE;
}

/**
 * gthree_batched_mesh_add_instance:
 * @mesh: a batched mesh
 * @geometry_id: the geometry to reference
 * @error: return location for an invalid geometry ID or a full batch
 *
 * Creates a visible instance with an identity transform and a white color.
 *
 * Returns: the instance ID, or -1 on failure
 */
int
gthree_batched_mesh_add_instance (GthreeBatchedMesh *mesh, int geometry_id, GError **error)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  if (!get_geometry (priv, geometry_id))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Unknown geometry ID");
      return -1;
    }
  if (priv->instance_count == priv->max_instances)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE, "The batch is full");
      return -1;
    }

  BatchInstance instance = { .matrix = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 },
                             .color = { 1, 1, 1, 1 },
                             .geometry_id = geometry_id,
                             .visible = TRUE };
  priv->instance_count++;
  priv->bounds_dirty = TRUE;
  if (priv->free_instances->len)
    {
      guint last = priv->free_instances->len - 1;
      int id = g_array_index (priv->free_instances, int, last);
      g_array_set_size (priv->free_instances, last);
      g_array_index (priv->instances, BatchInstance, id) = instance;
      return id;
    }

  g_array_append_val (priv->instances, instance);
  return priv->instances->len - 1;
}

void
gthree_batched_mesh_delete_instance (GthreeBatchedMesh *mesh, int instance_id)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  instance->geometry_id = -1;
  priv->instance_count--;
  priv->bounds_dirty = TRUE;
  g_array_append_val (priv->free_instances, instance_id);
}

int
gthree_batched_mesh_get_instance_count (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  return priv->instance_count;
}

/**
 * gthree_batched_mesh_set_instance_capacity:
 * @mesh: a batched mesh
 * @max_instance_count: new instance capacity
 * @error: return location for a capacity error
 *
 * Sets the slot limit while preserving live instance IDs. Shrinking requires
 * deleting any instances at or above the new limit first.
 *
 * Returns: whether the capacity was set
 */
gboolean
gthree_batched_mesh_set_instance_capacity (GthreeBatchedMesh *mesh,
                                           int max_instance_count,
                                           GError **error)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  if (max_instance_count <= 0)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "Instance capacity must be positive");
      return FALSE;
    }
  for (guint id = max_instance_count; id < priv->instances->len; id++)
    if (get_instance (priv, id))
      {
        g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NO_SPACE,
                             "The new capacity would discard an active instance ID");
        return FALSE;
      }
  if (priv->instances->len > (guint) max_instance_count)
    {
      g_array_set_size (priv->instances, max_instance_count);
      for (guint i = priv->free_instances->len; i > 0; i--)
        if (g_array_index (priv->free_instances, int, i - 1) >= max_instance_count)
          g_array_remove_index_fast (priv->free_instances, i - 1);
    }
  priv->max_instances = max_instance_count;
  return TRUE;
}

void
gthree_batched_mesh_set_geometry_id_at (GthreeBatchedMesh *mesh, int instance_id, int geometry_id)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL && get_geometry (priv, geometry_id) != NULL);
  instance->geometry_id = geometry_id;
  priv->bounds_dirty = TRUE;
}

int
gthree_batched_mesh_get_geometry_id_at (GthreeBatchedMesh *mesh, int instance_id)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  return instance ? instance->geometry_id : -1;
}

void
gthree_batched_mesh_set_matrix_at (GthreeBatchedMesh *mesh,
                                   int instance_id,
                                   const graphene_matrix_t *matrix)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  graphene_matrix_to_float (matrix, instance->matrix);
  instance->mirrored = gthree_matrix_floats_is_mirrored (instance->matrix);
  priv->bounds_dirty = TRUE;
}

/**
 * gthree_batched_mesh_get_matrix_at:
 * @mesh: a batched mesh
 * @instance_id: an active instance ID
 * @matrix: (out caller-allocates): the local transform
 */
void
gthree_batched_mesh_get_matrix_at (GthreeBatchedMesh *mesh,
                                   int instance_id,
                                   graphene_matrix_t *matrix)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  graphene_matrix_init_from_float (matrix, instance->matrix);
}

void
gthree_batched_mesh_set_color_at (GthreeBatchedMesh *mesh,
                                  int instance_id,
                                  const graphene_vec3_t *color)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  graphene_vec3_to_float (color, instance->color);
}

/**
 * gthree_batched_mesh_get_color_at:
 * @mesh: a batched mesh
 * @instance_id: an active instance ID
 * @color: (out caller-allocates): the instance color
 */
void
gthree_batched_mesh_get_color_at (GthreeBatchedMesh *mesh, int instance_id, graphene_vec3_t *color)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  graphene_vec3_init_from_float (color, instance->color);
}

void
gthree_batched_mesh_set_visible_at (GthreeBatchedMesh *mesh, int instance_id, gboolean visible)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  g_return_if_fail (instance != NULL);
  instance->visible = !!visible;
  priv->bounds_dirty = TRUE;
}

gboolean
gthree_batched_mesh_get_visible_at (GthreeBatchedMesh *mesh, int instance_id)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  BatchInstance *instance = get_instance (priv, instance_id);
  return instance && instance->visible;
}

void
gthree_batched_mesh_set_per_object_frustum_culled (GthreeBatchedMesh *mesh, gboolean enabled)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  priv->per_object_frustum_culled = !!enabled;
}

gboolean
gthree_batched_mesh_get_per_object_frustum_culled (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  return priv->per_object_frustum_culled;
}

void
gthree_batched_mesh_set_sort_objects (GthreeBatchedMesh *mesh, gboolean enabled)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  priv->sort_objects = !!enabled;
}

gboolean
gthree_batched_mesh_get_sort_objects (GthreeBatchedMesh *mesh)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  return priv->sort_objects;
}

static int
compare_draws (gconstpointer a, gconstpointer b, gpointer user_data)
{
  const BatchDraw *first = a;
  const BatchDraw *second = b;
  if (first->depth != second->depth)
    {
      int order = first->depth < second->depth ? -1 : 1;
      return GPOINTER_TO_INT (user_data) ? -order : order;
    }
  return first->instance_id - second->instance_id;
}

static void
collect_draws (GthreeBatchedMesh *mesh, GthreeCamera *camera, gboolean transparent)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  const graphene_matrix_t *world = gthree_object_get_world_matrix (GTHREE_OBJECT (mesh));
  const graphene_matrix_t *view = gthree_camera_get_world_inverse_matrix (camera);
  gboolean cull = priv->per_object_frustum_culled && isfinite (gthree_camera_get_far (camera));
  graphene_frustum_t frustum;
  if (cull)
    {
      graphene_matrix_t projection;
      gthree_camera_get_proj_screen_matrix (camera, &projection);
      graphene_frustum_init_from_matrix (&frustum, &projection);
    }

  g_array_set_size (priv->draws, 0);
  for (guint id = 0; id < priv->instances->len; id++)
    {
      BatchInstance *instance = get_instance (priv, id);
      if (!instance || !instance->visible)
        continue;

      BatchDraw draw = { .instance_id = id };
      if (cull || priv->sort_objects)
        {
          BatchGeometry *range = get_geometry (priv, instance->geometry_id);
          graphene_matrix_t matrix;
          graphene_sphere_t sphere;
          graphene_matrix_init_from_float (&matrix, instance->matrix);
          graphene_matrix_multiply (&matrix, world, &matrix);
          graphene_matrix_transform_sphere (&matrix, &range->sphere, &sphere);
          if (cull && !graphene_frustum_intersects_sphere (&frustum, &sphere))
            continue;

          if (priv->sort_objects)
            {
              graphene_point3d_t center;
              graphene_sphere_get_center (&sphere, &center);
              graphene_matrix_transform_point3d (view, &center, &center);
              draw.depth = isfinite (center.z) ? -center.z : 0;
            }
        }
      g_array_append_val (priv->draws, draw);
    }

  if (priv->sort_objects)
    g_array_sort_with_data (priv->draws, compare_draws, GINT_TO_POINTER (transparent));
}

static BatchInstance *
get_draw_instance (GthreeBatchedMeshPrivate *priv, guint draw)
{
  return get_instance (priv, g_array_index (priv->draws, BatchDraw, draw).instance_id);
}

static gpointer
index_offset (BatchGeometry *range, int factor)
{
  return GSIZE_TO_POINTER ((gsize) range->index_start * factor * sizeof (guint32));
}

static gboolean
draw_multi (GthreeBatchedMeshPrivate *priv,
            GthreeRenderer *renderer,
            GthreeGLState *state,
            GthreeSide side,
            gboolean mirrored,
            gboolean wireframe,
            int max_texture_size,
            GLint sampler,
            GLint draw_offset)
{
  int draws_per_row = MIN (128, priv->draws->len);
  int width = draws_per_row * 5;
  int height = (priv->draws->len - 1) / draws_per_row + 1;
  if (height > max_texture_size || height > G_MAXINT / (width * 4))
    return FALSE;

  if (priv->draw_texture_width != width || priv->draw_texture_height < height)
    {
      g_clear_object (&priv->draw_texture);
      priv->draw_texture = gthree_raw_texture_new_2d (width, height, GL_RGBA32F, GL_RGBA, NULL);
      priv->draw_texture_width = width;
      priv->draw_texture_height = height;
    }

  float *data = gthree_raw_texture_get_data (priv->draw_texture);
  gboolean data_changed = FALSE;
  int factor = wireframe ? 2 : 1;
  g_array_set_size (priv->draw_counts, priv->draws->len);
  g_array_set_size (priv->draw_offsets, priv->draws->len);
  for (guint i = 0; i < priv->draws->len; i++)
    {
      BatchInstance *instance = get_draw_instance (priv, i);
      BatchGeometry *range = get_geometry (priv, instance->geometry_id);
      float *draw_data = data + i * 20;
      if (memcmp (draw_data, instance->matrix, sizeof instance->matrix) != 0 ||
          memcmp (draw_data + 16, instance->color, sizeof instance->color) != 0)
        {
          memcpy (draw_data, instance->matrix, sizeof instance->matrix);
          memcpy (draw_data + 16, instance->color, sizeof instance->color);
          data_changed = TRUE;
        }
      g_array_index (priv->draw_counts, GLsizei, i) = range->index_count * factor;
      g_array_index (priv->draw_offsets, gpointer, i) = index_offset (range, factor);
    }

  guint unit = gthree_renderer_allocate_texture_unit (renderer);
  glActiveTexture (GL_TEXTURE0 + unit);
  if (data_changed)
    gthree_resource_mark_dirty (GTHREE_RESOURCE (priv->draw_texture));
  glBindTexture (GL_TEXTURE_2D, gthree_raw_texture_realize (priv->draw_texture, renderer));
  glUniform1i (sampler, unit);

  guint start = 0;
  while (start < priv->draws->len)
    {
      gboolean instance_mirrored = get_draw_instance (priv, start)->mirrored;
      guint end = start + 1;
      while (end < priv->draws->len && get_draw_instance (priv, end)->mirrored == instance_mirrored)
        end++;

      gthree_gl_state_set_side (state, side, mirrored != instance_mirrored);
      glUniform1i (draw_offset, start);
      glMultiDrawElements (
          wireframe ? GL_LINES : GL_TRIANGLES, &g_array_index (priv->draw_counts, GLsizei, start),
          GL_UNSIGNED_INT,
          (const void *const *) &g_array_index (priv->draw_offsets, gpointer, start), end - start);
      start = end;
    }
  return TRUE;
}

void
gthree_batched_mesh_draw (GthreeBatchedMesh *mesh,
                          GthreeRenderer *renderer,
                          GthreeCamera *camera,
                          GthreeProgram *program,
                          GthreeGLState *state,
                          GthreeSide side,
                          gboolean mirrored,
                          gboolean wireframe,
                          gboolean transparent,
                          int max_texture_size)
{
  GthreeBatchedMeshPrivate *priv = gthree_batched_mesh_get_instance_private (mesh);
  collect_draws (mesh, camera, transparent);
  if (priv->draws->len == 0)
    return;

  GLint sampler = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (batchingDrawData));
  GLint offset =
      gthree_program_lookup_uniform_location (program, GTHREE_QUARK (batchingDrawOffset));
  if (priv->draws->len > 1 && sampler >= 0 && offset >= 0 && epoxy_is_desktop_gl () &&
      draw_multi (priv, renderer, state, side, mirrored, wireframe, max_texture_size, sampler,
                  offset))
    return;

  GLint matrix = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (batchingTransform));
  GLint color = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (batchingColor));
  if (sampler >= 0)
    glUniform1i (sampler, gthree_renderer_allocate_texture_unit (renderer));
  glUniform1i (offset, -1);
  int factor = wireframe ? 2 : 1;
  for (guint i = 0; i < priv->draws->len; i++)
    {
      BatchInstance *instance = get_draw_instance (priv, i);
      BatchGeometry *range = get_geometry (priv, instance->geometry_id);
      gthree_gl_state_set_side (state, side, mirrored != instance->mirrored);
      glUniformMatrix4fv (matrix, 1, GL_FALSE, instance->matrix);
      glUniform4fv (color, 1, instance->color);
      glDrawElements (wireframe ? GL_LINES : GL_TRIANGLES, range->index_count * factor,
                      GL_UNSIGNED_INT, index_offset (range, factor));
    }
}
