#include <math.h>
#include <epoxy/gl.h>

#include "gthreeuniforms.h"
#include "gthreeprivate.h"

#define GTHREE_DEFINE_QUARK(name) G_DEFINE_QUARK (name, gthree_uniform_##name)
#include "gthreeuniformquarks.inc"
#undef GTHREE_DEFINE_QUARK

struct _GthreeUniform {
  GQuark name;
  GthreeUniformType type;
  gint location;
  gboolean needs_update;
  gboolean value_overridden;
  GQuark transform_name;
  guint64 layout_version;
  union {
    float floats[4];
    int ints[4];
    float *more_floats; /* Used for matrix types w/ 9/16 floats */
    GArray *array;
    GthreeTexture *texture;
    GPtrArray *ptr_array;
  } value;
};

typedef struct {
  GHashTable *hash;
  guint64 version;
  GPtrArray *nested;
  GthreeUniforms *source;
} GthreeUniformsPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeUniforms, gthree_uniforms, G_TYPE_OBJECT);

static guint64 next_uniforms_version;

static void gthree_uniform_free (GthreeUniform *uniform);
static void
uniform_load_value (GthreeUniform *binding, GthreeUniform *value, GthreeRenderer *renderer);
static GthreeUniform *gthree_uniform_clone (GthreeUniform *uniform);
static void gthree_uniforms_init_libs ();

GthreeUniforms *
gthree_uniforms_new (void)
{
  GthreeUniforms *uniforms;

  uniforms = g_object_new (gthree_uniforms_get_type (), NULL);

  return uniforms;
}

static void
gthree_uniforms_init (GthreeUniforms *uniforms)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);

  priv->hash = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL,
                                      (GDestroyNotify) gthree_uniform_free);
  priv->nested = g_ptr_array_new ();
}

static void
gthree_uniforms_finalize (GObject *obj)
{
  GthreeUniforms *uniforms = GTHREE_UNIFORMS (obj);
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);

  g_hash_table_destroy (priv->hash);
  g_ptr_array_unref (priv->nested);
  g_clear_object (&priv->source);

  G_OBJECT_CLASS (gthree_uniforms_parent_class)->finalize (obj);
}

static void
gthree_uniforms_class_init (GthreeUniformsClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_uniforms_finalize;

  gthree_uniforms_init_libs ();
}

void
gthree_uniforms_add (GthreeUniforms *uniforms, GthreeUniform *uniform)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);

  GthreeUniform *old = g_hash_table_lookup (priv->hash, GINT_TO_POINTER (uniform->name));
  if (old && old->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY)
    g_ptr_array_remove_fast (priv->nested, old);
  g_hash_table_replace (priv->hash, GINT_TO_POINTER (uniform->name), uniform);
  if (uniform->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY)
    g_ptr_array_add (priv->nested, uniform);
  priv->version = ++next_uniforms_version;
}

/**
 * gthree_uniforms_lookup:
 *
 * Returns: (transfer none) (skip):
 */
GthreeUniform *
gthree_uniforms_lookup (GthreeUniforms *uniforms, GQuark name)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);

  return g_hash_table_lookup (priv->hash, GINT_TO_POINTER (name));
}

/**
 * gthree_uniforms_get_all:
 *
 * Returns: (transfer container) (element-type GthreeUniform): a new list of borrowed uniforms
 */
GList *
gthree_uniforms_get_all (GthreeUniforms *uniforms)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GList *all;
  GHashTableIter iter;
  gpointer value;

  all = NULL;
  g_hash_table_iter_init (&iter, priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      GthreeUniform *uniform = value;
      all = g_list_prepend (all, uniform);
    }

  return all;
}

/**
 * gthree_uniforms_lookup_from_string:
 *
 * Returns: (transfer none) (skip):
 */
GthreeUniform *
gthree_uniforms_lookup_from_string (GthreeUniforms *uniforms, const char *name)
{
  return gthree_uniforms_lookup (uniforms, g_quark_from_string (name));
}

/**
 * gthree_uniforms_clone:
 *
 * Returns: (transfer full):
 */
GthreeUniforms *
gthree_uniforms_clone (GthreeUniforms *uniforms)
{
  GthreeUniforms *clone;

  clone = gthree_uniforms_new ();
  gthree_uniforms_merge (clone, uniforms);

  return clone;
}

GthreeUniforms *
gthree_uniforms_new_overlay (GthreeUniforms *source)
{
  GthreeUniforms *uniforms = gthree_uniforms_new ();
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GthreeUniformsPrivate *source_priv = gthree_uniforms_get_instance_private (source);
  GHashTableIter iter;
  GthreeUniform *src;

  priv->source = g_object_ref (source);
  g_hash_table_iter_init (&iter, source_priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &src))
    {
      GthreeUniform *slot = gthree_uniform_newq (src->name, src->type);
      slot->location = -1;
      if (src->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY)
        {
          slot->location = 0;
          slot->value.ptr_array = g_ptr_array_new_with_free_func (g_object_unref);
          for (guint i = 0; src->value.ptr_array && i < src->value.ptr_array->len; i++)
            g_ptr_array_add (slot->value.ptr_array, gthree_uniforms_new_overlay (g_ptr_array_index (
                                                        src->value.ptr_array, i)));
        }
      gthree_uniforms_add (uniforms, slot);
    }
  return uniforms;
}

void
gthree_uniforms_merge (GthreeUniforms *uniforms, GthreeUniforms *source)
{
  GthreeUniformsPrivate *source_priv = gthree_uniforms_get_instance_private (source);
  GHashTableIter iter;
  GthreeUniform *uniform;

  g_hash_table_iter_init (&iter, source_priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &uniform))
    gthree_uniforms_add (uniforms, gthree_uniform_clone (uniform));
}

