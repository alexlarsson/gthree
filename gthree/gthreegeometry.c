#include <math.h>
#include <epoxy/gl.h>

#include "gthreegeometry.h"
#include "gthreeprivate.h"
#include "gthreelinebasicmaterial.h"
#include "gthreeloader.h"
#include "gthreeobjectprivate.h"
#include "gthreeattribute.h"
#include "gthreerawtexture.h"

/**
 * GthreeGeometry:
 *
 * Geometry stores named #GthreeAttribute objects for vertex positions, normals, texture
 * coordinates and other inputs. An optional index attribute reuses vertices across
 * primitives. Several meshes can share geometry while using different materials or
 * transforms.
 */

typedef struct {
  GthreeAttributeArray *array;
  guint64 version;
  int count;
  int offset;
  int size;
  gboolean normalized;
} AttributeDependency;

static void
attribute_dependency_clear (AttributeDependency *dependency)
{
  g_clear_pointer (&dependency->array, gthree_attribute_array_unref);
}

static gboolean
attribute_dependency_matches (AttributeDependency *dependency, GthreeAttribute *attribute)
{
  return dependency->array == gthree_attribute_get_array (attribute) &&
         dependency->version == gthree_attribute_get_version (attribute) &&
         dependency->count == gthree_attribute_get_count (attribute) &&
         dependency->offset == gthree_attribute_get_item_offset (attribute) &&
         dependency->size == gthree_attribute_get_item_size (attribute) &&
         dependency->normalized == gthree_attribute_get_normalized (attribute);
}

static void
attribute_dependency_set (AttributeDependency *dependency, GthreeAttribute *attribute)
{
  attribute_dependency_clear (dependency);
  dependency->array = gthree_attribute_array_ref (gthree_attribute_get_array (attribute));
  dependency->version = gthree_attribute_get_version (attribute);
  dependency->count = gthree_attribute_get_count (attribute);
  dependency->offset = gthree_attribute_get_item_offset (attribute);
  dependency->size = gthree_attribute_get_item_size (attribute);
  dependency->normalized = gthree_attribute_get_normalized (attribute);
}

typedef struct {
  GthreeAttribute *index;
  GthreeAttribute *wireframe_index;
  AttributeDependency wireframe_dependency;
  GHashTable *attributes; // intern string to GthreeAttribute
  GArray *groups;

  // map attributename e.g. "position" -> GPtrArray of alternate GthreeAttribute arrays for it
  // where GthreeAttribute.name == name of "emote", and array is always in same order
  GHashTable *morph_attributes;
  gboolean morph_targets_relative;

  graphene_box_t bounding_box;
  graphene_sphere_t bounding_sphere;

  guint bounding_box_set;
  guint bounding_sphere_set;

  gint draw_range_start;
  gint draw_range_count;
  int instance_count;

  GthreeRawTexture *morph_texture;
  GArray *morph_dependencies;
  guint morph_lengths[4];
  int morph_texture_width;
  int morph_texture_height;
  int morph_target_count;
  int morph_texture_stride;
} GthreeGeometryPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeGeometry, gthree_geometry, G_TYPE_OBJECT);

static void
drop_attribute (GthreeAttribute *attribute)
{
  if (attribute)
    g_object_unref (attribute);
}

static void
gthree_geometry_init (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  priv->attributes =
      g_hash_table_new_full (g_str_hash, g_str_equal, NULL, (GDestroyNotify) drop_attribute);
  priv->groups = g_array_new (FALSE, TRUE, sizeof (GthreeGeometryGroup));
  priv->morph_dependencies = g_array_new (FALSE, TRUE, sizeof (AttributeDependency));
  g_array_set_clear_func (priv->morph_dependencies, (GDestroyNotify) attribute_dependency_clear);

  priv->draw_range_start = 0;
  priv->draw_range_count = -1;
  priv->instance_count = -1;
}

static void
gthree_geometry_finalize (GObject *obj)
{
  GthreeGeometry *geometry = GTHREE_GEOMETRY (obj);
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  g_clear_object (&priv->index);
  g_clear_object (&priv->wireframe_index);
  attribute_dependency_clear (&priv->wireframe_dependency);
  g_hash_table_unref (priv->attributes);
  if (priv->morph_attributes)
    g_hash_table_unref (priv->morph_attributes);
  g_array_unref (priv->groups);

  g_clear_object (&priv->morph_texture);
  g_array_unref (priv->morph_dependencies);

  G_OBJECT_CLASS (gthree_geometry_parent_class)->finalize (obj);
}

static void
gthree_geometry_class_init (GthreeGeometryClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_geometry_finalize;
}

/**
 * gthree_geometry_new:
 *
 * Creates geometry with no attributes or indices.
 *
 * Returns: (transfer full): a new #GthreeGeometry
 */
GthreeGeometry *
gthree_geometry_new (void)
{
  GthreeGeometry *geometry;

  geometry = g_object_new (gthree_geometry_get_type (), NULL);

  return geometry;
}

