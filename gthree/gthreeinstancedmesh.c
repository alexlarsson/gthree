#include <epoxy/gl.h>

#include "gthreeinstancedmesh.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"
#include "gthreeattribute.h"
#include "gthreerawtexture.h"
#include "gthreeraycaster.h"

/**
 * GthreeInstancedMesh:
 *
 * Draws many copies of geometry and materials as a single scene node. Each instance has its
 * own local transform and can have its own color and morph influences. Raycasting reports a
 * hit's instance index in #GthreeRayIntersection.
 */

typedef struct {
  int count;
  int allocated_count;
  GthreeAttribute *instance_matrix;
  GthreeAttribute *instance_color;
  guint64 bounds_version;
  int bounds_count;
  graphene_sphere_t geometry_sphere;
  graphene_sphere_t bounding_sphere;

  GthreeRawTexture *morph_texture;
  int morph_texture_width;
  gboolean morph_targets_relative;
} GthreeInstancedMeshPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeInstancedMesh, gthree_instanced_mesh, GTHREE_TYPE_MESH)

/**
 * gthree_instanced_mesh_new:
 * @geometry: the geometry shared by the instances
 * @material: their initial material
 * @count: the number of instance slots to allocate and initially draw
 *
 * Creates an instanced mesh. Each instance matrix starts as the identity. Use
 * gthree_instanced_mesh_set_count() to draw fewer than the allocated number of instances.
 *
 * Returns: (transfer full): a new #GthreeInstancedMesh
 */
GthreeInstancedMesh *
gthree_instanced_mesh_new (GthreeGeometry *geometry, GthreeMaterial *material, int count)
{
  GthreeInstancedMesh *mesh;
  GthreeInstancedMeshPrivate *priv;
  g_autoptr(GPtrArray) materials = g_ptr_array_new_with_free_func (g_object_unref);
  float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };

  if (material)
    g_ptr_array_add (materials, g_object_ref (material));

  mesh = g_object_new (gthree_instanced_mesh_get_type (), "geometry", geometry, "materials",
                       materials, NULL);

  gthree_mesh_update_morph_targets (GTHREE_MESH (mesh));

  priv = gthree_instanced_mesh_get_instance_private (mesh);
  priv->count = count;
  priv->allocated_count = count;

  priv->instance_matrix =
      gthree_attribute_new ("instanceMatrix", GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 16, FALSE);
  gthree_attribute_set_dynamic (priv->instance_matrix, TRUE);

  for (int i = 0; i < count; i++)
    {
      GthreeAttributeArray *array = gthree_attribute_get_array (priv->instance_matrix);
      gthree_attribute_array_set_elements_from_float (array, i, 0, identity, 16);
    }

  return mesh;
}

static void
gthree_instanced_mesh_init (GthreeInstancedMesh *mesh)
{
}

static void
gthree_instanced_mesh_finalize (GObject *obj)
{
  GthreeInstancedMesh *mesh = GTHREE_INSTANCED_MESH (obj);
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  g_clear_object (&priv->instance_matrix);
  g_clear_object (&priv->instance_color);
  g_clear_object (&priv->morph_texture);

  G_OBJECT_CLASS (gthree_instanced_mesh_parent_class)->finalize (obj);
}

static void
gthree_instanced_mesh_update (GthreeObject *object, GthreeRenderer *renderer)
{
  GthreeInstancedMesh *mesh = GTHREE_INSTANCED_MESH (object);
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  GTHREE_OBJECT_CLASS (gthree_instanced_mesh_parent_class)->update (object, renderer);

  gthree_attribute_update (priv->instance_matrix, renderer, GL_ARRAY_BUFFER);
  if (priv->instance_color)
    gthree_attribute_update (priv->instance_color, renderer, GL_ARRAY_BUFFER);
}

const graphene_sphere_t *
gthree_instanced_mesh_get_bounding_sphere (GthreeInstancedMesh *mesh)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  GthreeGeometry *geometry = gthree_mesh_get_geometry (GTHREE_MESH (mesh));
  if (!geometry || priv->count == 0)
    return NULL;

  const graphene_sphere_t *base = gthree_geometry_get_bounding_sphere (geometry);
  guint64 version = gthree_attribute_get_version (priv->instance_matrix);
  if (priv->bounds_version == version && priv->bounds_count == priv->count &&
      graphene_sphere_equal (&priv->geometry_sphere, base))
    return &priv->bounding_sphere;

  graphene_point3d_t center = { 0 };
  float radius = -1;
  for (int i = 0; i < priv->count; i++)
    {
      graphene_matrix_t matrix;
      graphene_sphere_t sphere;
      graphene_point3d_t next;
      gthree_instanced_mesh_get_matrix_at (mesh, i, &matrix);
      graphene_matrix_transform_sphere (&matrix, base, &sphere);
      graphene_sphere_get_center (&sphere, &next);
      float r = graphene_sphere_get_radius (&sphere);
      float distance = graphene_point3d_distance (&center, &next, NULL);

      if (i == 0 || distance + radius <= r)
        {
          center = next;
          radius = r;
        }
      else if (distance + r > radius)
        {
          float combined = (distance + radius + r) * 0.5f;
          graphene_point3d_interpolate (&center, &next, (combined - radius) / distance, &center);
          radius = combined;
        }
    }

  graphene_sphere_init (&priv->bounding_sphere, &center, radius);
  priv->geometry_sphere = *base;
  priv->bounds_version = version;
  priv->bounds_count = priv->count;
  return &priv->bounding_sphere;
}