static void
update_locations (GthreeUniforms *uniforms, GthreeProgram *program, const char *prefix)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GHashTableIter iter;
  GthreeUniform *uniform;

  g_hash_table_iter_init (&iter, priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &uniform))
    {
      const char *name = gthree_uniform_get_name (uniform);
      if (uniform->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY)
        {
          uniform->location = 0;
          for (guint i = 0; uniform->value.ptr_array && i < uniform->value.ptr_array->len; i++)
            {
              g_autofree char *child_prefix = g_strdup_printf ("%s%s[%u].", prefix, name, i);
              update_locations (g_ptr_array_index (uniform->value.ptr_array, i), program,
                                child_prefix);
            }
        }
      else
        {
          g_autofree char *full_name = g_strdup_printf (
              "%s%s%s", prefix, name, gthree_uniform_is_array (uniform) ? "[0]" : "");
          uniform->location =
              gthree_program_lookup_uniform_location_from_string (program, full_name);
        }
    }
}

void
gthree_uniforms_update_locations (GthreeUniforms *uniforms, GthreeProgram *program)
{
  update_locations (uniforms, program, "");
}

void
gthree_uniforms_load (GthreeUniforms *uniforms, GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GHashTableIter iter;
  GthreeUniform *uniform;

  g_hash_table_iter_init (&iter, priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &uniform))
    {
      GthreeUniform *value = uniform;
      if (priv->source && !uniform->value_overridden)
        value = gthree_uniforms_lookup (priv->source, uniform->name);
      if (value)
        uniform_load_value (uniform, value, renderer);
    }
}

void
gthree_uniforms_update_texture_transforms (GthreeUniforms *uniforms)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GHashTableIter iter;
  GthreeUniform *uniform;

  g_hash_table_iter_init (&iter, priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &uniform))
    if (uniform->type == GTHREE_UNIFORM_TYPE_TEXTURE && uniform->value.texture)
      {
        graphene_matrix_t matrix;
        if (!uniform->transform_name)
          {
            g_autofree char *name =
                g_strconcat (g_quark_to_string (uniform->name), "Transform", NULL);
            uniform->transform_name = g_quark_from_string (name);
          }
        GthreeUniform *transform = gthree_uniforms_lookup (uniforms, uniform->transform_name);
        if (transform)
          {
            gthree_texture_get_uv_transform (uniform->value.texture, &matrix);
            gthree_uniform_set_matrix3 (transform, &matrix);
          }
      }

  GthreeUniform *points_transform = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (uvTransform));
  GthreeUniform *map = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (map));
  if (!map || !map->value.texture)
    map = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (alphaMap));
  if (points_transform && map && map->type == GTHREE_UNIFORM_TYPE_TEXTURE && map->value.texture)
    {
      graphene_matrix_t matrix;
      gthree_texture_get_uv_transform (map->value.texture, &matrix);
      gthree_uniform_set_matrix3 (points_transform, &matrix);
    }
}