/**
 * gthree_geometry_add_attribute:
 * @geometry: a geometry
 * @name: the attribute name used to look it up and bind it to a shader
 * @attribute: the vertex or instance attribute
 *
 * Stores a reference to @attribute, replacing the attribute previously registered under
 * @name. Built-in shaders use names such as `position`, `normal` and `uv`. If changing
 * positions invalidates previously calculated bounds, call
 * gthree_geometry_invalidate_bounds().
 *
 * Returns: (transfer none): @attribute
 */
GthreeAttribute *
gthree_geometry_add_attribute (GthreeGeometry *geometry,
                               const char *name,
                               GthreeAttribute *attribute)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  name = g_intern_string (name);

  g_hash_table_insert (priv->attributes, (char *) name, g_object_ref (attribute));

  return attribute;
}

/**
 * gthree_geometry_invalidate_bounds:
 * @geometry: a geometry
 *
 * Clears the cached bounding box and sphere so they are recomputed when next requested. Call
 * this after changing vertex positions or morph target bounds. Marking an attribute for GPU
 * upload is separate from invalidating bounds.
 */
void
gthree_geometry_invalidate_bounds (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  priv->bounding_box_set = FALSE;
  priv->bounding_sphere_set = FALSE;
}

void
gthree_geometry_remove_attribute (GthreeGeometry *geometry, const char *name)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  g_hash_table_remove (priv->attributes, name);
}

/**
 * gthree_geometry_get_attribute:
 * @geometry: a geometry
 * @name: the name used to register the attribute
 *
 * Returns: (transfer none) (nullable): the named attribute, or `NULL` if absent
 */
GthreeAttribute *
gthree_geometry_get_attribute (GthreeGeometry *geometry, const char *name)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  return g_hash_table_lookup (priv->attributes, name);
}

gboolean
gthree_geometry_has_attribute (GthreeGeometry *geometry, const char *name)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  return g_hash_table_lookup (priv->attributes, name) != NULL;
}

GList *
gthree_geometry_get_attribute_names (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return g_hash_table_get_keys (priv->attributes);
}

/**
 * gthree_geometry_get_index:
 * @geometry: a geometry
 *
 * Returns: (transfer none) (nullable): the index attribute, or `NULL` for non-indexed
 *   geometry
 */
GthreeAttribute *
gthree_geometry_get_index (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  return priv->index;
}

/**
 * gthree_geometry_get_wireframe_index:
 *
 * Returns: (transfer none):
 */
GthreeAttribute *
gthree_geometry_get_wireframe_index (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  int count = priv->index ? gthree_attribute_get_count (priv->index)
                          : (position ? gthree_attribute_get_count (position) : 0);

  if (priv->wireframe_index &&
      ((priv->index && !attribute_dependency_matches (&priv->wireframe_dependency, priv->index)) ||
       (!priv->index && priv->wireframe_dependency.count != count)))
    g_clear_object (&priv->wireframe_index);

  if (priv->wireframe_index == NULL)
    {
      int triangles = count / 3;
      priv->wireframe_index = gthree_attribute_new ("wireframeIndex", GTHREE_ATTRIBUTE_TYPE_UINT32,
                                                    triangles * 6, 1, FALSE);
      for (int i = 0; i < triangles; i++)
        {
          guint a = priv->index ? gthree_attribute_get_uint (priv->index, i * 3) : i * 3;
          guint b = priv->index ? gthree_attribute_get_uint (priv->index, i * 3 + 1) : i * 3 + 1;
          guint c = priv->index ? gthree_attribute_get_uint (priv->index, i * 3 + 2) : i * 3 + 2;
          gthree_attribute_set_uint (priv->wireframe_index, i * 6, a);
          gthree_attribute_set_uint (priv->wireframe_index, i * 6 + 1, b);
          gthree_attribute_set_uint (priv->wireframe_index, i * 6 + 2, b);
          gthree_attribute_set_uint (priv->wireframe_index, i * 6 + 3, c);
          gthree_attribute_set_uint (priv->wireframe_index, i * 6 + 4, c);
          gthree_attribute_set_uint (priv->wireframe_index, i * 6 + 5, a);
        }
      if (priv->index)
        attribute_dependency_set (&priv->wireframe_dependency, priv->index);
      else
        priv->wireframe_dependency.count = count;
    }

  return priv->wireframe_index;
}

/**
 * gthree_geometry_set_index:
 * @geometry: a geometry
 * @index: (nullable): a scalar index attribute, or `NULL` to draw vertices in order
 *
 * Sets the index buffer used for drawing. Each index selects a vertex from the vertex
 * attributes. Geometry retains a reference to @index.
 */
void
gthree_geometry_set_index (GthreeGeometry *geometry, GthreeAttribute *index)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (g_set_object (&priv->index, index))
    {
      g_clear_object (&priv->wireframe_index);
      attribute_dependency_clear (&priv->wireframe_dependency);
    }
}

/**
 * gthree_geometry_get_position:
 *
 * Returns: (transfer none):
 */
GthreeAttribute *
gthree_geometry_get_position (GthreeGeometry *geometry)
{
  return gthree_geometry_get_attribute (geometry, "position");
}

int
gthree_geometry_get_position_count (GthreeGeometry *geometry)
{
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  if (position)
    return gthree_attribute_get_count (position);
  ;
  return 0;
}