static void
gthree_instanced_mesh_raycast (GthreeObject *object,
                               GthreeRaycaster *raycaster,
                               GPtrArray *intersections)
{
  GthreeInstancedMesh *mesh = GTHREE_INSTANCED_MESH (object);
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  g_autoptr(GthreeMesh) proxy =
                gthree_mesh_new (gthree_mesh_get_geometry (GTHREE_MESH (mesh)), NULL);

  for (int i = 0; i < gthree_mesh_get_n_materials (GTHREE_MESH (mesh)); i++)
    gthree_mesh_set_material (proxy, i, gthree_mesh_get_material (GTHREE_MESH (mesh), i));
  gthree_mesh_set_draw_mode (proxy, gthree_mesh_get_draw_mode (GTHREE_MESH (mesh)));
  gthree_mesh_set_morph_targets (proxy, gthree_mesh_get_morph_targets (GTHREE_MESH (mesh)));

  for (int i = 0; i < priv->count; i++)
    {
      graphene_matrix_t matrix;
      gthree_instanced_mesh_get_matrix_at (mesh, i, &matrix);
      graphene_matrix_multiply (&matrix, gthree_object_get_world_matrix (object), &matrix);
      gthree_object_set_world_matrix (GTHREE_OBJECT (proxy), &matrix);

      GArray *influences = gthree_mesh_get_morph_targets (proxy);
      if (influences && priv->morph_texture)
        for (guint j = 0; j < influences->len; j++)
          g_array_index (influences, float, j) =
              j + 1 < priv->morph_texture_width
                  ? gthree_raw_texture_get_data (
                        priv->morph_texture)[i * priv->morph_texture_width + 1 + j]
                  : 0;

      guint start = intersections->len;
      GTHREE_OBJECT_CLASS (gthree_instanced_mesh_parent_class)
          ->raycast (GTHREE_OBJECT (proxy), raycaster, intersections);
      for (guint j = start; j < intersections->len; j++)
        {
          GthreeRayIntersection *hit = g_ptr_array_index (intersections, j);
          g_set_object (&hit->object, object);
          hit->instance_id = i;
        }
    }
}

static void
gthree_instanced_mesh_class_init (GthreeInstancedMeshClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeObjectClass *object_class = GTHREE_OBJECT_CLASS (klass);

  gobject_class->finalize = gthree_instanced_mesh_finalize;
  object_class->update = gthree_instanced_mesh_update;
  object_class->raycast = gthree_instanced_mesh_raycast;
}

int
gthree_instanced_mesh_get_count (GthreeInstancedMesh *mesh)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  return priv->count;
}

/**
 * gthree_instanced_mesh_set_count:
 * @mesh: an instanced mesh
 * @count: how many instances to draw, between zero and the allocated capacity
 *
 * Changes the active prefix of the instance array. The allocated capacity and the contents
 * of the instance slots stay the same.
 */
void
gthree_instanced_mesh_set_count (GthreeInstancedMesh *mesh, int count)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  g_return_if_fail (count >= 0 && count <= priv->allocated_count);
  priv->count = count;
}

/**
 * gthree_instanced_mesh_set_matrix_at:
 * @mesh: an instanced mesh
 * @index: the zero-based instance slot within the allocated capacity
 * @matrix: the transform relative to the instanced mesh
 *
 * Copies the matrix and marks the instance data for upload. The mesh's world transform
 * applies on top of the instance transform.
 */
void
gthree_instanced_mesh_set_matrix_at (GthreeInstancedMesh *mesh,
                                     int index,
                                     const graphene_matrix_t *matrix)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  GthreeAttributeArray *array;
  float floats[16];

  g_return_if_fail (index >= 0 && index < priv->allocated_count);

  graphene_matrix_to_float (matrix, floats);
  array = gthree_attribute_get_array (priv->instance_matrix);
  gthree_attribute_array_set_elements_from_float (array, index, 0, floats, 16);
  gthree_attribute_set_needs_update (priv->instance_matrix);
}

/**
 * gthree_instanced_mesh_get_matrix_at:
 * @mesh: an instanced mesh
 * @index: the zero-based instance slot within the allocated capacity
 * @matrix: (out caller-allocates): storage for the instance transform
 *
 * Copies the instance's local transform into @matrix.
 */
void
gthree_instanced_mesh_get_matrix_at (GthreeInstancedMesh *mesh,
                                     int index,
                                     graphene_matrix_t *matrix)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  g_return_if_fail (index >= 0 && index < priv->allocated_count);

  gthree_attribute_get_matrix (priv->instance_matrix, index, matrix);
}