void
gthree_uniforms_set_float (GthreeUniforms *uniforms, const char *name, double value)
{
  gthree_uniforms_setq_float (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_float (GthreeUniforms *uniforms, GQuark name, double value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_float (uniform, value);
}

/**
 * gthree_uniforms_set_float_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_set_float_array (GthreeUniforms *uniforms, const char *name, GArray *array)
{
  gthree_uniforms_setq_float_array (uniforms, g_quark_from_string (name), array);
}

/**
 * gthree_uniforms_setq_float_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_setq_float_array (GthreeUniforms *uniforms, GQuark name, GArray *array)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_float_array (uniform, array);
}

/**
 * gthree_uniforms_set_float3_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_set_float3_array (GthreeUniforms *uniforms, const char *name, GArray *array)
{
  gthree_uniforms_setq_float3_array (uniforms, g_quark_from_string (name), array);
}

/**
 * gthree_uniforms_setq_float3_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_setq_float3_array (GthreeUniforms *uniforms, GQuark name, GArray *array)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_float3_array (uniform, array);
}

/**
 * gthree_uniforms_set_matrix4_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_set_matrix4_array (GthreeUniforms *uniforms, const char *name, GArray *array)
{
  gthree_uniforms_setq_matrix4_array (uniforms, g_quark_from_string (name), array);
}

/**
 * gthree_uniforms_setq_matrix4_array:
 * @array: (element-type float):
 */
void
gthree_uniforms_setq_matrix4_array (GthreeUniforms *uniforms, GQuark name, GArray *array)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_matrix4_array (uniform, array);
}

void
gthree_uniforms_set_int (GthreeUniforms *uniforms, const char *name, int value)
{
  gthree_uniforms_setq_int (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_int (GthreeUniforms *uniforms, GQuark name, int value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_int (uniform, value);
}

void
gthree_uniforms_set_vec4 (GthreeUniforms *uniforms, const char *name, const graphene_vec4_t *value)
{
  gthree_uniforms_setq_vec4 (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_vec4 (GthreeUniforms *uniforms, GQuark name, const graphene_vec4_t *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_vec4 (uniform, value);
}

void
gthree_uniforms_set_vec3 (GthreeUniforms *uniforms, const char *name, const graphene_vec3_t *value)
{
  gthree_uniforms_setq_vec3 (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_vec3 (GthreeUniforms *uniforms, GQuark name, const graphene_vec3_t *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_vec3 (uniform, value);
}

void
gthree_uniforms_set_vec2 (GthreeUniforms *uniforms, const char *name, const graphene_vec2_t *value)
{
  gthree_uniforms_setq_vec2 (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_vec2 (GthreeUniforms *uniforms, GQuark name, const graphene_vec2_t *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_vec2 (uniform, value);
}

void
gthree_uniforms_set_texture (GthreeUniforms *uniforms, const char *name, GthreeTexture *value)
{
  gthree_uniforms_setq_texture (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_texture (GthreeUniforms *uniforms, GQuark name, GthreeTexture *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_texture (uniform, value);
}

/**
 * gthree_uniforms_set_texture_array:
 * @value: (element-type GthreeTexture):
 */
void
gthree_uniforms_set_texture_array (GthreeUniforms *uniforms, const char *name, GPtrArray *value)
{
  gthree_uniforms_setq_texture_array (uniforms, g_quark_from_string (name), value);
}

/**
 * gthree_uniforms_setq_texture_array:
 * @value: (element-type GthreeTexture):
 */
void
gthree_uniforms_setq_texture_array (GthreeUniforms *uniforms, GQuark name, GPtrArray *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_texture_array (uniform, value);
}

/**
 * gthree_uniforms_set_uarray:
 * @uarray: (element-type GthreeUniforms):
 */
void
gthree_uniforms_set_uarray (GthreeUniforms *uniforms,
                            const char *name,
                            GPtrArray *uarray,
                            gboolean update_existing)
{
  gthree_uniforms_setq_uarray (uniforms, g_quark_from_string (name), uarray, update_existing);
}

/**
 * gthree_uniforms_setq_uarray:
 * @uarray: (element-type GthreeUniforms):
 */
void
gthree_uniforms_setq_uarray (GthreeUniforms *uniforms,
                             GQuark name,
                             GPtrArray *uarray,
                             gboolean update_existing)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_uarray (uniform, uarray, update_existing);
}

void
gthree_uniforms_copy_values (GthreeUniforms *uniforms, GthreeUniforms *source)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  GthreeUniformsPrivate *source_priv = gthree_uniforms_get_instance_private (source);
  GHashTableIter iter;
  GthreeUniform *src_uniform;

  g_hash_table_iter_init (&iter, source_priv->hash);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &src_uniform))
    {
      GthreeUniform *dst_uniform =
          g_hash_table_lookup (priv->hash, GINT_TO_POINTER (src_uniform->name));

      if (dst_uniform == NULL)
        g_warning ("gthree_uniforms_copy_values, dst has no %s uniform",
                   gthree_uniform_get_name (src_uniform));
      else
        gthree_uniform_copy_value (dst_uniform, src_uniform);
    }
}

guint64
gthree_uniforms_get_version (GthreeUniforms *uniforms)
{
  GthreeUniformsPrivate *priv = gthree_uniforms_get_instance_private (uniforms);
  guint64 version = priv->version;
  for (guint i = 0; i < priv->nested->len; i++)
    {
      GthreeUniform *uniform = g_ptr_array_index (priv->nested, i);
      version = MAX (version, uniform->layout_version);
      for (guint j = 0; uniform->value.ptr_array && j < uniform->value.ptr_array->len; j++)
        version = MAX (
            version, gthree_uniforms_get_version (g_ptr_array_index (uniform->value.ptr_array, j)));
    }
  return version;
}

GthreeUniform *
gthree_uniform_newq (GQuark name, GthreeUniformType type)
{
  GthreeUniform *uniform = g_slice_new0 (GthreeUniform);

  uniform->name = name;
  uniform->type = type;
  uniform->location = 0;
  uniform->needs_update = TRUE;

  return uniform;
}

const char *
gthree_uniform_get_name (GthreeUniform *uniform)
{
  return g_quark_to_string (uniform->name);
}

GQuark
gthree_uniform_get_qname (GthreeUniform *uniform)
{
  return uniform->name;
}

GthreeUniformType
gthree_uniform_get_type (GthreeUniform *uniform)
{
  return uniform->type;
}

GthreeUniform *
gthree_uniform_new (const char *name, GthreeUniformType type)
{
  return gthree_uniform_newq (g_quark_from_string (name), type);
}

static void
gthree_uniform_free (GthreeUniform *uniform)
{
  switch (uniform->type)
    {
    case GTHREE_UNIFORM_TYPE_MATRIX3:
    case GTHREE_UNIFORM_TYPE_MATRIX4:
      g_free (uniform->value.more_floats);
      break;

    case GTHREE_UNIFORM_TYPE_INT_ARRAY:
    case GTHREE_UNIFORM_TYPE_INT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT2_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC2_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC3_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC4_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX3_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY:
      if (uniform->value.array)
        g_array_unref (uniform->value.array);
      break;
    case GTHREE_UNIFORM_TYPE_TEXTURE:
      g_clear_object (&uniform->value.texture);
      break;
    case GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY:
    case GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY:
      if (uniform->value.ptr_array)
        g_ptr_array_unref (uniform->value.ptr_array);
      break;
    case GTHREE_UNIFORM_TYPE_INT:
    case GTHREE_UNIFORM_TYPE_FLOAT:
    case GTHREE_UNIFORM_TYPE_FLOAT2:
    case GTHREE_UNIFORM_TYPE_FLOAT3:
    case GTHREE_UNIFORM_TYPE_FLOAT4:
    case GTHREE_UNIFORM_TYPE_VECTOR2:
    case GTHREE_UNIFORM_TYPE_VECTOR3:
    case GTHREE_UNIFORM_TYPE_VECTOR4:
      /* Do nothing */
      break;
    }

  g_slice_free (GthreeUniform, uniform);
}

void
gthree_uniform_set_location (GthreeUniform *uniform, int location)
{
  uniform->location = location;
}

gboolean
gthree_uniform_is_array (GthreeUniform *uniform)
{
  switch (uniform->type)
    {
    case GTHREE_UNIFORM_TYPE_INT_ARRAY:
    case GTHREE_UNIFORM_TYPE_INT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT2_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC2_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC3_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC4_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX3_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY:
    case GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY:
    case GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY:
      return TRUE;

    default:
    case GTHREE_UNIFORM_TYPE_TEXTURE:
    case GTHREE_UNIFORM_TYPE_INT:
    case GTHREE_UNIFORM_TYPE_FLOAT:
    case GTHREE_UNIFORM_TYPE_FLOAT2:
    case GTHREE_UNIFORM_TYPE_FLOAT3:
    case GTHREE_UNIFORM_TYPE_FLOAT4:
    case GTHREE_UNIFORM_TYPE_VECTOR2:
    case GTHREE_UNIFORM_TYPE_VECTOR3:
    case GTHREE_UNIFORM_TYPE_VECTOR4:
    case GTHREE_UNIFORM_TYPE_MATRIX3:
    case GTHREE_UNIFORM_TYPE_MATRIX4:
      return FALSE;
    }
}

void
gthree_uniform_set_needs_update (GthreeUniform *uniform, gboolean needs_update)
{
  uniform->needs_update = needs_update;
}

static void
maybe_g_object_unref (gpointer object)
{
  if (object)
    g_object_unref (object);
}

void
gthree_uniform_copy_value (GthreeUniform *uniform, GthreeUniform *source)
{
  g_return_if_fail (uniform->type == source->type);
  if (uniform == source)
    return;

  uniform->value_overridden = TRUE;
  switch (uniform->type)
    {
    case GTHREE_UNIFORM_TYPE_INT_ARRAY:
    case GTHREE_UNIFORM_TYPE_INT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT2_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY:
    case GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC2_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC3_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC4_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX3_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY:
      if (source->value.array)
        {
          gsize size = g_array_get_element_size (source->value.array);
          if (uniform->value.array && g_array_get_element_size (uniform->value.array) != size)
            g_clear_pointer (&uniform->value.array, g_array_unref);
          if (!uniform->value.array)
            uniform->value.array = g_array_new (FALSE, FALSE, size);
          g_array_set_size (uniform->value.array, source->value.array->len);
          memcpy (uniform->value.array->data, source->value.array->data,
                  source->value.array->len * size);
        }
      else
        g_clear_pointer (&uniform->value.array, g_array_unref);
      break;
    case GTHREE_UNIFORM_TYPE_TEXTURE:
      g_set_object (&uniform->value.texture, source->value.texture);
      break;
    case GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY:
      if (source->value.ptr_array)
        gthree_uniform_set_texture_array (uniform, source->value.ptr_array);
      else
        g_clear_pointer (&uniform->value.ptr_array, g_ptr_array_unref);
      break;
    case GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY:
      if ((uniform->value.ptr_array ? uniform->value.ptr_array->len : 0) !=
          (source->value.ptr_array ? source->value.ptr_array->len : 0))
        uniform->layout_version = ++next_uniforms_version;
      if (source->value.ptr_array)
        {
          if (!uniform->value.ptr_array)
            uniform->value.ptr_array = g_ptr_array_new_with_free_func (g_object_unref);
          guint count = source->value.ptr_array->len;
          if (uniform->value.ptr_array->len > count)
            g_ptr_array_set_size (uniform->value.ptr_array, count);
          for (guint i = 0; i < count; i++)
            {
              GthreeUniforms *src = g_ptr_array_index (source->value.ptr_array, i);
              if (i < uniform->value.ptr_array->len)
                gthree_uniforms_copy_values (g_ptr_array_index (uniform->value.ptr_array, i), src);
              else
                g_ptr_array_add (uniform->value.ptr_array, gthree_uniforms_clone (src));
            }
        }
      else
        g_clear_pointer (&uniform->value.ptr_array, g_ptr_array_unref);
      break;
    case GTHREE_UNIFORM_TYPE_MATRIX3:
    case GTHREE_UNIFORM_TYPE_MATRIX4:
      if (source->value.more_floats)
        {
          guint count = uniform->type == GTHREE_UNIFORM_TYPE_MATRIX3 ? 9 : 16;
          if (!uniform->value.more_floats)
            uniform->value.more_floats = g_new (float, count);
          memcpy (uniform->value.more_floats, source->value.more_floats, count * sizeof (float));
        }
      else
        g_clear_pointer (&uniform->value.more_floats, g_free);
      break;
    default:
      uniform->value = source->value;
      break;
    }
}

static GthreeUniform *
gthree_uniform_clone (GthreeUniform *uniform)
{
  GthreeUniform *clone = g_slice_new0 (GthreeUniform);
  clone->name = uniform->name;
  clone->type = uniform->type;
  clone->location = uniform->location;
  clone->needs_update = uniform->needs_update;
  gthree_uniform_copy_value (clone, uniform);
  return clone;
}

/**
 * gthree_uniforms_set_matrix3:
 * @uniforms: a uniform set
 * @name: uniform name
 * @value: matrix whose upper-left 3 by 3 portion is uploaded
 */
void
gthree_uniforms_set_matrix3 (GthreeUniforms *uniforms,
                             const char *name,
                             const graphene_matrix_t *value)
{
  gthree_uniforms_setq_matrix3 (uniforms, g_quark_from_string (name), value);
}

/**
 * gthree_uniforms_setq_matrix3:
 * @uniforms: a uniform set
 * @name: interned uniform name
 * @value: matrix whose upper-left 3 by 3 portion is uploaded
 */
void
gthree_uniforms_setq_matrix3 (GthreeUniforms *uniforms, GQuark name, const graphene_matrix_t *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_matrix3 (uniform, value);
}

/**
 * gthree_uniform_set_matrix3:
 * @uniform: a matrix3 uniform
 * @value: matrix whose upper-left 3 by 3 portion is uploaded
 */
void
gthree_uniform_set_matrix3 (GthreeUniform *uniform, const graphene_matrix_t *value)
{
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_MATRIX3);
  uniform->value_overridden = TRUE;
  if (!uniform->value.more_floats)
    uniform->value.more_floats = g_new (float, 9);
  float elements[16];
  graphene_matrix_to_float (value, elements);
  for (int col = 0; col < 3; col++)
    for (int row = 0; row < 3; row++)
      uniform->value.more_floats[col * 3 + row] = elements[col * 4 + row];
}

void
gthree_uniforms_set_matrix4 (GthreeUniforms *uniforms,
                             const char *name,
                             const graphene_matrix_t *value)
{
  gthree_uniforms_setq_matrix4 (uniforms, g_quark_from_string (name), value);
}

void
gthree_uniforms_setq_matrix4 (GthreeUniforms *uniforms, GQuark name, const graphene_matrix_t *value)
{
  GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, name);
  if (uniform)
    gthree_uniform_set_matrix4 (uniform, value);
}

void
gthree_uniform_set_matrix4 (GthreeUniform *uniform, const graphene_matrix_t *value)
{
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_MATRIX4);
  uniform->value_overridden = TRUE;
  if (!uniform->value.more_floats)
    uniform->value.more_floats = g_new (float, 16);
  graphene_matrix_to_float (value, uniform->value.more_floats);
}

void
gthree_uniform_set_float (GthreeUniform *uniform, double val)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_FLOAT);
  uniform->value.floats[0] = val;
}

static void
set_array (GthreeUniform *uniform, GArray *array)
{
  if (array)
    g_array_ref (array);
  if (uniform->value.array)
    g_array_unref (uniform->value.array);

  uniform->value.array = array;
}

/**
 * gthree_uniform_set_float_array:
 * @array: (element-type float):
 */
void
gthree_uniform_set_float_array (GthreeUniform *uniform, GArray *array)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_FLOAT_ARRAY);

  set_array (uniform, array);
}