// I.e. number of indexes if indexed, and nr of positions otherwise
int
gthree_geometry_get_vertex_count (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeAttribute *position;

  if (priv->index)
    return gthree_attribute_get_count (priv->index);

  position = gthree_geometry_get_position (geometry);
  if (position)
    return gthree_attribute_get_count (position);

  return 0;
}

/**
 * gthree_geometry_get_normal:
 *
 * Returns: (transfer none):
 */
GthreeAttribute *
gthree_geometry_get_normal (GthreeGeometry *geometry)
{
  return gthree_geometry_get_attribute (geometry, "normal");
}

/**
 * gthree_geometry_get_color:
 *
 * Returns: (transfer none):
 */
GthreeAttribute *
gthree_geometry_get_color (GthreeGeometry *geometry)
{
  return gthree_geometry_get_attribute (geometry, "color");
}

/**
 * gthree_geometry_get_uv:
 *
 * Returns: (transfer none):
 */
GthreeAttribute *
gthree_geometry_get_uv (GthreeGeometry *geometry)
{
  return gthree_geometry_get_attribute (geometry, "uv");
}

/**
 * gthree_geometry_add_morph_attribute:
 * @geometry: a geometry
 * @name: the name of the base attribute, such as `position` or `normal`
 * @attribute: the data for one morph target
 *
 * Appends a morph target for the named attribute and retains a reference to it. Keep the
 * morph target order consistent across attributes. Call gthree_mesh_update_morph_targets()
 * on existing meshes that use this geometry after changing the target lists.
 */
void
gthree_geometry_add_morph_attribute (GthreeGeometry *geometry,
                                     const char *name,
                                     GthreeAttribute *attribute)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GPtrArray *attributes;

  if (priv->morph_attributes == NULL)
    priv->morph_attributes =
        g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) g_ptr_array_unref);

  attributes = g_hash_table_lookup (priv->morph_attributes, name);
  if (attributes == NULL)
    {
      attributes = g_ptr_array_new_with_free_func ((GDestroyNotify) drop_attribute);
      g_hash_table_insert (priv->morph_attributes, g_strdup (name), attributes);
    }

  g_ptr_array_add (attributes, g_object_ref (attribute));
  if (g_str_equal (name, "position"))
    gthree_geometry_invalidate_bounds (geometry);
}

void
gthree_geometry_remove_morph_attributes (GthreeGeometry *geometry, const char *name)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (priv->morph_attributes == NULL)
    return;

  gboolean position = g_str_equal (name, "position");
  if (g_hash_table_remove (priv->morph_attributes, name) && position)
    gthree_geometry_invalidate_bounds (geometry);
}

gboolean
gthree_geometry_get_morph_targets_relative (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_targets_relative;
}

/**
 * gthree_geometry_set_morph_targets_relative:
 * @geometry: a geometry
 * @relative: whether morph targets contain offsets from their base attributes
 *
 * By default morph targets contain absolute values. Set @relative to %TRUE for
 * offsets such as glTF morph targets. Changing this flag reinterprets existing data.
 */
void
gthree_geometry_set_morph_targets_relative (GthreeGeometry *geometry, gboolean relative)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  if (priv->morph_targets_relative == !!relative)
    return;

  priv->morph_targets_relative = !!relative;
  gthree_geometry_invalidate_bounds (geometry);
  g_array_set_size (priv->morph_dependencies, 0);
  memset (priv->morph_lengths, 0, sizeof priv->morph_lengths);
}

/**
 * gthree_geometry_get_morph_attributes:
 * @geometry: a geometry
 * @name: the base attribute name, such as `position` or `normal`
 *
 * Gets the morph target attributes in the order they were added for @name.
 *
 * Returns: (transfer none) (element-type GthreeAttribute) (nullable): the morph targets, or
 *   `NULL` if none are registered
 */
GPtrArray *
gthree_geometry_get_morph_attributes (GthreeGeometry *geometry, const char *name)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (priv->morph_attributes == NULL)
    return NULL;

  return g_hash_table_lookup (priv->morph_attributes, name);
}

gboolean
gthree_geometry_has_morph_attributes (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  return (priv->morph_attributes != NULL);
}

/**
 * gthree_geometry_get_morph_attributes_names:
 *
 * Returns: (transfer none) (element-type utf8):
 */
GList *
gthree_geometry_get_morph_attributes_names (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (priv->morph_attributes == NULL)
    return NULL;

  return g_hash_table_get_keys (priv->morph_attributes);
}

static gboolean
morph_dependencies_match (GthreeGeometryPrivate *priv, GPtrArray **sources)
{
  guint n = 0;
  for (guint i = 0; i < G_N_ELEMENTS (priv->morph_lengths); i++)
    {
      guint length = sources[i] ? sources[i]->len : 0;
      if (priv->morph_lengths[i] != length)
        return FALSE;
      for (guint j = 0; j < length; j++, n++)
        if (!attribute_dependency_matches (
                &g_array_index (priv->morph_dependencies, AttributeDependency, n),
                g_ptr_array_index (sources[i], j)))
          return FALSE;
    }
  return TRUE;
}