/**
 * gthree_instanced_mesh_set_color_at:
 * @mesh: an instanced mesh
 * @index: the zero-based instance slot within the allocated capacity
 * @color: the instance color multiplier in linear sRGB
 *
 * Sets the color and marks the data for upload. The first call creates the color attribute
 * with white as the default for other instances.
 */
void
gthree_instanced_mesh_set_color_at (GthreeInstancedMesh *mesh,
                                    int index,
                                    const graphene_vec3_t *color)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  g_return_if_fail (index >= 0 && index < priv->allocated_count);

  if (priv->instance_color == NULL)
    {
      priv->instance_color = gthree_attribute_new ("instanceColor", GTHREE_ATTRIBUTE_TYPE_FLOAT,
                                                   priv->allocated_count, 3, FALSE);
      gthree_attribute_set_dynamic (priv->instance_color, TRUE);

      for (int i = 0; i < priv->allocated_count; i++)
        {
          graphene_vec3_t white;
          graphene_vec3_init (&white, 1, 1, 1);
          gthree_attribute_set_vec3 (priv->instance_color, i, &white);
        }
    }

  gthree_attribute_set_vec3 (priv->instance_color, index, color);
  gthree_attribute_set_needs_update (priv->instance_color);
}

void
gthree_instanced_mesh_get_color_at (GthreeInstancedMesh *mesh, int index, graphene_vec3_t *color)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  g_return_if_fail (index >= 0 && index < priv->allocated_count);

  if (priv->instance_color)
    gthree_attribute_get_vec3 (priv->instance_color, index, color);
  else
    graphene_vec3_init (color, 1, 1, 1);
}

/**
 * gthree_instanced_mesh_get_instance_matrix:
 * @mesh: an instanced mesh
 *
 * Returns: (transfer none): the per-instance matrix attribute
 */
GthreeAttribute *
gthree_instanced_mesh_get_instance_matrix (GthreeInstancedMesh *mesh)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  return priv->instance_matrix;
}

/**
 * gthree_instanced_mesh_get_instance_color:
 * @mesh: an instanced mesh
 *
 * Returns: (nullable) (transfer none): the optional per-instance color attribute
 */
GthreeAttribute *
gthree_instanced_mesh_get_instance_color (GthreeInstancedMesh *mesh)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  return priv->instance_color;
}

static void
set_base_influence (float *row, int width, gboolean relative)
{
  row[0] = 1;
  if (!relative)
    for (int i = 1; i < width; i++)
      row[0] -= row[i];
}

void
gthree_instanced_mesh_set_morph_at (GthreeInstancedMesh *mesh, int index, GthreeMesh *source)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);
  GArray *influences = gthree_mesh_get_morph_targets (source);

  g_return_if_fail (index >= 0 && index < priv->allocated_count);
  g_return_if_fail (influences != NULL && influences->len > 0);

  int len = influences->len + 1;
  if (priv->morph_texture_width != len)
    {
      priv->morph_targets_relative = gthree_geometry_get_morph_targets_relative (
          gthree_mesh_get_geometry (GTHREE_MESH (mesh)));
      g_autofree float *resized = g_new0 (float, (gsize) len * priv->allocated_count);
      const float *old =
          priv->morph_texture ? gthree_raw_texture_get_data (priv->morph_texture) : NULL;
      for (int i = 0; i < priv->allocated_count; i++)
        {
          float *row = resized + (gsize) i * len;
          if (old)
            memcpy (row + 1, old + (gsize) i * priv->morph_texture_width + 1,
                    (MIN (len, priv->morph_texture_width) - 1) * sizeof (float));
          set_base_influence (row, len, priv->morph_targets_relative);
        }
      if (priv->morph_texture)
        gthree_raw_texture_set_data (priv->morph_texture, len, priv->allocated_count, 0, resized);
      else
        priv->morph_texture =
            gthree_raw_texture_new_2d (len, priv->allocated_count, GL_R32F, GL_RED, resized);
      priv->morph_texture_width = len;
    }

  float *row = gthree_raw_texture_get_data (priv->morph_texture) + (gsize) len * index;
  memcpy (row + 1, influences->data, influences->len * sizeof (float));
  set_base_influence (row, len, priv->morph_targets_relative);
  gthree_resource_mark_dirty (GTHREE_RESOURCE (priv->morph_texture));
}

GthreeRawTexture *
gthree_instanced_mesh_get_morph_texture (GthreeInstancedMesh *mesh)
{
  GthreeInstancedMeshPrivate *priv = gthree_instanced_mesh_get_instance_private (mesh);

  if (priv->morph_texture)
    {
      gboolean relative = gthree_geometry_get_morph_targets_relative (
          gthree_mesh_get_geometry (GTHREE_MESH (mesh)));
      if (priv->morph_targets_relative != relative)
        {
          int width = priv->morph_texture_width;
          float *data = gthree_raw_texture_get_data (priv->morph_texture);
          for (int i = 0; i < priv->allocated_count; i++)
            set_base_influence (data + (gsize) i * width, width, relative);
          priv->morph_targets_relative = relative;
          gthree_resource_mark_dirty (GTHREE_RESOURCE (priv->morph_texture));
        }
    }

  return priv->morph_texture;
}