/**
 * gthree_uniform_set_float3_array:
 * @array: (element-type float):
 */
void
gthree_uniform_set_float3_array (GthreeUniform *uniform, GArray *array)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY);

  set_array (uniform, array);
}

/**
 * gthree_uniform_set_float4_array:
 * @array: (element-type float):
 */
void
gthree_uniform_set_float4_array (GthreeUniform *uniform, GArray *array)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY);

  set_array (uniform, array);
}

/**
 * gthree_uniform_set_matrix4_array:
 * @array: (element-type float):
 */
void
gthree_uniform_set_matrix4_array (GthreeUniform *uniform, GArray *array)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY);

  set_array (uniform, array);
}

void
gthree_uniform_set_int (GthreeUniform *uniform, int val)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_INT);
  uniform->value.ints[0] = val;
}

void
gthree_uniform_set_vec4 (GthreeUniform *uniform, const graphene_vec4_t *value)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_VECTOR4);
  uniform->value.floats[0] = graphene_vec4_get_x (value);
  uniform->value.floats[1] = graphene_vec4_get_y (value);
  uniform->value.floats[2] = graphene_vec4_get_z (value);
  uniform->value.floats[3] = graphene_vec4_get_w (value);
}

void
gthree_uniform_set_vec3 (GthreeUniform *uniform, const graphene_vec3_t *value)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_VECTOR3);
  uniform->value.floats[0] = graphene_vec3_get_x (value);
  uniform->value.floats[1] = graphene_vec3_get_y (value);
  uniform->value.floats[2] = graphene_vec3_get_z (value);
}