static void
set_morph_dependencies (GthreeGeometryPrivate *priv, GPtrArray **sources)
{
  g_array_set_size (priv->morph_dependencies, 0);
  for (guint i = 0; i < G_N_ELEMENTS (priv->morph_lengths); i++)
    {
      priv->morph_lengths[i] = sources[i] ? sources[i]->len : 0;
      for (guint j = 0; j < priv->morph_lengths[i]; j++)
        {
          AttributeDependency dependency = { 0 };
          attribute_dependency_set (&dependency, g_ptr_array_index (sources[i], j));
          g_array_append_val (priv->morph_dependencies, dependency);
        }
    }
}

void
gthree_geometry_ensure_morph_texture (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GPtrArray *morph_positions, *morph_normals, *morph_colors, *morph_tangents;
  int stride, vertex_count, morph_target_count;
  int width, height;
  float *buffer;
  int buf_size;

  morph_positions = gthree_geometry_get_morph_attributes (geometry, "position");
  if (morph_positions == NULL || morph_positions->len == 0)
    {
      g_clear_object (&priv->morph_texture);
      g_array_set_size (priv->morph_dependencies, 0);
      memset (priv->morph_lengths, 0, sizeof priv->morph_lengths);
      priv->morph_target_count = 0;
      priv->morph_texture_width = 0;
      priv->morph_texture_height = 0;
      priv->morph_texture_stride = 0;
      return;
    }

  morph_normals = gthree_geometry_get_morph_attributes (geometry, "normal");
  morph_colors = gthree_geometry_get_morph_attributes (geometry, "color");
  morph_tangents = gthree_geometry_get_morph_attributes (geometry, "tangent");
  GPtrArray *sources[] = { morph_positions, morph_normals, morph_colors, morph_tangents };
  if (priv->morph_texture && morph_dependencies_match (priv, sources))
    return;

  stride = 1;
  for (guint i = 1; i < G_N_ELEMENTS (sources); i++)
    if (sources[i] && sources[i]->len > 0)
      stride = i + 1;

  vertex_count = gthree_attribute_get_count (g_ptr_array_index (morph_positions, 0));
  morph_target_count = morph_positions->len;

  width = vertex_count * stride;
  height = 1;
  if (width > 4096)
    {
      height = (width + 4095) / 4096;
      width = 4096;
    }

  buf_size = width * height * 4 * morph_target_count;
  buffer = g_new0 (float, buf_size);

  for (int channel = 0; channel < stride; channel++)
    {
      GPtrArray *targets = sources[channel];
      if (!targets)
        continue;

      for (int i = 0; i < MIN (morph_target_count, (int) targets->len); i++)
        {
          GthreeAttribute *attribute = g_ptr_array_index (targets, i);
          int count = MIN (vertex_count, gthree_attribute_get_count (attribute));
          gboolean color = targets == morph_colors;
          gboolean rgba = color && gthree_attribute_get_item_size (attribute) == 4;
          int layer_offset = width * height * 4 * i;
          for (int j = 0; j < count; j++)
            {
              float *texel = buffer + layer_offset + (j * stride + channel) * 4;
              if (rgba)
                gthree_attribute_get_xyzw (attribute, j, &texel[0], &texel[1], &texel[2],
                                           &texel[3]);
              else
                {
                  gthree_attribute_get_xyz (attribute, j, &texel[0], &texel[1], &texel[2]);
                  if (color && !priv->morph_targets_relative)
                    texel[3] = 1;
                }
            }
        }
    }

  if (priv->morph_texture)
    gthree_raw_texture_set_data (priv->morph_texture, width, height, morph_target_count, buffer);
  else
    priv->morph_texture = gthree_raw_texture_new_2d_array (width, height, morph_target_count,
                                                           GL_RGBA32F, GL_RGBA, buffer);
  set_morph_dependencies (priv, sources);
  priv->morph_texture_width = width;
  priv->morph_texture_height = height;
  priv->morph_target_count = morph_target_count;
  priv->morph_texture_stride = stride;

  g_free (buffer);
}

GthreeRawTexture *
gthree_geometry_get_morph_texture (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_texture;
}

int
gthree_geometry_get_morph_texture_width (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_texture_width;
}

int
gthree_geometry_get_morph_texture_height (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_texture_height;
}

int
gthree_geometry_get_morph_target_count (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_target_count;
}

int
gthree_geometry_get_morph_texture_stride (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->morph_texture_stride;
}

/**
 * gthree_geometry_add_group:
 * @geometry: a geometry
 * @start: the first index, or the first vertex without an index buffer
 * @count: the number of indices or vertices in the group
 * @material_index: the zero-based slot in the mesh's material list
 *
 * Adds a draw group. A mesh with multiple materials uses the geometry's groups to choose a
 * material for each part of the draw. The draw range restricts which portion of each group
 * is drawn.
 */
void
gthree_geometry_add_group (GthreeGeometry *geometry, int start, int count, int material_index)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeGeometryGroup group = { start, count, material_index };

  g_array_append_val (priv->groups, group);
}

void
gthree_geometry_clear_groups (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  g_array_set_size (priv->groups, 0);
}

int
gthree_geometry_get_n_groups (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->groups->len;
}