static float
srgb_eotf (float c)
{
  return c <= 0.04045f ? c / 12.92f : powf ((c + 0.055f) / 1.055f, 2.4f);
}

void
gthree_uniform_set_color_srgb (GthreeUniform *uniform, const graphene_vec3_t *value)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_VECTOR3);
  uniform->value.floats[0] = srgb_eotf (graphene_vec3_get_x (value));
  uniform->value.floats[1] = srgb_eotf (graphene_vec3_get_y (value));
  uniform->value.floats[2] = srgb_eotf (graphene_vec3_get_z (value));
}

void
gthree_uniform_set_vec2 (GthreeUniform *uniform, const graphene_vec2_t *value)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_VECTOR2);
  uniform->value.floats[0] = graphene_vec2_get_x (value);
  uniform->value.floats[1] = graphene_vec2_get_y (value);
}

void
gthree_uniform_set_texture (GthreeUniform *uniform, GthreeTexture *value)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_TEXTURE);

  if (value)
    g_object_ref (value);
  if (uniform->value.texture)
    g_object_unref (uniform->value.texture);

  uniform->value.texture = value;
}

/**
 * gthree_uniform_set_texture_array:
 * @value: (element-type GthreeTexture):
 */
void
gthree_uniform_set_texture_array (GthreeUniform *uniform, GPtrArray *value)
{
  uniform->value_overridden = TRUE;
  int i;

  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY);

  if (uniform->value.ptr_array == NULL)
    uniform->value.ptr_array = g_ptr_array_new_with_free_func (maybe_g_object_unref);

  g_ptr_array_set_size (uniform->value.ptr_array, 0);
  for (i = 0; i < value->len; i++)
    {
      GthreeTexture *src = g_ptr_array_index (value, i);
      if (src)
        g_ptr_array_add (uniform->value.ptr_array, g_object_ref (src));
      else
        g_ptr_array_add (uniform->value.ptr_array, NULL);
    }
}

/**
 * gthree_uniform_set_uarray:
 * @uarray: (element-type GthreeUniforms):
 */