/**
 * gthree_geometry_get_group:
 *
 * Returns: (transfer none) (skip):
 */
GthreeGeometryGroup *
gthree_geometry_get_group (GthreeGeometry *geometry, int index)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  g_assert (index < priv->groups->len);

  return &g_array_index (priv->groups, GthreeGeometryGroup, index);
}

/**
 * gthree_geometry_peek_groups:
 *
 * Returns: (transfer none) (skip):
 */
GthreeGeometryGroup *
gthree_geometry_peek_groups (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return (GthreeGeometryGroup *) priv->groups->data;
}

int
gthree_geometry_get_draw_range_start (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->draw_range_start;
}

/* -1 means no max */
int
gthree_geometry_get_draw_range_count (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->draw_range_count;
}

/* count -1 means no max */
/**
 * gthree_geometry_set_draw_range:
 * @geometry: a geometry
 * @start: the first index, or the first vertex without an index buffer
 * @count: the number of indices or vertices to draw
 *
 * Limits rendering to a contiguous portion of the geometry. The count is expressed in index
 * or vertex entries, even for triangle meshes.
 */
void
gthree_geometry_set_draw_range (GthreeGeometry *geometry, int start, int count)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  priv->draw_range_start = start;
  priv->draw_range_count = count;
}

static float
distance_sq (const graphene_vec3_t *p1, const graphene_vec3_t *p2)
{
  graphene_vec3_t delta;

  graphene_vec3_subtract (p1, p2, &delta);
  return graphene_vec3_dot (&delta, &delta);
}

static const float *
get_float_positions (GthreeAttribute *position)
{
  if (gthree_attribute_get_attribute_type (position) == GTHREE_ATTRIBUTE_TYPE_FLOAT)
    return gthree_attribute_peek_float (position);
  return NULL;
}

static inline void
get_bound_position (GthreeAttribute *position,
                    const float *floats,
                    int stride,
                    GthreeAttribute *base,
                    int index,
                    graphene_vec3_t *point)
{
  if (floats)
    graphene_vec3_init_from_float (point, floats + index * stride);
  else
    gthree_attribute_get_vec3 (position, index, point);

  if (base)
    {
      graphene_vec3_t origin;
      gthree_attribute_get_vec3 (base, index, &origin);
      graphene_vec3_add (&origin, point, point);
    }
}

static void
expand_box_from_points (graphene_box_t *box, GthreeAttribute *position, GthreeAttribute *base)
{
  int n_points = gthree_attribute_get_count (position);
  int stride = gthree_attribute_get_stride (position);
  const float *floats = get_float_positions (position);
  if (base)
    n_points = MIN (n_points, gthree_attribute_get_count (base));

  for (int i = 0; i < n_points; i++)
    {
      graphene_vec3_t v;
      get_bound_position (position, floats, stride, base, i, &v);
      graphene_box_expand_vec3 (box, &v, box);
    }
}

static float
get_max_radius_sq_from_points (graphene_vec3_t *center,
                               GthreeAttribute *position,
                               GthreeAttribute *base)
{
  int n_points = gthree_attribute_get_count (position);
  int stride = gthree_attribute_get_stride (position);
  const float *floats = get_float_positions (position);
  float max_radius_sq = 0.f;
  if (base)
    n_points = MIN (n_points, gthree_attribute_get_count (base));

  for (int i = 0; i < n_points; i++)
    {
      graphene_vec3_t p;
      get_bound_position (position, floats, stride, base, i, &p);
      max_radius_sq = fmaxf (max_radius_sq, distance_sq (center, &p));
    }
  return max_radius_sq;
}

/**
 * gthree_geometry_get_bounding_sphere:
 * @geometry: a geometry
 *
 * Gets the bounding sphere in geometry coordinates, computing it on first use. Culling and
 * picking can use this sphere as an initial bounds test.
 *
 * Returns: (transfer none): the cached bounding sphere
 */
const graphene_sphere_t *
gthree_geometry_get_bounding_sphere (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (!priv->bounding_sphere_set)
    {
      GthreeAttribute *position = gthree_geometry_get_position (geometry);
      GPtrArray *morph_attributes = gthree_geometry_get_morph_attributes (geometry, "position");

      if (position)
        {
          graphene_vec3_t size;
          graphene_vec3_t center;
          graphene_vec3_t min;
          graphene_point3d_t pt;
          float max_radius_sq = 0.f;
          const graphene_box_t *bbox = gthree_geometry_get_bounding_box (geometry);

          graphene_box_get_size (bbox, &size);
          graphene_box_get_min (bbox, &pt);
          graphene_point3d_to_vec3 (&pt, &min);

          graphene_vec3_scale (&size, 0.5f, &center);
          graphene_vec3_add (&center, &min, &center);

          max_radius_sq = get_max_radius_sq_from_points (&center, position, NULL);
          if (morph_attributes)
            {
              for (int i = 0; i < morph_attributes->len; i++)
                {
                  GthreeAttribute *attr = g_ptr_array_index (morph_attributes, i);
                  GthreeAttribute *base = priv->morph_targets_relative ? position : NULL;
                  max_radius_sq =
                      fmaxf (max_radius_sq, get_max_radius_sq_from_points (&center, attr, base));
                }
            }

          graphene_sphere_init (&priv->bounding_sphere,
                                graphene_point3d_init_from_vec3 (&pt, &center),
                                sqrtf (max_radius_sq));
        }
      else
        {
          graphene_point3d_t zero = { 0, 0, 0 };
          graphene_sphere_init (&priv->bounding_sphere, &zero, 0);
        }

      priv->bounding_sphere_set = TRUE;
    }

  return &priv->bounding_sphere;
}