void
gthree_uniform_set_uarray (GthreeUniform *uniform, GPtrArray *value, gboolean update_existing)
{
  uniform->value_overridden = TRUE;
  g_return_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY);
  int i;

  if (uniform->value.ptr_array == NULL)
    uniform->value.ptr_array = g_ptr_array_new_with_free_func (g_object_unref);

  if (update_existing)
    {
      g_assert (uniform->value.ptr_array->len ==
                value->len); // You should always update with the same size
      for (i = 0; i < value->len; i++)
        {
          GthreeUniforms *src = g_ptr_array_index (value, i);
          GthreeUniforms *dst = g_ptr_array_index (uniform->value.ptr_array, i);

          gthree_uniforms_copy_values (dst, src);
        }
    }
  else
    {
      uniform->layout_version = ++next_uniforms_version;
      /* Start from scratch */
      g_ptr_array_set_size (uniform->value.ptr_array, 0);

      for (i = 0; i < value->len; i++)
        {
          GthreeUniforms *src = g_ptr_array_index (value, i);
          g_ptr_array_add (uniform->value.ptr_array, gthree_uniforms_clone (src));
        }
    }
}

/**
 * gthree_uniform_get_uarray:
 *
 * Returns: (transfer none) (element-type GthreeUniforms):
 */
GPtrArray *
gthree_uniform_get_uarray (GthreeUniform *uniform)
{
  g_return_val_if_fail (uniform->type == GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL);

  return uniform->value.ptr_array;
}

void
gthree_uniform_load (GthreeUniform *uniform, GthreeRenderer *renderer)
{
  uniform_load_value (uniform, uniform, renderer);
}

static void
load_uniform_texture (GthreeTexture *texture, GthreeRenderer *renderer, int unit)
{
  if (texture)
    gthree_texture_load (texture, renderer, unit);
  else
    {
      glActiveTexture (GL_TEXTURE0 + unit);
      glBindTexture (GL_TEXTURE_2D, 0);
      glBindTexture (GL_TEXTURE_CUBE_MAP, 0);
    }
}

static void
uniform_load_value (GthreeUniform *binding, GthreeUniform *uniform, GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  gint location = binding->location;
  if (location == -1)
    return;

  if (!binding->needs_update || !uniform->needs_update)
    return;

  switch (uniform->type)
    {
    case GTHREE_UNIFORM_TYPE_INT:
      glUniform1i (location, uniform->value.ints[0]);
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT:
      glUniform1f (location, uniform->value.floats[0]);
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT2:
    case GTHREE_UNIFORM_TYPE_VECTOR2:
      glUniform2f (location, uniform->value.floats[0], uniform->value.floats[1]);
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT3:
    case GTHREE_UNIFORM_TYPE_VECTOR3:
      glUniform3f (location, uniform->value.floats[0], uniform->value.floats[1],
                   uniform->value.floats[2]);
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT4:
    case GTHREE_UNIFORM_TYPE_VECTOR4:
      glUniform4f (location, uniform->value.floats[0], uniform->value.floats[1],
                   uniform->value.floats[2], uniform->value.floats[3]);
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT_ARRAY:
      if (uniform->value.array)
        glUniform1fv (location, uniform->value.array->len,
                      &g_array_index (uniform->value.array, float, 0));
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT2_ARRAY:
      if (uniform->value.array)
        glUniform2fv (location, uniform->value.array->len / 2,
                      &g_array_index (uniform->value.array, float, 0));
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY:
      if (uniform->value.array)
        glUniform3fv (location, uniform->value.array->len / 3,
                      &g_array_index (uniform->value.array, float, 0));
      break;
    case GTHREE_UNIFORM_TYPE_FLOAT4_ARRAY:
      if (uniform->value.array)
        glUniform4fv (location, uniform->value.array->len / 4,
                      &g_array_index (uniform->value.array, float, 0));
      break;
    case GTHREE_UNIFORM_TYPE_MATRIX3:
      glUniformMatrix3fv (location, 1, FALSE, uniform->value.more_floats);
      break;
    case GTHREE_UNIFORM_TYPE_MATRIX4:
      glUniformMatrix4fv (location, 1, FALSE, uniform->value.more_floats);
      break;
    case GTHREE_UNIFORM_TYPE_INT_ARRAY:
      if (uniform->value.array)
        glUniform1iv (location, uniform->value.array->len,
                      &g_array_index (uniform->value.array, int, 0));
      break;
    case GTHREE_UNIFORM_TYPE_INT3_ARRAY:
      if (uniform->value.array)
        glUniform3iv (location, uniform->value.array->len,
                      &g_array_index (uniform->value.array, int, 0));
      break;
      case GTHREE_UNIFORM_TYPE_TEXTURE: {
        int unit = gthree_renderer_allocate_texture_unit (renderer);
        load_uniform_texture (uniform->value.texture, renderer, unit);
        glUniform1i (location, unit);
      }
      break;
    case GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY:
      uniform = binding;
      if (uniform->value.ptr_array)
        {
          int i;
          for (i = 0; i < uniform->value.ptr_array->len; i++)
            {
              GthreeUniforms *child_unis = g_ptr_array_index (uniform->value.ptr_array, i);
              gthree_uniforms_load (child_unis, renderer);
            }
        }
      break;
    case GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY:
      if (uniform->value.ptr_array)
        {
          guint i, len = uniform->value.ptr_array->len;
          int *units = g_alloca (len * sizeof (int));
          for (i = 0; i < len; i++)
            {
              GthreeTexture *texture = g_ptr_array_index (uniform->value.ptr_array, i);
              units[i] = gthree_renderer_allocate_texture_unit (renderer);
              load_uniform_texture (texture, renderer, units[i]);
            }
          glUniform1iv (location, len, units);
        }

      break;
    case GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY:
      if (uniform->value.array)
        {
          guint i, len = uniform->value.array->len;
          float *floats = g_alloca (len * sizeof (float) * 16);

          for (i = 0; i < len; i++)
            {
              graphene_matrix_t *m = &g_array_index (uniform->value.array, graphene_matrix_t, i);
              graphene_matrix_to_float (m, &floats[16 * i]);
            }

          glUniformMatrix4fv (location, len, FALSE, floats);
        }
      break;
    case GTHREE_UNIFORM_TYPE_VEC2_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC3_ARRAY:
    case GTHREE_UNIFORM_TYPE_VEC4_ARRAY:
    case GTHREE_UNIFORM_TYPE_MATRIX3_ARRAY:
      g_warning ("gthree_uniform_load() - unsupported uniform type %d\n", uniform->type);
    }
}

static int i0 = 0;
static float f0 = 0.0;
static float f1 = 1.0;
static float f2000 = 2000;
static float fp98 = 0.98;
static float f1p5 = 1.5;
static float fp00025 = 0.00025;
static float grey[3] = { 0.9333333333333333, 0.9333333333333333, 0.9333333333333333 };
static float white[3] = { 1, 1, 1 };
static float onev2[2] = { 1, 1 };
static float halfv2[2] = { 0.5, 0.5 };
static float one_matrix3[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };

static GthreeUniforms *common;
static GthreeUniformsDefinition common_lib[] = {
  { "diffuse", GTHREE_UNIFORM_TYPE_VECTOR3, &grey },
  { "opacity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },

  { "map", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "mapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },

  { "alphaMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "alphaMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },

  { "alphaTest", GTHREE_UNIFORM_TYPE_FLOAT, &f0 },
};

static GthreeUniforms *specularmap;
static GthreeUniformsDefinition specularmap_lib[] = {
  { "specularMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "specularMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *envmap;
static GthreeUniformsDefinition envmap_lib[] = {
  { "envMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "envMapIntensity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "envMapRotation", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
  { "reflectivity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "ior", GTHREE_UNIFORM_TYPE_FLOAT, &f1p5 },
  { "refractionRatio", GTHREE_UNIFORM_TYPE_FLOAT, &fp98 },
  { "dfgLUT", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "maxMipLevel", GTHREE_UNIFORM_TYPE_INT, &i0 },
};

static GthreeUniforms *aomap;
static GthreeUniformsDefinition aomap_lib[] = {
  { "aoMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "aoMapIntensity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "aoMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *lightmap;
static GthreeUniformsDefinition lightmap_lib[] = {
  { "lightMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "lightMapIntensity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "lightMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *emissivemap;
static GthreeUniformsDefinition emissivemap_lib[] = {
  { "emissiveMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "emissiveMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *bumpmap;
static GthreeUniformsDefinition bumpmap_lib[] = {
  { "bumpMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "bumpScale", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "bumpMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *normalmap;
static GthreeUniformsDefinition normalmap_lib[] = {
  { "normalMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "normalScale", GTHREE_UNIFORM_TYPE_VECTOR2, &onev2 },
  { "normalMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *displacementmap;
static GthreeUniformsDefinition displacementmap_lib[] = {
  { "displacementMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "displacementScale", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "displacementBias", GTHREE_UNIFORM_TYPE_FLOAT, &f0 },
  { "displacementMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *roughnessmap;
static GthreeUniformsDefinition roughnessmap_lib[] = {
  { "roughnessMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "roughnessMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *metalnessmap;
static GthreeUniformsDefinition metalnessmap_lib[] = {
  { "metalnessMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "metalnessMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *gradientmap;
static GthreeUniformsDefinition gradientmap_lib[] = {
  { "gradientMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "gradientMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *fog;
static GthreeUniformsDefinition fog_lib[] = { { "fogDensity", GTHREE_UNIFORM_TYPE_FLOAT, &fp00025 },
                                              { "fogNear", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
                                              { "fogFar", GTHREE_UNIFORM_TYPE_FLOAT, &f2000 },
                                              { "fogColor", GTHREE_UNIFORM_TYPE_VECTOR3, &white } };

static GthreeUniforms *lights;
static GthreeUniformsDefinition lights_lib[] = {
  { "ambientLightColor", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
  { "lightProbe", GTHREE_UNIFORM_TYPE_FLOAT3_ARRAY, NULL },
  { "lightProbeGrids", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  { "lightProbeGridMaps", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL },

  { "directionalLights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  { "directionalShadowMap", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL },
  { "directionalShadowMatrix", GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY, NULL },
  { "directionalLightShadows", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },

  { "pointLights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  { "pointShadowMap", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL },
  { "pointShadowMatrix", GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY, NULL },
  { "pointLightShadows", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },

  { "spotLights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  { "spotShadowMap", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL },
  { "spotShadowMatrix", GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY, NULL },
  { "spotLightMatrix", GTHREE_UNIFORM_TYPE_MATRIX4_ARRAY, NULL },
  { "spotLightShadows", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },

  { "hemisphereLights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  { "rectAreaLights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL },
  /*
    properties: {
    direction: {},
    skyColor: {},
    groundColor: {}
    }
  */

};

static GthreeUniforms *points;
static GthreeUniformsDefinition points_lib[] = {
  { "diffuse", GTHREE_UNIFORM_TYPE_VECTOR3, &grey },
  { "opacity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "size", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "scale", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "map", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "mapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
  { "alphaMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "alphaMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
  { "alphaTest", GTHREE_UNIFORM_TYPE_FLOAT, &f0 },
  { "uvTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

static GthreeUniforms *sprite;
static GthreeUniformsDefinition sprite_lib[] = {
  { "alphaTest", GTHREE_UNIFORM_TYPE_FLOAT, &f0 },
  { "diffuse", GTHREE_UNIFORM_TYPE_VECTOR3, &grey },
  { "opacity", GTHREE_UNIFORM_TYPE_FLOAT, &f1 },
  { "center", GTHREE_UNIFORM_TYPE_VECTOR2, &halfv2 },
  { "rotation", GTHREE_UNIFORM_TYPE_FLOAT, &f0 },
  { "map", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "mapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
  { "alphaMap", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  { "alphaMapTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
  { "uvTransform", GTHREE_UNIFORM_TYPE_MATRIX3, &one_matrix3 },
};

void
gthree_uniforms_add_definitions (GthreeUniforms *uniforms,
                                 GthreeUniformsDefinition *element,
                                 int len)
{
  int i;
  gpointer value;

  for (i = 0; i < len; i++)
    {
      GthreeUniform *uniform =
          gthree_uniform_newq (g_quark_from_static_string (element->name), element->type);

      gthree_uniforms_add (uniforms, uniform);
      value = element->value;
      if (value != NULL)
        {
          switch (element->type)
            {
            case GTHREE_UNIFORM_TYPE_INT:
              uniform->value.ints[0] = *(gint *) value;
              break;
            case GTHREE_UNIFORM_TYPE_FLOAT:
              uniform->value.floats[0] = *(float *) value;
              break;
            case GTHREE_UNIFORM_TYPE_VECTOR2:
              uniform->value.floats[0] = ((float *) value)[0];
              uniform->value.floats[1] = ((float *) value)[1];
              break;
            case GTHREE_UNIFORM_TYPE_VECTOR3:
              uniform->value.floats[0] = ((float *) value)[0];
              uniform->value.floats[1] = ((float *) value)[1];
              uniform->value.floats[2] = ((float *) value)[2];
              break;
            case GTHREE_UNIFORM_TYPE_VECTOR4:
              uniform->value.floats[0] = ((float *) value)[0];
              uniform->value.floats[1] = ((float *) value)[1];
              uniform->value.floats[2] = ((float *) value)[2];
              uniform->value.floats[3] = ((float *) value)[3];
              break;
            case GTHREE_UNIFORM_TYPE_MATRIX3:
              uniform->value.more_floats = g_memdup2 (value, sizeof (float) * 9);
              break;
            default:
              g_error ("Unsupported type %d in uniform library\n", element->type);
              break;
            }
        }

      element += 1;
    }
}

GthreeUniforms *
gthree_uniforms_new_from_definitions (GthreeUniformsDefinition *element, int len)
{
  GthreeUniforms *uniforms = gthree_uniforms_new ();
  gthree_uniforms_add_definitions (uniforms, element, len);
  return uniforms;
}

static void
gthree_uniforms_init_libs (void)
{
  static gboolean initialized = FALSE;

  if (initialized)
    return;

  common = gthree_uniforms_new_from_definitions (common_lib, G_N_ELEMENTS (common_lib));
  specularmap =
      gthree_uniforms_new_from_definitions (specularmap_lib, G_N_ELEMENTS (specularmap_lib));
  envmap = gthree_uniforms_new_from_definitions (envmap_lib, G_N_ELEMENTS (envmap_lib));
  aomap = gthree_uniforms_new_from_definitions (aomap_lib, G_N_ELEMENTS (aomap_lib));
  lightmap = gthree_uniforms_new_from_definitions (lightmap_lib, G_N_ELEMENTS (lightmap_lib));
  emissivemap =
      gthree_uniforms_new_from_definitions (emissivemap_lib, G_N_ELEMENTS (emissivemap_lib));
  bumpmap = gthree_uniforms_new_from_definitions (bumpmap_lib, G_N_ELEMENTS (bumpmap_lib));
  normalmap = gthree_uniforms_new_from_definitions (normalmap_lib, G_N_ELEMENTS (normalmap_lib));
  displacementmap = gthree_uniforms_new_from_definitions (displacementmap_lib,
                                                          G_N_ELEMENTS (displacementmap_lib));
  roughnessmap =
      gthree_uniforms_new_from_definitions (roughnessmap_lib, G_N_ELEMENTS (roughnessmap_lib));
  metalnessmap =
      gthree_uniforms_new_from_definitions (metalnessmap_lib, G_N_ELEMENTS (metalnessmap_lib));
  gradientmap =
      gthree_uniforms_new_from_definitions (gradientmap_lib, G_N_ELEMENTS (gradientmap_lib));
  fog = gthree_uniforms_new_from_definitions (fog_lib, G_N_ELEMENTS (fog_lib));
  lights = gthree_uniforms_new_from_definitions (lights_lib, G_N_ELEMENTS (lights_lib));
  points = gthree_uniforms_new_from_definitions (points_lib, G_N_ELEMENTS (points_lib));
  sprite = gthree_uniforms_new_from_definitions (sprite_lib, G_N_ELEMENTS (sprite_lib));

  initialized = TRUE;
}

/**
 * gthree_get_uniforms_from_library:
 *
 * Returns: (transfer none):
 */
GthreeUniforms *
gthree_get_uniforms_from_library (const char *name)
{
  gthree_uniforms_init_libs ();

  if (strcmp (name, "common") == 0)
    return common;

  if (strcmp (name, "specularmap") == 0)
    return specularmap;

  if (strcmp (name, "envmap") == 0)
    return envmap;

  if (strcmp (name, "aomap") == 0)
    return aomap;

  if (strcmp (name, "lightmap") == 0)
    return lightmap;

  if (strcmp (name, "emissivemap") == 0)
    return emissivemap;

  if (strcmp (name, "bumpmap") == 0)
    return bumpmap;

  if (strcmp (name, "normalmap") == 0)
    return normalmap;

  if (strcmp (name, "displacementmap") == 0)
    return displacementmap;

  if (strcmp (name, "roughnessmap") == 0)
    return roughnessmap;

  if (strcmp (name, "metalnessmap") == 0)
    return metalnessmap;

  if (strcmp (name, "gradientmap") == 0)
    return gradientmap;

  if (strcmp (name, "fog") == 0)
    return fog;

  if (strcmp (name, "lights") == 0)
    return lights;

  if (strcmp (name, "points") == 0)
    return points;

  if (strcmp (name, "sprite") == 0)
    return sprite;

  g_warning ("can't find uniform library %s\n", name);
  return NULL;
}