void
gthree_geometry_set_bounding_sphere (GthreeGeometry *geometry, const graphene_sphere_t *sphere)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  priv->bounding_sphere_set = TRUE;
  priv->bounding_sphere = *sphere;
}

/**
 * gthree_geometry_get_bounding_box:
 * @geometry: a geometry
 *
 * Gets the axis-aligned bounds in geometry coordinates, computing them on first use from the
 * position data. Call gthree_geometry_invalidate_bounds() after editing positions if the
 * cached bounds are stale.
 *
 * Returns: (transfer none): the cached bounding box
 */
const graphene_box_t *
gthree_geometry_get_bounding_box (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  if (!priv->bounding_box_set)
    {
      GthreeAttribute *position = gthree_geometry_get_position (geometry);
      GPtrArray *morph_attributes = gthree_geometry_get_morph_attributes (geometry, "position");
      graphene_box_t box;

      graphene_box_init_from_box (&box, graphene_box_empty ());

      if (position)
        {
          expand_box_from_points (&box, position, NULL);
          if (morph_attributes)
            {
              for (int i = 0; i < morph_attributes->len; i++)
                {
                  GthreeAttribute *attr = g_ptr_array_index (morph_attributes, i);
                  GthreeAttribute *base = priv->morph_targets_relative ? position : NULL;
                  expand_box_from_points (&box, attr, base);
                }
            }
        }
      priv->bounding_box = box;
      priv->bounding_box_set = TRUE;
    }

  return &priv->bounding_box;
}

void
gthree_geometry_set_bounding_box (GthreeGeometry *geometry, const graphene_box_t *box)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);

  priv->bounding_box = *box;
  priv->bounding_box_set = TRUE;
}

void
gthree_geometry_normalize_normals (GthreeGeometry *geometry)
{
  GthreeAttribute *normal = gthree_geometry_get_normal (geometry);
  if (normal == NULL)
    return;

  int count = gthree_attribute_get_count (normal);
  g_autoptr(GthreeAttribute) result = NULL;
  if (gthree_attribute_get_attribute_type (normal) != GTHREE_ATTRIBUTE_TYPE_FLOAT)
    result = gthree_attribute_new ("normal", GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 3, FALSE);
  else
    result = g_object_ref (normal);

  for (int i = 0; i < count; i++)
    {
      graphene_vec3_t n;
      gthree_attribute_get_vec3 (normal, i, &n);
      graphene_vec3_normalize (&n, &n);
      gthree_attribute_set_vec3 (result, i, &n);
    }

  if (result != normal)
    gthree_geometry_add_attribute (geometry, "normal", result);
  gthree_attribute_set_needs_update (result);
}

/**
 * gthree_geometry_compute_vertex_normals:
 * @geometry: a geometry
 *
 * Recomputes the normal attribute from triangle positions. For indexed geometry, triangles
 * that share an index contribute to the same vertex normal. For non-indexed geometry,
 * consecutive triples of vertices receive face normals.
 */
void
gthree_geometry_compute_vertex_normals (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeAttribute *position;
  GthreeAttribute *normal;
  int i, vertex_count;
  int vA, vB, vC;
  graphene_vec3_t pA, pB, pC, cb, ab;
  graphene_point3d_t *nA, *nB, *nC;

  position = gthree_geometry_get_position (geometry);
  if (position == NULL)
    return;

  vertex_count = gthree_attribute_get_count (position);

  normal = gthree_geometry_get_normal (geometry);
  if (normal == NULL || gthree_attribute_get_count (normal) != vertex_count ||
      gthree_attribute_get_attribute_type (normal) != GTHREE_ATTRIBUTE_TYPE_FLOAT)
    {
      normal = gthree_attribute_new ("normal", GTHREE_ATTRIBUTE_TYPE_FLOAT, vertex_count, 3, FALSE);
      gthree_geometry_add_attribute (geometry, "normal", normal);
      g_object_unref (normal); // Its owned by geometry anyway
    }
  else
    {
      // reset existing normals to zero
      for (i = 0; i < vertex_count; i++)
        gthree_attribute_set_xyz (normal, i, 0, 0, 0);
    }

  if (priv->index)
    {
      int index_count = gthree_attribute_get_count (priv->index);
      for (i = 0; i < index_count; i += 3)
        {
          vA = gthree_attribute_get_uint (priv->index, i + 0);
          vB = gthree_attribute_get_uint (priv->index, i + 1);
          vC = gthree_attribute_get_uint (priv->index, i + 2);

          gthree_attribute_get_vec3 (position, vA, &pA);
          gthree_attribute_get_vec3 (position, vB, &pB);
          gthree_attribute_get_vec3 (position, vC, &pC);

          graphene_vec3_subtract (&pC, &pB, &cb);
          graphene_vec3_subtract (&pA, &pB, &ab);
          graphene_vec3_cross (&cb, &ab, &cb);

          nA = gthree_attribute_peek_point3d_at (normal, vA);
          nA->x += graphene_vec3_get_x (&cb);
          nA->y += graphene_vec3_get_y (&cb);
          nA->z += graphene_vec3_get_z (&cb);

          nB = gthree_attribute_peek_point3d_at (normal, vB);
          nB->x += graphene_vec3_get_x (&cb);
          nB->y += graphene_vec3_get_y (&cb);
          nB->z += graphene_vec3_get_z (&cb);

          nC = gthree_attribute_peek_point3d_at (normal, vC);
          nC->x += graphene_vec3_get_x (&cb);
          nC->y += graphene_vec3_get_y (&cb);
          nC->z += graphene_vec3_get_z (&cb);
        }
    }
  else
    {
      // non-indexed elements (unconnected triangle soup)
      for (i = 0; i < vertex_count; i += 3)
        {
          gthree_attribute_get_vec3 (position, i + 0, &pA);
          gthree_attribute_get_vec3 (position, i + 1, &pB);
          gthree_attribute_get_vec3 (position, i + 2, &pC);

          graphene_vec3_subtract (&pC, &pB, &cb);
          graphene_vec3_subtract (&pA, &pB, &ab);
          graphene_vec3_cross (&cb, &ab, &cb);

          nA = gthree_attribute_peek_point3d_at (normal, i + 0);
          nA->x += graphene_vec3_get_x (&cb);
          nA->y += graphene_vec3_get_y (&cb);
          nA->z += graphene_vec3_get_z (&cb);

          nB = gthree_attribute_peek_point3d_at (normal, i + 1);
          nB->x += graphene_vec3_get_x (&cb);
          nB->y += graphene_vec3_get_y (&cb);
          nB->z += graphene_vec3_get_z (&cb);

          nC = gthree_attribute_peek_point3d_at (normal, i + 2);
          nC->x += graphene_vec3_get_x (&cb);
          nC->y += graphene_vec3_get_y (&cb);
          nC->z += graphene_vec3_get_z (&cb);
        }
    }

  gthree_geometry_normalize_normals (geometry);
}

void
gthree_geometry_update (GthreeGeometry *geometry, GthreeRenderer *renderer)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeAttribute *attribute;
  GHashTableIter iter;

  if (priv->index)
    gthree_attribute_update (priv->index, renderer, GL_ELEMENT_ARRAY_BUFFER);
  if (priv->wireframe_index)
    gthree_attribute_update (priv->wireframe_index, renderer, GL_ELEMENT_ARRAY_BUFFER);

  g_hash_table_iter_init (&iter, priv->attributes);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &attribute))
    gthree_attribute_update (attribute, renderer, GL_ARRAY_BUFFER);
}

void
gthree_geometry_fill_render_list (GthreeGeometry *geometry,
                                  GthreeRenderList *list,
                                  GthreeMaterial *material,
                                  GPtrArray *materials,
                                  GthreeObject *object)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GthreeMaterial *resolved_material = NULL;
  int i;

  if (materials != NULL && materials->len > 1 && priv->groups->len > 0)
    {
      for (i = 0; i < priv->groups->len; i++)
        {
          GthreeGeometryGroup *group = &g_array_index (priv->groups, GthreeGeometryGroup, i);

          resolved_material = NULL;
          if (group->material_index < materials->len)
            resolved_material = g_ptr_array_index (materials, group->material_index);

          if (resolved_material)
            gthree_render_list_push (list, object, geometry, resolved_material, group);
        }
    }
  else
    {
      if (materials && materials->len > 0)
        resolved_material = g_ptr_array_index (materials, 0);

      if (resolved_material == NULL)
        resolved_material = material;

      if (resolved_material)
        gthree_render_list_push (list, object, geometry, resolved_material, NULL);
    }
}

graphene_point3d_t *
parse_point3 (JsonArray *array, graphene_point3d_t *point)
{
  point->x = json_array_get_double_element (array, 0);
  point->y = json_array_get_double_element (array, 1);
  point->z = json_array_get_double_element (array, 2);
  return point;
}

graphene_sphere_t *
parse_sphere (JsonObject *obj, graphene_sphere_t *sphere)
{
  double radius = json_object_get_double_member (obj, "radius");
  JsonArray *centerj = json_object_get_array_member (obj, "center");
  graphene_point3d_t center;

  parse_point3 (centerj, &center);

  return graphene_sphere_init (sphere, &center, radius);
}

GthreeGeometry *
gthree_geometry_parse_json (JsonObject *root, GError **error)
{
  JsonObject *data, *attributes = NULL;
  JsonArray *groups = NULL;
  JsonObject *index_j = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  GthreeGeometryPrivate *priv;

  geometry = gthree_geometry_new ();
  priv = gthree_geometry_get_instance_private (geometry);

  if (json_object_has_member (root, "isInstancedBufferGeometry"))
    g_error ("instanced buffers not supported");

  data = json_object_get_object_member (root, "data");

  if (json_object_has_member (data, "index"))
    index_j = json_object_get_object_member (data, "index");

  if (index_j != NULL)
    {
      g_autoptr(GthreeAttribute) index = gthree_attribute_parse_json (index_j, "index", 1, error);
      if (!index)
        return NULL;
      gthree_geometry_set_index (geometry, index);
    }

  if (json_object_has_member (data, "attributes"))
    {
      g_autoptr(GList) members = NULL;
      GList *l;

      attributes = json_object_get_object_member (data, "attributes");

      if (attributes != NULL)
        members = json_object_get_members (attributes);

      for (l = members; l != NULL; l = l->next)
        {
          const char *name = l->data;
          JsonObject *attribute_j = json_object_get_object_member (attributes, name);
          g_autoptr(GthreeAttribute) attribute =
              gthree_attribute_parse_json (attribute_j, name, 0, error);
          if (!attribute)
            return NULL;
          gthree_geometry_add_attribute (geometry, name, attribute);
        }
    }

  JsonNode *morph_node = json_object_get_member (data, "morphAttributes");
  if (morph_node)
    {
      if (!JSON_NODE_HOLDS_OBJECT (morph_node))
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Invalid BufferGeometry morphAttributes");
          return NULL;
        }

      JsonObject *morph_attributes = json_node_get_object (morph_node);
      g_autoptr(GList) members = json_object_get_members (morph_attributes);

      for (GList *l = members; l != NULL; l = l->next)
        {
          const char *semantic = l->data;
          JsonNode *list = json_object_get_member (morph_attributes, semantic);

          if (!JSON_NODE_HOLDS_ARRAY (list))
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Invalid BufferGeometry morph attribute list '%s'", semantic);
              return NULL;
            }

          JsonArray *targets = json_node_get_array (list);
          for (guint i = 0; i < json_array_get_length (targets); i++)
            {
              JsonNode *entry = json_array_get_element (targets, i);
              if (!JSON_NODE_HOLDS_OBJECT (entry))
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Invalid BufferGeometry morph attribute '%s' at index %u", semantic,
                               i);
                  return NULL;
                }

              JsonObject *target = json_node_get_object (entry);
              JsonNode *name_node = json_object_get_member (target, "name");
              const char *name = name_node && json_node_get_value_type (name_node) == G_TYPE_STRING
                                     ? json_node_get_string (name_node) : NULL;
              g_autofree char *index_name = NULL;
              if (!name || !*name)
                {
                  index_name = g_strdup_printf ("%u", i);
                  name = index_name;
                }
              g_autoptr(GthreeAttribute) attribute =
                  gthree_attribute_parse_json (target, name, 0, error);
              if (!attribute)
                return NULL;
              gthree_geometry_add_morph_attribute (geometry, semantic, attribute);
            }
        }
    }

  if (json_object_has_member (data, "morphTargetsRelative"))
    gthree_geometry_set_morph_targets_relative (
        geometry, json_object_get_boolean_member (data, "morphTargetsRelative"));

  if (json_object_has_member (data, "groups"))
    groups = json_object_get_array_member (data, "groups");
  else if (json_object_has_member (data, "drawcalls"))
    groups = json_object_get_array_member (data, "drawcalls");
  else if (json_object_has_member (data, "offsets"))
    groups = json_object_get_array_member (data, "offsets");

  if (groups)
    {
      guint len = json_array_get_length (groups);
      guint i;

      for (i = 0; i < len; i++)
        {
          JsonObject *group = json_array_get_object_element (groups, i);
          gint64 start = json_object_get_int_member (group, "start");
          gint64 count = json_object_get_int_member (group, "count");
          gint64 material_index = json_object_get_int_member (group, "materialIndex");

          gthree_geometry_add_group (geometry, start, count, material_index);
        }
    }

  if (json_object_has_member (data, "boundingSphere"))
    {
      JsonObject *bs = json_object_get_object_member (data, "boundingSphere");

      parse_sphere (bs, &priv->bounding_sphere);
      priv->bounding_sphere_set = TRUE;
    }

  // TODO: Preserve the JSON name when geometry has a name API.

  return g_steal_pointer (&geometry);
}

/**
 * gthree_geometry_set_instance_count:
 * @geometry: a geometry
 * @count: number of instances, or -1 for ordinary rendering
 */
void
gthree_geometry_set_instance_count (GthreeGeometry *geometry, int count)
{
  g_return_if_fail (count >= -1);
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  priv->instance_count = count;
}

int
gthree_geometry_get_instance_count (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  return priv->instance_count;
}

int
gthree_geometry_get_max_instance_count (GthreeGeometry *geometry)
{
  GthreeGeometryPrivate *priv = gthree_geometry_get_instance_private (geometry);
  GHashTableIter iter;
  gpointer value;
  int count = G_MAXINT;
  g_hash_table_iter_init (&iter, priv->attributes);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      GthreeAttribute *attribute = value;
      guint divisor = gthree_attribute_get_divisor (attribute);
      if (divisor)
        count = MIN (count, MIN ((guint64) gthree_attribute_get_count (attribute) * divisor, G_MAXINT));
    }
  return count;
}
