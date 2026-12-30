#include <math.h>

#include "gthreeloader.h"
#include "gthreeattribute.h"
#include "gthreemeshstandardmaterial.h"
#include "gthreemeshphysicalmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreeorthographiccamera.h"
#include "gthreedirectionallight.h"
#include "gthreepointlight.h"
#include "gthreespotlight.h"
#include "gthreemeshbasicmaterial.h"
#include "gthreelinebasicmaterial.h"
#include "gthreepointsmaterial.h"
#include "gthreemesh.h"
#include "gthreeskinnedmesh.h"
#include "gthreescene.h"
#include "gthreebone.h"
#include "gthreegroup.h"
#include "gthreeenums.h"
#include "gthreeprivate.h"
#include "gthreepropertybindingprivate.h"
#include "gthreeanimationclip.h"
#include "gthreevectorkeyframetrack.h"
#include "gthreenumberkeyframetrack.h"
#include "gthreequaternionkeyframetrack.h"
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <json-glib/json-glib.h>
#ifdef HAVE_DRACO
#include "gthreedraco.h"

/**
 * GthreeLoaderOptions:
 *
 * Options for gthree_loader_parse_gltf(). Create an instance with
 * gthree_loader_options_new() and release it with gthree_loader_options_free(). Pass `NULL`
 * to the parser for default behavior.
 */

/**
 * GthreeLoader:
 *
 * A glTF asset can contain several scene hierarchies, materials and animation clips. A
 * #GthreeLoader owns these results and exposes the metadata declared by the file. Take a
 * reference to any result that needs to outlive the loader.
 */
#endif

typedef struct {
  int ref_count;
  GthreeLoaderAnimationPointerResolver resolve;
  gpointer user_data;
  GDestroyNotify destroy;
} AnimationPointerResolver;

struct _GthreeLoaderOptions {
  gboolean ignore_optional_extensions;
  AnimationPointerResolver *animation_pointer_resolver;
};

static void
animation_pointer_resolver_unref (AnimationPointerResolver *resolver)
{
  if (g_atomic_int_dec_and_test (&resolver->ref_count))
    {
      if (resolver->destroy)
        resolver->destroy (resolver->user_data);
      g_free (resolver);
    }
}

G_DEFINE_BOXED_TYPE (GthreeLoaderOptions,
                     gthree_loader_options,
                     gthree_loader_options_copy,
                     gthree_loader_options_free)

/**
 * gthree_loader_options_new:
 *
 * Returns: (transfer full): new options with defaults for glTF loading
 */
GthreeLoaderOptions *
gthree_loader_options_new (void)
{
  return g_new0 (GthreeLoaderOptions, 1);
}

/**
 * gthree_loader_options_copy:
 * @options: the options to copy
 *
 * Returns: (transfer full): a copy of @options
 */
GthreeLoaderOptions *
gthree_loader_options_copy (const GthreeLoaderOptions *options)
{
  GthreeLoaderOptions *copy = gthree_loader_options_new ();
  *copy = *options;
  if (copy->animation_pointer_resolver)
    g_atomic_int_inc (&copy->animation_pointer_resolver->ref_count);
  return copy;
}

/**
 * gthree_loader_options_free:
 * @options: (nullable): options to free
 *
 * Frees @options. Passing `NULL` has no effect.
 */
void
gthree_loader_options_free (GthreeLoaderOptions *options)
{
  if (options)
    g_clear_pointer (&options->animation_pointer_resolver, animation_pointer_resolver_unref);
  g_free (options);
}

/**
 * gthree_loader_options_get_ignore_optional_extensions:
 * @options: loader options
 *
 * Returns: `TRUE` if the parser will use core glTF behavior for optional extensions
 */
gboolean
gthree_loader_options_get_ignore_optional_extensions (const GthreeLoaderOptions *options)
{
  return options->ignore_optional_extensions;
}

/**
 * gthree_loader_options_set_ignore_optional_extensions:
 * @options: the loader options
 * @ignore: whether to ignore optional extensions
 *
 * When enabled, glTF loading uses core data in place of extensions absent
 * from `extensionsRequired`. Required extensions still need to be supported.
 * By default the loader uses supported optional extensions as well.
 */
void
gthree_loader_options_set_ignore_optional_extensions (GthreeLoaderOptions *options, gboolean ignore)
{
  options->ignore_optional_extensions = !!ignore;
}

/**
 * gthree_loader_options_set_animation_pointer_resolver:
 * @options: the loader options
 * @resolver: (nullable) (scope notified) (closure user_data) (destroy destroy): the resolver
 * @user_data: (nullable): data passed to @resolver
 * @destroy: (nullable): called when the last options copy releases @user_data
 *
 * Sets or clears the resolver for application-specific animation pointers.
 * The loader invokes it synchronously during glTF parsing.
 */
void
gthree_loader_options_set_animation_pointer_resolver (GthreeLoaderOptions *options,
                                                      GthreeLoaderAnimationPointerResolver resolver,
                                                      gpointer user_data,
                                                      GDestroyNotify destroy)
{
  AnimationPointerResolver *binding = NULL;
  if (resolver)
    {
      binding = g_new (AnimationPointerResolver, 1);
      *binding = (AnimationPointerResolver){ 1, resolver, user_data, destroy };
    }

  AnimationPointerResolver *previous = options->animation_pointer_resolver;
  options->animation_pointer_resolver = binding;
  if (previous)
    animation_pointer_resolver_unref (previous);
}

/* TODO: Group compatible glTF primitives to reduce scene objects. */

typedef struct {
  gboolean is_bone;
  GthreeObject *mesh_object;
} NodeInfo;

typedef struct {
  NodeInfo *node_infos;
  GPtrArray *buffers;
  GPtrArray *buffer_views;
  GPtrArray *accessors;
  GPtrArray *nodes;
  GPtrArray *meshes;
  GPtrArray *scenes;
  GPtrArray *samplers;
  GPtrArray *textures;
  GPtrArray *materials;
  GPtrArray *cameras;
  GPtrArray *lights;
  GPtrArray *skins;
  GPtrArray *animations;

  GHashTable *final_materials_hash;
  GPtrArray *final_materials;
  GPtrArray *final_material_sources;
  GHashTable *animated_textures;

  GthreeMaterial *default_material;
  gboolean ignore_optional_extensions;
  gboolean supports_webp;
  char *asset_version;
  char *asset_generator;
  char *asset_copyright;
  char **extensions_used;
  char **extensions_required;
  int scene;
} GthreeLoaderPrivate;

G_DEFINE_QUARK (gthree - loader - error - quark, gthree_loader_error)
G_DEFINE_TYPE_WITH_PRIVATE (GthreeLoader, gthree_loader, G_TYPE_OBJECT)

typedef struct {
  GBytes *bytes; /* combines buffer + byte offset/length +  the actual buffer GBytes */
  guint byte_length;
  guint byte_stride;
  // name
  // extensions
  // extras
} BufferView;

typedef struct {
  GthreeAttributeArray *array;
  gboolean normalized;
  int item_size;   // in array->type size units
  int item_offset; // in array->type size units
  int count;
} Accessor;

typedef struct {
  char *name;
  gboolean perspective;

  // perspective
  float aspect_ratio;
  float yfov;

  // ortog
  float xmag;
  float ymag;

  //shared
  float zfar;
  float znear;
  GPtrArray *instances;
} Camera;

typedef enum {
  LIGHT_DIRECTIONAL,
  LIGHT_POINT,
  LIGHT_SPOT,
} LightType;

typedef struct {
  char *name;
  LightType type;
  graphene_vec3_t color;
  float intensity;
  float range;
  float angle;
  float penumbra;
  GPtrArray *instances;
} Light;

typedef struct {
  int inverse_bind_matrices;
  int skeleton;
  GArray *joints;
} Skin;

GBytes *
data_url_parse (const char *url, char **out_mimetype, GError **error)
{
  g_autofree char *mimetype = NULL;
  const char *parameters_start;
  const char *data_start;
  gboolean base64 = FALSE;
  gpointer bdata;
  gsize bsize;

  /* url must be an URI as defined in RFC 2397
   * data:[<mediatype>][;base64],<data>
   */
  if (g_ascii_strncasecmp ("data:", url, 5) != 0)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA, "Not a data: URL");
      return NULL;
    }

  url += 5;

  parameters_start = strchr (url, ';');
  data_start = strchr (url, ',');
  if (data_start == NULL)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                   "Malformed data: URL");
      return NULL;
    }

  if (parameters_start && parameters_start > data_start)
    parameters_start = NULL;

  if (data_start != url && parameters_start != url)
    {
      mimetype = g_strndup (url, (parameters_start ? parameters_start : data_start) - url);
    }
  else
    {
      mimetype = NULL;
    }

  if (parameters_start != NULL)
    {
      char *parameters_str;
      char **parameters;
      guint i;

      parameters_str = g_strndup (parameters_start + 1, data_start - parameters_start - 1);
      parameters = g_strsplit (parameters_str, ";", -1);

      for (i = 0; parameters[i] != NULL; i++)
        {
          if (g_ascii_strcasecmp ("base64", parameters[i]) == 0)
            {
              base64 = TRUE;
            }
        }
      g_free (parameters_str);
      g_strfreev (parameters);
    }

  /* Skip comma */
  data_start += 1;
  if (base64)
    {
      bdata = g_base64_decode (data_start, &bsize);
    }
  else
    {
      /* URI encoded, i.e. "percent" encoding */
      /* XXX: This doesn't allow nul bytes */
      bdata = g_uri_unescape_string (data_start, NULL);
      if (bdata == NULL)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Could not unescape string");
          return NULL;
        }
      bsize = strlen (bdata);
    }

  if (out_mimetype)
    *out_mimetype = g_steal_pointer (&mimetype);

  return g_bytes_new_take (bdata, bsize);
}

static GBytes *
load_uri (const char *uri, GFile *base_path, GError **error)
{
  if (g_ascii_strncasecmp ("data:", uri, 5) == 0)
    return data_url_parse (uri, NULL, error);

  g_autoptr(GFile) cwd = base_path ? NULL : g_file_new_for_path (".");
  g_autofree char *base_uri = g_file_get_uri (base_path ? base_path : cwd);
  g_autofree char *directory_uri = g_str_has_suffix (base_uri, "/")
                                       ? g_steal_pointer (&base_uri)
                                       : g_strconcat (base_uri, "/", NULL);
  g_autoptr(GError) cause = NULL;
  g_autofree char *resolved =
      g_uri_resolve_relative (directory_uri, uri, G_URI_FLAGS_ENCODED, &cause);
  if (!resolved)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                   "Invalid glTF resource URI %s: %s", uri, cause->message);
      return NULL;
    }

  g_autoptr(GFile) file = g_file_new_for_uri (resolved);
  GBytes *bytes = g_file_load_bytes (file, NULL, NULL, &cause);
  if (!bytes)
    g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_RESOURCE,
                 "Could not read glTF resource %s: %s", uri, cause->message);
  return bytes;
}

typedef struct {
  GthreeMaterial *orig_material;
  GType primitive_material_type;
  gboolean use_vertex_tangents;
  gboolean use_vertex_colors;
  gboolean use_skinning;
  gboolean use_morph_targets;
  gboolean use_morph_normals;
} MaterialCacheKey;

static void
material_cache_key_free (MaterialCacheKey *cache_key)
{
  g_object_unref (cache_key->orig_material);
  g_free (cache_key);
}

static gboolean
material_cache_key_equal (MaterialCacheKey *a, MaterialCacheKey *b)
{
  return a->orig_material == b->orig_material &&
         a->primitive_material_type == b->primitive_material_type &&
         a->use_vertex_tangents == b->use_vertex_tangents &&
         a->use_vertex_colors == b->use_vertex_colors && a->use_skinning == b->use_skinning &&
         a->use_morph_targets == b->use_morph_targets &&
         a->use_morph_normals == b->use_morph_normals;
}

static MaterialCacheKey *
material_cache_key_clone (MaterialCacheKey *cache_key)
{
  MaterialCacheKey *clone = g_new0 (MaterialCacheKey, 1);
  *clone = *cache_key;
  g_object_ref (clone->orig_material);

  return clone;
}

static guint
material_cache_key_hash (MaterialCacheKey *key)
{
  guint flags = (key->use_vertex_tangents ? 0x01 : 0) | (key->use_vertex_colors ? 0x02 : 0) |
                (key->use_skinning ? 0x04 : 0) | (key->use_morph_targets ? 0x08 : 0) |
                (key->use_morph_normals ? 0x10 : 0);
  return g_direct_hash (key->orig_material) ^
         g_direct_hash (GSIZE_TO_POINTER (key->primitive_material_type)) ^ flags;
}

static GthreeMaterial *
create_primitive_material (GthreeMaterial *source, GType material_type)
{
  const graphene_vec3_t *color;
  GthreeTexture *map;

  if (GTHREE_IS_MESH_BASIC_MATERIAL (source))
    {
      color = gthree_mesh_basic_material_get_color (GTHREE_MESH_BASIC_MATERIAL (source));
      map = gthree_mesh_basic_material_get_map (GTHREE_MESH_BASIC_MATERIAL (source));
    }
  else
    {
      color = gthree_mesh_standard_material_get_color (GTHREE_MESH_STANDARD_MATERIAL (source));
      map = gthree_mesh_standard_material_get_map (GTHREE_MESH_STANDARD_MATERIAL (source));
    }

  GthreeMaterial *material = g_object_new (
      material_type, "name", gthree_material_get_name (source), "color", color, "map", map,
      "opacity", gthree_material_get_opacity (source), "transparent",
      gthree_material_get_is_transparent (source), "alpha-test",
      gthree_material_get_alpha_test (source), "side", gthree_material_get_side (source),
      "force-single-pass", TRUE, NULL);

  if (GTHREE_IS_POINTS_MATERIAL (material))
    gthree_points_material_set_size_attenuation (GTHREE_POINTS_MATERIAL (material), FALSE);

  return material;
}

typedef struct {
  GthreeGeometry *geometry;
  GthreeMaterial *material;
  GthreeDrawMode mode;
} Primitive;

typedef struct {
  char *name;
  GPtrArray *primitives;
  GArray *weights;
} Mesh;

typedef struct {
  GthreeFilter mag_filter;
  GthreeFilter min_filter;
  GthreeWrapping wrap_s;
  GthreeWrapping wrap_t;
} Sampler;

typedef struct {
  char *name;
  GdkPixbuf *image;
  Sampler sampler;
  GPtrArray *variants;
} Texture;

static void
texture_free (Texture *texture)
{
  g_free (texture->name);
  g_object_unref (texture->image);
  g_ptr_array_unref (texture->variants);
  g_free (texture);
}

static void
accessor_free (Accessor *accessor)
{
  if (accessor->array)
    gthree_attribute_array_unref (accessor->array);
  g_free (accessor);
}

static void
sampler_free (Sampler *sampler)
{
  g_free (sampler);
}

static void
camera_free (Camera *camera)
{
  g_free (camera->name);
  g_clear_pointer (&camera->instances, g_ptr_array_unref);
  g_free (camera);
}

static void
light_free (Light *light)
{
  g_free (light->name);
  g_clear_pointer (&light->instances, g_ptr_array_unref);
  g_free (light);
}

static void
skin_free (Skin *skin)
{
  if (skin->joints)
    g_array_unref (skin->joints);
  g_free (skin);
}

static void
buffer_view_free (BufferView *view)
{
  if (view->bytes)
    g_bytes_unref (view->bytes);
  g_free (view);
}

static void
primitive_free (Primitive *primitive)
{
  g_clear_object (&primitive->geometry);
  g_clear_object (&primitive->material);
  g_free (primitive);
}

static void
mesh_free (Mesh *mesh)
{
  g_free (mesh->name);
  if (mesh->primitives)
    g_ptr_array_unref (mesh->primitives);
  if (mesh->weights)
    g_array_unref (mesh->weights);

  g_free (mesh);
}

G_DEFINE_AUTOPTR_CLEANUP_FUNC (BufferView, buffer_view_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Primitive, primitive_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Mesh, mesh_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Accessor, accessor_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Sampler, sampler_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Camera, camera_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Light, light_free);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (Skin, skin_free);

static gboolean
validate_object_array (JsonNode *node)
{
  if (!node || !JSON_NODE_HOLDS_ARRAY (node))
    return FALSE;

  JsonArray *array = json_node_get_array (node);
  for (guint i = 0; i < json_array_get_length (array); i++)
    {
      if (!JSON_NODE_HOLDS_OBJECT (json_array_get_element (array, i)))
        return FALSE;
    }
  return TRUE;
}

static gint64
get_json_int (JsonNode *node, gint64 fallback)
{
  if (!node || !JSON_NODE_HOLDS_VALUE (node))
    return fallback;

  GType type = json_node_get_value_type (node);
  if (type == G_TYPE_INT64)
    return json_node_get_int (node);
  if (type == G_TYPE_DOUBLE)
    {
      double value = json_node_get_double (node);
      if (value >= -0x1p63 && value < 0x1p63 && trunc (value) == value)
        return (gint64) value;
    }

  return fallback;
}

static gint64
get_uint_member (JsonObject *object, const char *name, gint64 fallback)
{
  JsonNode *node = json_object_get_member (object, name);
  return node ? get_json_int (node, -1) : fallback;
}

static double
get_json_number (JsonNode *node)
{
  if (node && JSON_NODE_HOLDS_VALUE (node))
    {
      GType type = json_node_get_value_type (node);
      if (type == G_TYPE_DOUBLE || type == G_TYPE_INT64)
        return json_node_get_double (node);
    }

  return NAN;
}

static double
get_number_member (JsonObject *object, const char *name, double fallback)
{
  JsonNode *node = json_object_get_member (object, name);
  return node ? get_json_number (node) : fallback;
}

static BufferView *
buffer_view_new (GthreeLoader *loader, JsonObject *json, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  gint64 buffer = get_uint_member (json, "buffer", -1);
  if (buffer < 0 || buffer >= priv->buffers->len)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Buffer view refers to a non-existing buffer");
      return NULL;
    }

  GBytes *bytes = g_ptr_array_index (priv->buffers, buffer);
  gsize size = g_bytes_get_size (bytes);
  gint64 offset = get_uint_member (json, "byteOffset", 0);
  gint64 length = get_uint_member (json, "byteLength", -1);
  gint64 stride = get_uint_member (json, "byteStride", 0);
  if (offset < 0 || offset > G_MAXUINT || (guint64) offset > size || length <= 0 ||
      length > G_MAXUINT || (guint64) length > size - offset || stride < 0 || stride > 252)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Buffer view has an invalid byte range or stride");
      return NULL;
    }

  BufferView *view = g_new0 (BufferView, 1);
  view->byte_length = length;
  view->byte_stride = stride;
  view->bytes = g_bytes_new_from_bytes (bytes, offset, length);
  return view;
}

static void
gthree_loader_init (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  priv->buffers = g_ptr_array_new_with_free_func ((GDestroyNotify) g_bytes_unref);
  priv->buffer_views = g_ptr_array_new_with_free_func ((GDestroyNotify) buffer_view_free);
  priv->accessors = g_ptr_array_new_with_free_func ((GDestroyNotify) accessor_free);
  priv->nodes = g_ptr_array_new_with_free_func ((GDestroyNotify) g_object_unref);
  priv->meshes = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_free);
  priv->scenes = g_ptr_array_new_with_free_func ((GDestroyNotify) g_object_unref);
  priv->samplers = g_ptr_array_new_with_free_func ((GDestroyNotify) sampler_free);
  priv->textures = g_ptr_array_new_with_free_func ((GDestroyNotify) texture_free);
  priv->materials = g_ptr_array_new_with_free_func ((GDestroyNotify) g_object_unref);
  priv->cameras = g_ptr_array_new_with_free_func ((GDestroyNotify) camera_free);
  priv->lights = g_ptr_array_new_with_free_func ((GDestroyNotify) light_free);
  priv->skins = g_ptr_array_new_with_free_func ((GDestroyNotify) skin_free);
  priv->animations = g_ptr_array_new_with_free_func ((GDestroyNotify) g_object_unref);

  priv->final_materials = g_ptr_array_new_with_free_func ((GDestroyNotify) g_object_unref);
  priv->final_material_sources = g_ptr_array_new ();
  priv->final_materials_hash = g_hash_table_new_full (
      (GHashFunc) material_cache_key_hash, (GEqualFunc) material_cache_key_equal,
      (GDestroyNotify) material_cache_key_free, NULL);

  GthreeMeshStandardMaterial *default_material = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_metalness (default_material, 1);
  priv->default_material = GTHREE_MATERIAL (default_material);
}

static void
gthree_loader_finalize (GObject *obj)
{
  GthreeLoader *loader = GTHREE_LOADER (obj);
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  g_ptr_array_unref (priv->buffers);
  g_ptr_array_unref (priv->buffer_views);
  g_ptr_array_unref (priv->accessors);
  g_ptr_array_unref (priv->nodes);
  g_ptr_array_unref (priv->meshes);
  g_ptr_array_unref (priv->scenes);
  g_ptr_array_unref (priv->samplers);
  g_ptr_array_unref (priv->textures);
  g_ptr_array_unref (priv->materials);
  g_ptr_array_unref (priv->cameras);
  g_ptr_array_unref (priv->lights);
  g_ptr_array_unref (priv->skins);
  g_ptr_array_unref (priv->animations);

  if (priv->node_infos)
    g_free (priv->node_infos);

  g_ptr_array_unref (priv->final_materials);
  g_ptr_array_unref (priv->final_material_sources);
  g_clear_pointer (&priv->animated_textures, g_hash_table_unref);
  g_hash_table_unref (priv->final_materials_hash);

  g_object_unref (priv->default_material);
  g_free (priv->asset_version);
  g_free (priv->asset_generator);
  g_free (priv->asset_copyright);
  g_strfreev (priv->extensions_used);
  g_strfreev (priv->extensions_required);

  G_OBJECT_CLASS (gthree_loader_parent_class)->finalize (obj);
}

static void
gthree_loader_class_init (GthreeLoaderClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_loader_finalize;
}

static guint32
read_uint32_le (const guint8 *data)
{
  guint32 value;
  memcpy (&value, data, sizeof value);
  return GUINT32_FROM_LE (value);
}

static gboolean
get_glb_chunks (GBytes *data, GBytes **json_out, GBytes **bin_out, GError **error)
{
  gsize size;
  const guint8 *bytes = g_bytes_get_data (data, &size);
  g_autoptr(GBytes) json = NULL;
  g_autoptr(GBytes) bin = NULL;

  if (size < 12)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                           "Truncated GLB header");
      return FALSE;
    }

  guint32 version = read_uint32_le (bytes + 4);
  if (version != 2)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION,
                   "Unsupported GLB version %u", version);
      return FALSE;
    }
  if (read_uint32_le (bytes + 8) != size)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                           "GLB length does not match the input size");
      return FALSE;
    }

  for (gsize offset = 12; offset < size;)
    {
      if (size - offset < 8)
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                               "Truncated GLB chunk header");
          return FALSE;
        }
      guint32 length = read_uint32_le (bytes + offset);
      guint32 type = read_uint32_le (bytes + offset + 4);
      offset += 8;
      if (length % 4 != 0 || length > size - offset)
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                               "Invalid GLB chunk length");
          return FALSE;
        }

      if (!json && type == 0x4e4f534a)
        json = g_bytes_new_from_bytes (data, offset, length);
      else if (!json || type == 0x4e4f534a || (type == 0x004e4942 && bin))
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                               "Unexpected GLB JSON or BIN chunk");
          return FALSE;
        }
      else if (type == 0x004e4942)
        bin = g_bytes_new_from_bytes (data, offset, length);

      offset += length;
    }

  if (!json)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_GLB,
                           "Missing GLB JSON chunk");
      return FALSE;
    }

  *json_out = g_steal_pointer (&json);
  *bin_out = g_steal_pointer (&bin);
  return TRUE;
}

static void
parse_matrix (JsonArray *matrix_j, graphene_matrix_t *m)
{
  float floats[16];
  int i;

  for (i = 0; i < 16; i++)
    floats[i] = (float) json_array_get_double_element (matrix_j, i);

  graphene_matrix_init_from_float (m, floats);
}

static void
parse_point3d (JsonArray *point_j, graphene_point3d_t *p)
{
  p->x = json_array_get_double_element (point_j, 0);
  p->y = json_array_get_double_element (point_j, 1);
  p->z = json_array_get_double_element (point_j, 2);
}

static void
parse_color (JsonArray *color_j, graphene_vec3_t *c, float *alpha_out)
{
  float red, green, blue, alpha;

  red = json_array_get_double_element (color_j, 0);
  green = json_array_get_double_element (color_j, 1);
  blue = json_array_get_double_element (color_j, 2);
  if (json_array_get_length (color_j) > 3)
    alpha = json_array_get_double_element (color_j, 3);
  else
    alpha = 1.0;

  if (alpha_out)
    *alpha_out = alpha;
  graphene_vec3_init (c, red, green, blue);
}

static void
parse_quaternion (JsonArray *quat_j, graphene_quaternion_t *q)
{
  graphene_quaternion_init (
      q, json_array_get_double_element (quat_j, 0), json_array_get_double_element (quat_j, 1),
      json_array_get_double_element (quat_j, 2), json_array_get_double_element (quat_j, 3));
}

static gboolean
pixbuf_supports_webp (void)
{
  g_autoptr(GSList) formats = gdk_pixbuf_get_formats ();
  for (GSList *l = formats; l; l = l->next)
    {
      GdkPixbufFormat *format = l->data;
      if (gdk_pixbuf_format_is_disabled (format))
        continue;

      g_auto (GStrv) mime_types = gdk_pixbuf_format_get_mime_types (format);
      if (g_strv_contains ((const char *const *) mime_types, "image/webp"))
        return TRUE;
    }

  return FALSE;
}

static gboolean
supports_extension (GthreeLoaderPrivate *priv, const char *extension)
{
  const char *supported[] = {
    "KHR_animation_pointer",      "KHR_materials_pbrSpecularGlossiness",
    "KHR_materials_unlit",        "KHR_materials_emissive_strength",
    "KHR_lights_punctual",        "KHR_mesh_quantization",
    "KHR_texture_transform",      "KHR_materials_clearcoat",
    "KHR_materials_sheen",        "KHR_materials_transmission",
    "KHR_materials_volume",       "KHR_materials_ior",
    "KHR_materials_iridescence",  "KHR_materials_anisotropy",
    "KHR_materials_specular",     "KHR_materials_dispersion",
#ifdef HAVE_DRACO
    "KHR_draco_mesh_compression",
#endif
  };

  if (g_str_equal (extension, "EXT_texture_webp"))
    return priv->supports_webp;

  for (gsize i = 0; i < G_N_ELEMENTS (supported); i++)
    {
      if (strcmp (extension, supported[i]) == 0)
        return TRUE;
    }
  return FALSE;
}

static void
init_node_info (GthreeLoader *loader, JsonObject *root)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *nodes_j = NULL;
  guint len;

  if (!json_object_has_member (root, "nodes"))
    return;

  nodes_j = json_object_get_array_member (root, "nodes");
  len = json_array_get_length (nodes_j);

  priv->node_infos = g_new0 (NodeInfo, len);
}

static const char *
get_json_string (JsonNode *node)
{
  if (node && JSON_NODE_HOLDS_VALUE (node) && json_node_get_value_type (node) == G_TYPE_STRING)
    return json_node_get_string (node);

  return NULL;
}

static char **
parse_extension_names (JsonObject *root, const char *member, GError **error)
{
  JsonNode *node = json_object_get_member (root, member);
  if (!node)
    return g_new0 (char *, 1);

  if (JSON_NODE_HOLDS_ARRAY (node))
    {
      JsonArray *array = json_node_get_array (node);
      g_autoptr(GPtrArray) names = g_ptr_array_new_with_free_func (g_free);
      for (guint i = 0; i < json_array_get_length (array); i++)
        {
          const char *name = get_json_string (json_array_get_element (array, i));
          if (!name || !*name)
            break;
          g_ptr_array_add (names, g_strdup (name));
        }
      if (names->len == json_array_get_length (array))
        {
          g_ptr_array_add (names, NULL);
          return (char **) g_ptr_array_free (g_steal_pointer (&names), FALSE);
        }
    }

  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
               "glTF %s must be an array of extension names", member);
  return NULL;
}

static gboolean
parse_asset (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonNode *asset_node = json_object_get_member (root, "asset");
  JsonObject *asset =
      asset_node && JSON_NODE_HOLDS_OBJECT (asset_node) ? json_node_get_object (asset_node) : NULL;
  const char *version = asset ? get_json_string (json_object_get_member (asset, "version")) : NULL;
  if (!version)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Missing or invalid glTF asset.version");
      return FALSE;
    }
  if (strcmp (version, "2.0") != 0)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION,
                   "Unsupported glTF version %s", version);
      return FALSE;
    }

  priv->asset_version = g_strdup (version);
  priv->asset_generator = g_strdup (get_json_string (json_object_get_member (asset, "generator")));
  priv->asset_copyright = g_strdup (get_json_string (json_object_get_member (asset, "copyright")));
  priv->extensions_used = parse_extension_names (root, "extensionsUsed", error);
  if (!priv->extensions_used)
    return FALSE;
  priv->extensions_required = parse_extension_names (root, "extensionsRequired", error);
  if (!priv->extensions_required)
    return FALSE;

  if (g_strv_contains ((const char *const *) priv->extensions_used, "EXT_texture_webp") ||
      g_strv_contains ((const char *const *) priv->extensions_required, "EXT_texture_webp"))
    priv->supports_webp = pixbuf_supports_webp ();

  for (char **name = priv->extensions_required; *name; name++)
    {
      if (!supports_extension (priv, *name))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION,
                       "Unsupported required glTF extension %s", *name);
          return FALSE;
        }
    }

  return TRUE;
}

static JsonObject *
get_enabled_extensions (GthreeLoader *loader, JsonObject *object)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonNode *node = json_object_get_member (object, "extensions");
  if (!node || !JSON_NODE_HOLDS_OBJECT (node))
    return NULL;

  JsonObject *extensions = json_node_get_object (node);
  if (!priv->ignore_optional_extensions)
    return json_object_ref (extensions);
  if (!priv->extensions_required[0])
    return NULL;

  JsonObject *enabled = json_object_new ();
  for (char **name = priv->extensions_required; *name; name++)
    {
      JsonNode *extension = json_object_get_member (extensions, *name);
      if (extension)
        json_object_set_member (enabled, *name, json_node_ref (extension));
    }
  return enabled;
}

static gboolean
parse_buffers (GthreeLoader *loader,
               JsonObject *root,
               GBytes *bin_chunk,
               GFile *base_path,
               GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  if (!json_object_has_member (root, "buffers"))
    return TRUE;

  JsonArray *buffers = json_object_get_array_member (root, "buffers");
  for (guint i = 0; i < json_array_get_length (buffers); i++)
    {
      JsonObject *buffer = json_array_get_object_element (buffers, i);
      gint64 length = get_uint_member (buffer, "byteLength", -1);
      if (length <= 0)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Buffer %u has an invalid byteLength", i);
          return FALSE;
        }

      JsonNode *uri_node = json_object_get_member (buffer, "uri");
      const char *uri = get_json_string (uri_node);
      g_autoptr(GBytes) bytes = NULL;
      if (uri && *uri)
        {
          bytes = load_uri (uri, base_path, error);
          if (!bytes)
            return FALSE;
        }
      else if (!uri_node && i == 0 && bin_chunk)
        bytes = g_bytes_ref (bin_chunk);
      else
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Buffer %u has no valid URI or GLB binary chunk", i);
          return FALSE;
        }

      if ((guint64) length > g_bytes_get_size (bytes))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Buffer %u is shorter than its byteLength", i);
          return FALSE;
        }
      g_ptr_array_add (priv->buffers, g_bytes_new_from_bytes (bytes, 0, length));
    }

  return TRUE;
}

static gboolean
parse_buffer_views (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *buffer_views_j;
  guint len;
  int i;

  if (!json_object_has_member (root, "bufferViews"))
    return TRUE;
  buffer_views_j = json_object_get_array_member (root, "bufferViews");
  len = json_array_get_length (buffer_views_j);

  for (i = 0; i < len; i++)
    {
      JsonObject *buffer_view_j = json_array_get_object_element (buffer_views_j, i);
      g_autoptr(BufferView) buffer_view = NULL;

      buffer_view = buffer_view_new (loader, buffer_view_j, error);
      if (buffer_view == NULL)
        return FALSE;

      g_ptr_array_add (priv->buffer_views, g_steal_pointer (&buffer_view));
    }

  return TRUE;
}

typedef struct {
  int columns;
  int column_bytes;
  int column_stride;
  int component_bytes;
} AccessorLayout;

static void
copy_accessor_element (guint8 *dest, const guint8 *src, const AccessorLayout *layout)
{
  for (int col = 0; col < layout->columns; col++)
    {
      guint8 *dest_column = dest + col * layout->column_bytes;
      const guint8 *src_column = src + col * layout->column_stride;
#if G_BYTE_ORDER == G_BIG_ENDIAN
      for (int i = 0; i < layout->column_bytes; i += layout->component_bytes)
        for (int j = 0; j < layout->component_bytes; j++)
          dest_column[i + j] = src_column[i + layout->component_bytes - 1 - j];
#else
      memcpy (dest_column, src_column, layout->column_bytes);
#endif
    }
}

static const guint8 *
get_sparse_data (GthreeLoaderPrivate *priv, JsonObject *object, guint64 size, int alignment)
{
  gint64 index = get_uint_member (object, "bufferView", -1);
  gint64 offset = get_uint_member (object, "byteOffset", 0);
  if (index < 0 || index >= priv->buffer_views->len || offset < 0 || offset % alignment != 0)
    return NULL;

  BufferView *view = g_ptr_array_index (priv->buffer_views, index);
  if (view->byte_stride || offset > view->byte_length || size > view->byte_length - offset)
    return NULL;

  return (const guint8 *) g_bytes_get_data (view->bytes, NULL) + offset;
}

static gboolean
apply_sparse_accessor (GthreeLoaderPrivate *priv,
                       Accessor *accessor,
                       JsonNode *node,
                       const AccessorLayout *layout)
{
  if (!JSON_NODE_HOLDS_OBJECT (node))
    return FALSE;
  JsonObject *sparse = json_node_get_object (node);
  gint64 count = get_uint_member (sparse, "count", -1);
  JsonNode *indices_node = json_object_get_member (sparse, "indices");
  JsonNode *values_node = json_object_get_member (sparse, "values");
  if (count < 1 || count > accessor->count || !indices_node ||
      !JSON_NODE_HOLDS_OBJECT (indices_node) || !values_node ||
      !JSON_NODE_HOLDS_OBJECT (values_node))
    return FALSE;

  JsonObject *indices = json_node_get_object (indices_node);
  int index_size;
  switch (get_uint_member (indices, "componentType", -1))
    {
    case 5121:
      index_size = 1;
      break;
    case 5123:
      index_size = 2;
      break;
    case 5125:
      index_size = 4;
      break;
    default:
      return FALSE;
    }

  int stride = layout->columns * layout->column_stride;
  int element_size = layout->columns * layout->column_bytes;
  guint64 values_size = (guint64) count * stride - (layout->column_stride - layout->column_bytes);
  const guint8 *index_data =
      get_sparse_data (priv, indices, (guint64) count * index_size, index_size);
  const guint8 *value_data = get_sparse_data (priv, json_node_get_object (values_node), values_size,
                                              layout->columns > 1 ? 4 : layout->component_bytes);
  if (!index_data || !value_data)
    return FALSE;

  guint8 *dest = gthree_attribute_array_peek_uint8 (accessor->array);
  guint32 previous = 0;
  for (guint i = 0; i < count; i++)
    {
      guint32 index = 0;
      for (int byte = 0; byte < index_size; byte++)
        index |= (guint32) index_data[(gsize) i * index_size + byte] << (8 * byte);
      if (index >= accessor->count || (i > 0 && index <= previous))
        return FALSE;
      copy_accessor_element (dest + (gsize) index * element_size, value_data + (gsize) i * stride,
                             layout);
      previous = index;
    }
  return TRUE;
}

static gboolean
parse_accessors (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *accessors_j;
  guint len;
  int i;

  if (!json_object_has_member (root, "accessors"))
    return TRUE;
  accessors_j = json_object_get_array_member (root, "accessors");
  len = json_array_get_length (accessors_j);

  g_autoptr(GHashTable) slices = g_hash_table_new_full (g_bytes_hash, g_bytes_equal,
                                                        (GDestroyNotify) g_bytes_unref, NULL);

  for (i = 0; i < len; i++)
    {
      JsonObject *accessor_j = json_array_get_object_element (accessors_j, i);
      JsonNode *view_node = json_object_get_member (accessor_j, "bufferView");
      gint64 buffer_view = get_json_int (view_node, -1);
      gint64 byte_offset = get_uint_member (accessor_j, "byteOffset", 0);
      gint64 component_type = get_uint_member (accessor_j, "componentType", -1);
      gint64 count = get_uint_member (accessor_j, "count", -1);
      const char *type = get_json_string (json_object_get_member (accessor_j, "type"));
      JsonNode *sparse = json_object_get_member (accessor_j, "sparse");
      GthreeAttributeType attribute_type;
      int item_size;
      int columns = 1;
      g_autoptr(Accessor) accessor = g_new0 (Accessor, 1);

      if (!type || component_type < 0 || count <= 0 || count > G_MAXINT || byte_offset < 0 ||
          byte_offset > G_MAXUINT ||
          (view_node && (buffer_view < 0 || buffer_view >= priv->buffer_views->len)))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Invalid glTF accessor %d", i);
          return FALSE;
        }

      if (json_object_has_member (accessor_j, "normalized"))
        accessor->normalized = json_object_get_boolean_member (accessor_j, "normalized");

      switch (component_type)
        {
        case 5120: // BYTE
          attribute_type = GTHREE_ATTRIBUTE_TYPE_INT8;
          break;
        case 5121: // UNSIGNED_BYTE
          attribute_type = GTHREE_ATTRIBUTE_TYPE_UINT8;
          break;
        case 5122: // SHORT
          attribute_type = GTHREE_ATTRIBUTE_TYPE_INT16;
          break;
        case 5123: // UNSIGNED_SHORT
          attribute_type = GTHREE_ATTRIBUTE_TYPE_UINT16;
          break;
        case 5125: // UNSIGNED_INT
          attribute_type = GTHREE_ATTRIBUTE_TYPE_UINT32;
          break;
        case 5126: // FLOAT
          attribute_type = GTHREE_ATTRIBUTE_TYPE_FLOAT;
          break;
          default: {
            g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE,
                         "Unsupported accessor component type %d", (int) component_type);
            return FALSE;
          }
        }
      int attribute_type_size = gthree_attribute_type_length (attribute_type);

      if (strcmp (type, "SCALAR") == 0)
        item_size = 1;
      else if (strcmp (type, "VEC2") == 0)
        item_size = 2;
      else if (strcmp (type, "VEC3") == 0)
        item_size = 3;
      else if (strcmp (type, "VEC4") == 0)
        item_size = 4;
      else if (strcmp (type, "MAT2") == 0)
        {
          columns = 2;
          item_size = 4;
        }
      else if (strcmp (type, "MAT3") == 0)
        {
          columns = 3;
          item_size = 9;
        }
      else if (strcmp (type, "MAT4") == 0)
        {
          columns = 4;
          item_size = 16;
        }
      else
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE,
                       "Unsupported type %s", type);
          return FALSE;
        }

      accessor->item_size = item_size;
      accessor->count = count;
      int item_bytes = item_size * attribute_type_size;
      int column_bytes = item_bytes / columns;
      int column_stride = columns > 1 ? (column_bytes + 3) & ~3 : column_bytes;
      AccessorLayout layout = { columns, column_bytes, column_stride, attribute_type_size };
      int item_stride = columns * column_stride;
      int item_span = item_stride - (column_stride - column_bytes);
      if (count > G_MAXINT / item_bytes)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Accessor %d is too large", i);
          return FALSE;
        }
      if (!view_node)
        accessor->array = gthree_attribute_array_new (attribute_type, count, item_size);
      else
        {
          BufferView *view = g_ptr_array_index (priv->buffer_views, buffer_view);
          int stride = view->byte_stride ? view->byte_stride : item_stride;
          guint64 end = byte_offset + (guint64) (count - 1) * stride + item_span;
          if (stride < item_stride || stride % attribute_type_size != 0 ||
              byte_offset % attribute_type_size != 0 || end > view->byte_length ||
              count * stride > G_MAXINT)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Accessor %d exceeds its buffer view or has invalid alignment", i);
              return FALSE;
            }

          guint field_offset = stride == item_bytes ? 0 : byte_offset % stride;
          if (sparse || item_stride != item_bytes || field_offset + item_bytes > stride ||
              (G_BYTE_ORDER == G_BIG_ENDIAN && attribute_type_size > 1))
            {
              const guint8 *src =
                  (const guint8 *) g_bytes_get_data (view->bytes, NULL) + byte_offset;
              accessor->array = gthree_attribute_array_new (attribute_type, count, item_size);
              guint8 *dest = gthree_attribute_array_peek_uint8 (accessor->array);
              for (guint j = 0; j < count; j++)
                copy_accessor_element (dest + (gsize) j * item_bytes, src + (gsize) j * stride,
                                       &layout);
            }
          else
            {
              guint start = byte_offset - field_offset;
              guint key[] = { buffer_view, attribute_type, start, stride, count };
              g_autoptr(GBytes) slice = g_bytes_new (key, sizeof key);
              accessor->item_offset = field_offset / attribute_type_size;
              GthreeAttributeArray *shared = g_hash_table_lookup (slices, slice);
              if (shared)
                accessor->array = gthree_attribute_array_ref (shared);
              else
                {
                  const guint8 *src = g_bytes_get_data (view->bytes, NULL);
                  accessor->array = gthree_attribute_array_new (attribute_type, count,
                                                                stride / attribute_type_size);
                  memcpy (gthree_attribute_array_peek_uint8 (accessor->array), src + start,
                          MIN (count * stride, view->byte_length - start));
                  g_hash_table_insert (slices, g_steal_pointer (&slice), accessor->array);
                }
            }
        }

      if (sparse && !apply_sparse_accessor (priv, accessor, sparse, &layout))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Accessor %d has invalid sparse indices or values", i);
          return FALSE;
        }
      g_ptr_array_add (priv->accessors, g_steal_pointer (&accessor));
    }

  return TRUE;
}

static GthreeWrapping
convert_wrapping (int wrapping)
{
  if (wrapping == 33071)
    return GTHREE_WRAPPING_CLAMP;
  if (wrapping == 33648)
    return GTHREE_WRAPPING_MIRRORED;
  if (wrapping == 10497)
    return GTHREE_WRAPPING_REPEAT;

  g_warning ("unknown wrapping %d", wrapping);
  return GTHREE_WRAPPING_REPEAT;
}

static GthreeFilter
convert_filter (int filter)
{
  if (filter == 9728)
    return GTHREE_FILTER_NEAREST;
  if (filter == 9729)
    return GTHREE_FILTER_LINEAR;
  if (filter == 9984)
    return GTHREE_FILTER_NEAREST_MIPMAP_NEAREST;
  if (filter == 9985)
    return GTHREE_FILTER_LINEAR_MIPMAP_NEAREST;
  if (filter == 9986)
    return GTHREE_FILTER_NEAREST_MIPMAP_LINEAR;
  if (filter == 9987)
    return GTHREE_FILTER_LINEAR_MIPMAP_LINEAR;

  g_warning ("unknown filter %d", filter);
  return GTHREE_FILTER_NEAREST;
}

static gboolean
parse_samplers (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *samplers_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "samplers"))
    return TRUE;

  samplers_j = json_object_get_array_member (root, "samplers");
  len = json_array_get_length (samplers_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *sampler_j = json_array_get_object_element (samplers_j, i);
      g_autoptr(Sampler) sampler = g_new0 (Sampler, 1);

      sampler->mag_filter = GTHREE_FILTER_LINEAR;
      sampler->min_filter = GTHREE_FILTER_LINEAR_MIPMAP_LINEAR;
      sampler->wrap_s = GTHREE_WRAPPING_REPEAT;
      sampler->wrap_t = GTHREE_WRAPPING_REPEAT;

      if (json_object_has_member (sampler_j, "magFilter"))
        sampler->mag_filter = convert_filter (json_object_get_int_member (sampler_j, "magFilter"));
      if (json_object_has_member (sampler_j, "minFilter"))
        sampler->min_filter = convert_filter (json_object_get_int_member (sampler_j, "minFilter"));
      if (json_object_has_member (sampler_j, "wrapS"))
        sampler->wrap_s = convert_wrapping (json_object_get_int_member (sampler_j, "wrapS"));
      if (json_object_has_member (sampler_j, "wrapT"))
        sampler->wrap_t = convert_wrapping (json_object_get_int_member (sampler_j, "wrapT"));

      g_ptr_array_add (priv->samplers, g_steal_pointer (&sampler));
    }

  return TRUE;
}

static GdkPixbuf *
load_image (GthreeLoaderPrivate *priv,
            JsonObject *image_j,
            guint i,
            GFile *base_path,
            GError **error)
{
  g_autoptr(GBytes) bytes = NULL;

  if (json_object_has_member (image_j, "uri"))
    {
      const char *uri = get_json_string (json_object_get_member (image_j, "uri"));

      if (!uri || !*uri)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Image %u has an invalid URI", i);
          return NULL;
        }
      bytes = load_uri (uri, base_path, error);
      if (bytes == NULL)
        return NULL;
    }
  else if (json_object_has_member (image_j, "bufferView"))
    {
      BufferView *view;
      gint64 v = get_uint_member (image_j, "bufferView", -1);

      if (v < 0 || v >= priv->buffer_views->len)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "No buffer view %d in image %u", (int) v, i);
          return NULL;
        }
      view = g_ptr_array_index (priv->buffer_views, v);
      bytes = g_bytes_ref (view->bytes);
    }
  else
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                   "Missing url or bufferView from image buffer %u", i);
      return NULL;
    }

  g_autoptr(GInputStream) in = g_memory_input_stream_new_from_bytes (bytes);
  g_autoptr(GError) cause = NULL;
  GdkPixbuf *pixbuf = gdk_pixbuf_new_from_stream (in, NULL, &cause);
  if (!pixbuf)
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_RESOURCE,
                   "Could not decode glTF image %u: %s", i, cause->message);
    }
  return pixbuf;
}

static char *
get_texture_name (JsonObject *texture, JsonObject *image, guint index)
{
  const char *name = get_json_string (json_object_get_member (texture, "name"));
  if (!name || !*name)
    name = get_json_string (json_object_get_member (image, "name"));
  if (name && *name)
    return g_strdup (name);

  const char *uri = get_json_string (json_object_get_member (image, "uri"));
  g_autofree char *path = NULL;
  if (uri && g_ascii_strncasecmp (uri, "data:", 5) != 0 &&
      g_uri_split (uri, G_URI_FLAGS_NONE, NULL, NULL, NULL, NULL, &path, NULL, NULL, NULL) && *path)
    return g_path_get_basename (path);

  return g_strdup_printf ("textures[%u]", index);
}

static gboolean
parse_textures (GthreeLoader *loader, JsonObject *root, GFile *base_path, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *textures_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "textures"))
    return TRUE;

  JsonArray *images = json_object_has_member (root, "images")
                          ? json_object_get_array_member (root, "images")
                          : NULL;
  guint image_count = images ? json_array_get_length (images) : 0;
  g_autoptr(GHashTable) decoded_images =
                g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, g_object_unref);

  textures_j = json_object_get_array_member (root, "textures");
  len = json_array_get_length (textures_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *texture_j = json_array_get_object_element (textures_j, i);
      int sampler_idx;
      Sampler default_sampler = { GTHREE_FILTER_LINEAR, GTHREE_FILTER_LINEAR,
                                  GTHREE_WRAPPING_REPEAT, GTHREE_WRAPPING_REPEAT };
      Sampler *sampler;
      GdkPixbuf *image;

      if (json_object_has_member (texture_j, "sampler"))
        {
          sampler_idx = json_object_get_int_member (texture_j, "sampler");
          if (sampler_idx < 0 || sampler_idx >= priv->samplers->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Texture refers to non-existing sampler %d", sampler_idx);
              return FALSE;
            }
          sampler = g_ptr_array_index (priv->samplers, sampler_idx);
        }
      else
        {
          sampler = &default_sampler;
        }

      gint64 source_idx = get_uint_member (texture_j, "source", -1);
      if (priv->supports_webp)
        {
          g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, texture_j);
          JsonNode *webp =
              extensions ? json_object_get_member (extensions, "EXT_texture_webp") : NULL;
          if (webp)
            {
              if (!JSON_NODE_HOLDS_OBJECT (webp))
                {
                  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                       "Invalid EXT_texture_webp object");
                  return FALSE;
                }
              source_idx = get_uint_member (json_node_get_object (webp), "source", -1);
            }
        }

      if (source_idx < 0 || source_idx >= image_count)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Texture refers to non-existing image %" G_GINT64_FORMAT, source_idx);
          return FALSE;
        }

      JsonObject *image_j = json_array_get_object_element (images, source_idx);
      gpointer key = GUINT_TO_POINTER ((guint) source_idx);
      image = g_hash_table_lookup (decoded_images, key);
      if (!image)
        {
          image = load_image (priv, image_j, source_idx, base_path, error);
          if (!image)
            return FALSE;
          g_hash_table_insert (decoded_images, key, image);
        }

      Texture *texture = g_new0 (Texture, 1);
      texture->name = get_texture_name (texture_j, image_j, i);
      texture->image = g_object_ref (image);
      texture->sampler = *sampler;
      texture->variants = g_ptr_array_new_with_free_func (g_object_unref);
      g_ptr_array_add (priv->textures, texture);
    }

  return TRUE;
}

static GthreeTexture *
parse_texture_ref (GthreeLoader *loader, JsonObject *texture_def, GthreeEncodingFormat encoding)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  gint64 index = json_object_get_int_member (texture_def, "index");

  if (index < 0 || index >= priv->textures->len)
    {
      g_warning ("Texture reference has invalid index %" G_GINT64_FORMAT, index);
      return NULL;
    }

  gboolean animated =
      priv->animated_textures && g_hash_table_contains (priv->animated_textures, texture_def);
  if (animated)
    {
      GthreeTexture *existing = g_hash_table_lookup (priv->animated_textures, texture_def);
      if (existing)
        return g_object_ref (existing);
    }

  Texture *source = g_ptr_array_index (priv->textures, index);
  GdkPixbuf *image = source->image;
  g_autoptr(GthreeTexture) texture = gthree_texture_new_from_memory (
      gdk_pixbuf_read_pixels (image), gdk_pixbuf_get_width (image), gdk_pixbuf_get_height (image),
      gdk_pixbuf_get_rowstride (image),
      gdk_pixbuf_get_has_alpha (image) ? GTHREE_MEMORY_FORMAT_R8G8B8A8
                                       : GTHREE_MEMORY_FORMAT_R8G8B8,
      0, g_object_unref, g_object_ref (image));
  gthree_texture_set_name (texture, source->name);
  gthree_texture_set_wrap_s (texture, source->sampler.wrap_s);
  gthree_texture_set_wrap_t (texture, source->sampler.wrap_t);
  gthree_texture_set_mag_filter (texture, source->sampler.mag_filter);
  gthree_texture_set_min_filter (texture, source->sampler.min_filter);
  gthree_texture_set_encoding (texture, encoding);

  if (json_object_has_member (texture_def, "texCoord"))
    gthree_texture_set_channel (texture, json_object_get_int_member (texture_def, "texCoord"));

  g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, texture_def);
  if (extensions)
    {
      if (json_object_has_member (extensions, "KHR_texture_transform"))
        {
          JsonObject *transform =
              json_object_get_object_member (extensions, "KHR_texture_transform");
          if (json_object_has_member (transform, "offset"))
            {
              JsonArray *arr = json_object_get_array_member (transform, "offset");
              graphene_vec2_t offset;
              graphene_vec2_init (&offset, json_array_get_double_element (arr, 0),
                                  json_array_get_double_element (arr, 1));
              gthree_texture_set_offset (texture, &offset);
            }
          if (json_object_has_member (transform, "scale"))
            {
              JsonArray *arr = json_object_get_array_member (transform, "scale");
              graphene_vec2_t repeat;
              graphene_vec2_init (&repeat, json_array_get_double_element (arr, 0),
                                  json_array_get_double_element (arr, 1));
              gthree_texture_set_repeat (texture, &repeat);
            }
          if (json_object_has_member (transform, "rotation"))
            gthree_texture_set_rotation (texture,
                                         json_object_get_double_member (transform, "rotation"));
          if (json_object_has_member (transform, "texCoord"))
            gthree_texture_set_channel (texture,
                                        json_object_get_int_member (transform, "texCoord"));
        }
    }

  if (animated)
    {
      g_hash_table_replace (priv->animated_textures, texture_def, g_object_ref (texture));
      return g_steal_pointer (&texture);
    }

  for (guint i = 0; i < source->variants->len; i++)
    {
      GthreeTexture *variant = g_ptr_array_index (source->variants, i);
      if (gthree_texture_get_channel (variant) == gthree_texture_get_channel (texture) &&
          gthree_texture_get_encoding (variant) == encoding &&
          gthree_texture_get_rotation (variant) == gthree_texture_get_rotation (texture) &&
          graphene_vec2_equal (gthree_texture_get_offset (variant),
                               gthree_texture_get_offset (texture)) &&
          graphene_vec2_equal (gthree_texture_get_repeat (variant),
                               gthree_texture_get_repeat (texture)))
        return g_object_ref (variant);
    }
  g_ptr_array_add (source->variants, g_object_ref (texture));
  return g_steal_pointer (&texture);
}

static void
parse_base_color (GthreeLoader *loader, GthreeMeshMaterial *material, JsonObject *pbr)
{
  graphene_vec3_t color;
  float opacity = 1;

  graphene_vec3_init (&color, 1, 1, 1);
  if (pbr && json_object_has_member (pbr, "baseColorFactor"))
    parse_color (json_object_get_array_member (pbr, "baseColorFactor"), &color, &opacity);

  g_object_set (material, "color", &color, "opacity", (double) opacity, NULL);
  if (pbr && json_object_has_member (pbr, "baseColorTexture"))
    {
      g_autoptr(GthreeTexture) texture = parse_texture_ref (
          loader, json_object_get_object_member (pbr, "baseColorTexture"),
          GTHREE_ENCODING_FORMAT_SRGB);
      g_object_set (material, "map", texture, NULL);
    }
}

static gboolean
parse_materials (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *materials_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "materials"))
    return TRUE;

  materials_j = json_object_get_array_member (root, "materials");
  len = json_array_get_length (materials_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *material_j = json_array_get_object_element (materials_j, i);
      g_autoptr(GthreeMeshMaterial) material = NULL;
      g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, material_j);
      graphene_vec3_t color;
      float color_alpha = 1.0;
      const char *alpha_mode = "OPAQUE";
      g_autofree char *name = NULL;

      if (json_object_has_member (material_j, "name"))
        name = g_strdup (json_object_get_string_member (material_j, "name"));
      else
        name = g_strdup_printf ("material_%d", i);

      graphene_vec3_init (&color, 1.0, 1.0, 1.0);

      gboolean unlit = extensions && json_object_has_member (extensions, "KHR_materials_unlit");
      if (unlit)
        {
          JsonNode *pbr = json_object_get_member (material_j, "pbrMetallicRoughness");
          material = GTHREE_MESH_MATERIAL (gthree_mesh_basic_material_new ());
          parse_base_color (loader, material, pbr ? json_node_get_object (pbr) : NULL);
        }
      else if (extensions &&
               json_object_has_member (extensions, "KHR_materials_pbrSpecularGlossiness"))
        {
          JsonObject *specglos =
              json_object_get_object_member (extensions, "KHR_materials_pbrSpecularGlossiness");
          double glossiness_factor = 1.0;

          material = GTHREE_MESH_MATERIAL (gthree_mesh_standard_material_new ());

          if (json_object_has_member (specglos, "diffuseFactor"))
            parse_color (json_object_get_array_member (specglos, "diffuseFactor"), &color,
                         &color_alpha);
          gthree_mesh_standard_material_set_color (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                   &color);
          gthree_material_set_opacity (GTHREE_MATERIAL (material), color_alpha);

          gthree_mesh_standard_material_set_metalness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                       0.0);

          if (json_object_has_member (specglos, "glossinessFactor"))
            glossiness_factor = json_object_get_double_member (specglos, "glossinessFactor");
          gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                       1.0 - glossiness_factor);

          if (json_object_has_member (specglos, "diffuseTexture"))
            {
              g_autoptr(GthreeTexture) texture = parse_texture_ref (
                  loader, json_object_get_object_member (specglos, "diffuseTexture"),
                  GTHREE_ENCODING_FORMAT_SRGB);
              gthree_mesh_standard_material_set_map (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                     texture);
            }

          if (json_object_has_member (specglos, "specularGlossinessTexture"))
            {
              g_autoptr(GthreeTexture) texture = parse_texture_ref (
                  loader, json_object_get_object_member (specglos, "specularGlossinessTexture"),
                  GTHREE_ENCODING_FORMAT_LINEAR);
              gthree_mesh_standard_material_set_roughness_map (
                  GTHREE_MESH_STANDARD_MATERIAL (material), texture);
            }
        }
      else
        {
          g_autoptr(JsonObject) defaults = NULL;
          JsonObject *pbr;
          if (json_object_has_member (material_j, "pbrMetallicRoughness"))
            pbr = json_object_get_object_member (material_j, "pbrMetallicRoughness");
          else
            pbr = defaults = json_object_new ();
          double metallic_factor = 1.0, roughness_factor = 1.0;
          gboolean need_physical =
              extensions && (json_object_has_member (extensions, "KHR_materials_clearcoat") ||
                             json_object_has_member (extensions, "KHR_materials_sheen") ||
                             json_object_has_member (extensions, "KHR_materials_transmission") ||
                             json_object_has_member (extensions, "KHR_materials_volume") ||
                             json_object_has_member (extensions, "KHR_materials_ior") ||
                             json_object_has_member (extensions, "KHR_materials_iridescence") ||
                             json_object_has_member (extensions, "KHR_materials_anisotropy") ||
                             json_object_has_member (extensions, "KHR_materials_specular") ||
                             json_object_has_member (extensions, "KHR_materials_dispersion"));

          if (need_physical)
            material = GTHREE_MESH_MATERIAL (gthree_mesh_physical_material_new ());
          else
            material = GTHREE_MESH_MATERIAL (gthree_mesh_standard_material_new ());

          parse_base_color (loader, material, pbr);

          if (json_object_has_member (pbr, "metallicFactor"))
            metallic_factor = json_object_get_double_member (pbr, "metallicFactor");
          gthree_mesh_standard_material_set_metalness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                       metallic_factor);

          if (json_object_has_member (pbr, "roughnessFactor"))
            roughness_factor = json_object_get_double_member (pbr, "roughnessFactor");
          gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                       roughness_factor);

          if (json_object_has_member (pbr, "metallicRoughnessTexture"))
            {
              g_autoptr(GthreeTexture) texture = parse_texture_ref (
                  loader, json_object_get_object_member (pbr, "metallicRoughnessTexture"),
                  GTHREE_ENCODING_FORMAT_LINEAR);
              gthree_mesh_standard_material_set_roughness_map (
                  GTHREE_MESH_STANDARD_MATERIAL (material), texture);
              gthree_mesh_standard_material_set_metalness_map (
                  GTHREE_MESH_STANDARD_MATERIAL (material), texture);
            }

          if (need_physical)
            {
              GthreeMeshPhysicalMaterial *phys = GTHREE_MESH_PHYSICAL_MATERIAL (material);

              if (extensions && json_object_has_member (extensions, "KHR_materials_ior"))
                {
                  JsonObject *ext = json_object_get_object_member (extensions, "KHR_materials_ior");
                  if (json_object_has_member (ext, "ior"))
                    {
                      float ior = json_object_get_double_member (ext, "ior");
                      gthree_mesh_physical_material_set_ior (phys, ior == 0 ? 1000 : ior);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_clearcoat"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_clearcoat");
                  if (json_object_has_member (ext, "clearcoatFactor"))
                    gthree_mesh_physical_material_set_clearcoat (
                        phys, json_object_get_double_member (ext, "clearcoatFactor"));
                  if (json_object_has_member (ext, "clearcoatRoughnessFactor"))
                    gthree_mesh_physical_material_set_clearcoat_roughness (
                        phys, json_object_get_double_member (ext, "clearcoatRoughnessFactor"));
                  if (json_object_has_member (ext, "clearcoatTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "clearcoatTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_clearcoat_map (phys, texture);
                    }
                  if (json_object_has_member (ext, "clearcoatRoughnessTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "clearcoatRoughnessTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_clearcoat_roughness_map (phys, texture);
                    }
                  if (json_object_has_member (ext, "clearcoatNormalTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "clearcoatNormalTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_clearcoat_normal_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_sheen"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_sheen");
                  graphene_vec3_t sheen_color;
                  graphene_vec3_init (&sheen_color, 0, 0, 0);

                  gthree_mesh_physical_material_set_sheen (phys, 1.0);
                  if (json_object_has_member (ext, "sheenColorFactor"))
                    parse_color (json_object_get_array_member (ext, "sheenColorFactor"),
                                 &sheen_color, NULL);
                  gthree_mesh_physical_material_set_sheen_color (phys, &sheen_color);
                  if (json_object_has_member (ext, "sheenRoughnessFactor"))
                    gthree_mesh_physical_material_set_sheen_roughness (
                        phys, json_object_get_double_member (ext, "sheenRoughnessFactor"));
                  if (json_object_has_member (ext, "sheenColorTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "sheenColorTexture"),
                          GTHREE_ENCODING_FORMAT_SRGB);
                      gthree_mesh_physical_material_set_sheen_color_map (phys, texture);
                    }
                  if (json_object_has_member (ext, "sheenRoughnessTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "sheenRoughnessTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_sheen_roughness_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_transmission"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_transmission");
                  if (json_object_has_member (ext, "transmissionFactor"))
                    gthree_mesh_physical_material_set_transmission (
                        phys, json_object_get_double_member (ext, "transmissionFactor"));
                  if (json_object_has_member (ext, "transmissionTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "transmissionTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_transmission_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_volume"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_volume");
                  if (json_object_has_member (ext, "thicknessFactor"))
                    gthree_mesh_physical_material_set_thickness (
                        phys, json_object_get_double_member (ext, "thicknessFactor"));
                  if (json_object_has_member (ext, "attenuationDistance"))
                    {
                      float distance = json_object_get_double_member (ext, "attenuationDistance");
                      if (distance > 0)
                        gthree_mesh_physical_material_set_attenuation_distance (phys, distance);
                    }
                  if (json_object_has_member (ext, "attenuationColor"))
                    {
                      graphene_vec3_t att_color;
                      parse_color (json_object_get_array_member (ext, "attenuationColor"),
                                   &att_color, NULL);
                      gthree_mesh_physical_material_set_attenuation_color (phys, &att_color);
                    }
                  if (json_object_has_member (ext, "thicknessTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "thicknessTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_thickness_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_iridescence"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_iridescence");
                  if (json_object_has_member (ext, "iridescenceFactor"))
                    gthree_mesh_physical_material_set_iridescence (
                        phys, json_object_get_double_member (ext, "iridescenceFactor"));
                  if (json_object_has_member (ext, "iridescenceIor"))
                    gthree_mesh_physical_material_set_iridescence_ior (
                        phys, json_object_get_double_member (ext, "iridescenceIor"));
                  if (json_object_has_member (ext, "iridescenceThicknessMinimum"))
                    gthree_mesh_physical_material_set_iridescence_thickness_min (
                        phys, json_object_get_double_member (ext, "iridescenceThicknessMinimum"));
                  if (json_object_has_member (ext, "iridescenceThicknessMaximum"))
                    gthree_mesh_physical_material_set_iridescence_thickness_max (
                        phys, json_object_get_double_member (ext, "iridescenceThicknessMaximum"));
                  if (json_object_has_member (ext, "iridescenceTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "iridescenceTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_iridescence_map (phys, texture);
                    }
                  if (json_object_has_member (ext, "iridescenceThicknessTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader,
                          json_object_get_object_member (ext, "iridescenceThicknessTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_iridescence_thickness_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_anisotropy"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_anisotropy");
                  if (json_object_has_member (ext, "anisotropyStrength"))
                    gthree_mesh_physical_material_set_anisotropy (
                        phys, json_object_get_double_member (ext, "anisotropyStrength"));
                  if (json_object_has_member (ext, "anisotropyRotation"))
                    gthree_mesh_physical_material_set_anisotropy_rotation (
                        phys, json_object_get_double_member (ext, "anisotropyRotation"));
                  if (json_object_has_member (ext, "anisotropyTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "anisotropyTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_anisotropy_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_specular"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_specular");
                  if (json_object_has_member (ext, "specularFactor"))
                    gthree_mesh_physical_material_set_specular_intensity (
                        phys, json_object_get_double_member (ext, "specularFactor"));
                  if (json_object_has_member (ext, "specularColorFactor"))
                    {
                      graphene_vec3_t spec_color;
                      parse_color (json_object_get_array_member (ext, "specularColorFactor"),
                                   &spec_color, NULL);
                      gthree_mesh_physical_material_set_specular_color (phys, &spec_color);
                    }
                  if (json_object_has_member (ext, "specularTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "specularTexture"),
                          GTHREE_ENCODING_FORMAT_LINEAR);
                      gthree_mesh_physical_material_set_specular_intensity_map (phys, texture);
                    }
                  if (json_object_has_member (ext, "specularColorTexture"))
                    {
                      g_autoptr(GthreeTexture) texture = parse_texture_ref (
                          loader, json_object_get_object_member (ext, "specularColorTexture"),
                          GTHREE_ENCODING_FORMAT_SRGB);
                      gthree_mesh_physical_material_set_specular_color_map (phys, texture);
                    }
                }

              if (extensions && json_object_has_member (extensions, "KHR_materials_dispersion"))
                {
                  JsonObject *ext =
                      json_object_get_object_member (extensions, "KHR_materials_dispersion");
                  if (json_object_has_member (ext, "dispersion"))
                    gthree_mesh_physical_material_set_dispersion (
                        phys, json_object_get_double_member (ext, "dispersion"));
                }
            }
        }
      gthree_material_set_name (GTHREE_MATERIAL (material), name);

      if (!unlit)
        {
          if (json_object_has_member (material_j, "normalTexture"))
            {
              JsonObject *texture_j = json_object_get_object_member (material_j, "normalTexture");
              g_autoptr(GthreeTexture) texture =
                            parse_texture_ref (loader, texture_j, GTHREE_ENCODING_FORMAT_LINEAR);
              graphene_vec2_t normal_scale;
              float scale = 1.0;

              g_object_set (material, "normal-map", texture, NULL);

              if (json_object_has_member (texture_j, "scale"))
                scale = json_object_get_double_member (texture_j, "scale");
              graphene_vec2_init (&normal_scale, scale, scale);

              g_object_set (material, "normal-scale", &normal_scale, NULL);
            }

          if (json_object_has_member (material_j, "occlusionTexture"))
            {
              JsonObject *texture_j =
                  json_object_get_object_member (material_j, "occlusionTexture");
              g_autoptr(GthreeTexture) texture =
                            parse_texture_ref (loader, texture_j, GTHREE_ENCODING_FORMAT_LINEAR);
              double intensity = 1.0;

              g_object_set (material, "ao-map", texture, NULL);

              if (json_object_get_member (texture_j, "strength"))
                intensity = json_object_get_double_member (texture_j, "strength");

              g_object_set (material, "ao-map-intensity", intensity, NULL);
            }

          if (json_object_has_member (material_j, "emissiveFactor"))
            {
              graphene_vec3_t e_color;

              parse_color (json_object_get_array_member (material_j, "emissiveFactor"), &e_color,
                           NULL);
              g_object_set (material, "emissive-color", &e_color, NULL);
            }

          if (json_object_has_member (material_j, "emissiveTexture"))
            {
              JsonObject *texture_j = json_object_get_object_member (material_j, "emissiveTexture");
              g_autoptr(GthreeTexture) texture =
                            parse_texture_ref (loader, texture_j, GTHREE_ENCODING_FORMAT_SRGB);
              g_object_set (material, "emissive-map", texture, NULL);
            }

          JsonNode *emissive =
              extensions ? json_object_get_member (extensions, "KHR_materials_emissive_strength")
                         : NULL;
          if (emissive)
            {
              double strength =
                  JSON_NODE_HOLDS_OBJECT (emissive)
                      ? get_number_member (json_node_get_object (emissive), "emissiveStrength", 1)
                      : NAN;
              if (!isfinite (strength) || strength < 0 || strength > G_MAXFLOAT)
                {
                  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                       "Invalid glTF emissive strength");
                  return FALSE;
                }
              gthree_mesh_standard_material_set_emissive_intensity (
                  GTHREE_MESH_STANDARD_MATERIAL (material), strength);
            }
        }

      if (json_object_has_member (material_j, "doubleSided") &&
          json_object_get_boolean_member (material_j, "doubleSided"))
        gthree_material_set_side (GTHREE_MATERIAL (material), GTHREE_SIDE_DOUBLE);

      if (json_object_has_member (material_j, "alphaMode"))
        alpha_mode = json_object_get_string_member (material_j, "alphaMode");

      if (g_strcmp0 (alpha_mode, "BLEND") == 0)
        {
          gthree_material_set_is_transparent (GTHREE_MATERIAL (material), TRUE);
        }
      else
        {
          gthree_material_set_is_transparent (GTHREE_MATERIAL (material), FALSE);
          if (g_strcmp0 (alpha_mode, "MASK") == 0)
            {
              double alpha_test = 0.5;
              if (json_object_has_member (material_j, "alphaCutoff"))
                alpha_test = json_object_get_double_member (material_j, "alphaCutoff");
              gthree_material_set_alpha_test (GTHREE_MATERIAL (material), alpha_test);
            }
        }

      g_ptr_array_add (priv->materials, g_steal_pointer (&material));
    }

  return TRUE;
}

static const char *
gltl_attribute_name_to_gthree (const char *attr_name)
{
  if (strcmp (attr_name, "POSITION") == 0)
    return "position";
  else if (strcmp (attr_name, "NORMAL") == 0)
    return "normal";
  else if (strcmp (attr_name, "TANGENT") == 0)
    return "tangent";
  else if (strcmp (attr_name, "TEXCOORD_0") == 0)
    return "uv";
  else if (strcmp (attr_name, "TEXCOORD_1") == 0)
    return "uv1";
  else if (strcmp (attr_name, "TEXCOORD_2") == 0)
    return "uv2";
  else if (strcmp (attr_name, "TEXCOORD_3") == 0)
    return "uv3";
  else if (strcmp (attr_name, "COLOR_0") == 0)
    return "color";
  else if (strcmp (attr_name, "WEIGHTS_0") == 0)
    return "skinWeight";
  else if (strcmp (attr_name, "JOINTS_0") == 0)
    return "skinIndex";
  else
    return attr_name;
}

static float
normalized_component_scale (GthreeAttributeType type)
{
  switch (type)
    {
    case GTHREE_ATTRIBUTE_TYPE_INT8:
      return 1.f / 127;
    case GTHREE_ATTRIBUTE_TYPE_UINT8:
      return 1.f / 255;
    case GTHREE_ATTRIBUTE_TYPE_INT16:
      return 1.f / 32767;
    case GTHREE_ATTRIBUTE_TYPE_UINT16:
      return 1.f / 65535;
    default:
      return 0;
    }
}

static gboolean
validate_quantized_attributes (GthreeGeometry *geometry, GList *semantics, GError **error)
{
  for (GList *l = semantics; l; l = l->next)
    {
      const char *semantic = l->data;
      int size;
      if (g_str_equal (semantic, "POSITION") || g_str_equal (semantic, "NORMAL"))
        size = 3;
      else if (g_str_equal (semantic, "TANGENT"))
        size = 4;
      else if (g_str_has_prefix (semantic, "TEXCOORD_"))
        size = 2;
      else
        continue;

      const char *name = gltl_attribute_name_to_gthree (semantic);
      GthreeAttribute *attribute = gthree_geometry_get_attribute (geometry, name);
      if (!attribute)
        continue;

      GthreeAttributeType type = gthree_attribute_get_attribute_type (attribute);
      if ((type != GTHREE_ATTRIBUTE_TYPE_FLOAT && gthree_attribute_type_length (type) > 2) ||
          gthree_attribute_get_item_size (attribute) != size ||
          gthree_attribute_get_count (attribute) > G_MAXINT / (size * sizeof (float)))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Invalid quantized glTF %s attribute", semantic);
          return FALSE;
        }
    }

  return TRUE;
}

static GthreeAttribute *
attribute_from_accessor (const char *name, Accessor *accessor)
{
  return gthree_attribute_new_with_array_interleaved (name, accessor->array, accessor->normalized,
                                                      accessor->item_size, accessor->item_offset,
                                                      accessor->count);
}

static gboolean
valid_morph_delta (Accessor *delta, gboolean quantized)
{
  GthreeAttributeType type = gthree_attribute_array_get_attribute_type (delta->array);
  return type == GTHREE_ATTRIBUTE_TYPE_FLOAT ||
         (quantized && (type == GTHREE_ATTRIBUTE_TYPE_INT8 || type == GTHREE_ATTRIBUTE_TYPE_INT16));
}

static gboolean
add_morph_targets (GthreeLoader *loader,
                   JsonNode *targets_node,
                   GthreeGeometry *geometry,
                   gboolean quantized,
                   GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  const char *semantics[] = { "POSITION", "NORMAL", "TANGENT" };
  const char *attributes[] = { "position", "normal", "tangent" };

  if (!validate_object_array (targets_node))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Invalid glTF morph targets");
      return FALSE;
    }

  gthree_geometry_set_morph_targets_relative (geometry, TRUE);
  JsonArray *targets = json_node_get_array (targets_node);
  for (int k = 0; k < G_N_ELEMENTS (attributes); k++)
    {
      GthreeAttribute *base = gthree_geometry_get_attribute (geometry, attributes[k]);
      if (!base || (k == 2 && !gthree_geometry_get_normal (geometry)))
        continue;

      gboolean used = k == 0;
      for (guint i = 0; !used && i < json_array_get_length (targets); i++)
        used = json_object_has_member (json_array_get_object_element (targets, i), semantics[k]);
      if (!used)
        continue;

      int count = gthree_attribute_get_count (base);
      for (guint i = 0; i < json_array_get_length (targets); i++)
        {
          JsonObject *target = json_array_get_object_element (targets, i);
          g_autofree char *name = g_strdup_printf ("morphTarget%u", i);
          g_autoptr(GthreeAttribute) morph = NULL;

          if (json_object_has_member (target, semantics[k]))
            {
              gint64 index = get_uint_member (target, semantics[k], -1);
              Accessor *delta = index >= 0 && index < priv->accessors->len
                                    ? g_ptr_array_index (priv->accessors, index)
                                    : NULL;

              if (!delta || !valid_morph_delta (delta, quantized) || delta->item_size != 3 ||
                  gthree_attribute_get_item_size (base) != (k == 2 ? 4 : 3) ||
                  delta->count != count ||
                  (!quantized &&
                   gthree_attribute_get_attribute_type (base) != GTHREE_ATTRIBUTE_TYPE_FLOAT))
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Invalid glTF morph target %u %s accessor", i, semantics[k]);
                  return FALSE;
                }

              morph = attribute_from_accessor (name, delta);
            }
          else
            morph = gthree_attribute_new (name, GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 3, FALSE);

          gthree_geometry_add_morph_attribute (geometry, attributes[k], morph);
        }
    }

  return TRUE;
}

static GArray *
parse_morph_weights (JsonNode *node, GError **error)
{
  if (JSON_NODE_HOLDS_ARRAY (node))
    {
      JsonArray *array = json_node_get_array (node);
      g_autoptr(GArray) weights = g_array_new (FALSE, FALSE, sizeof (float));
      for (guint i = 0; i < json_array_get_length (array); i++)
        {
          JsonNode *element = json_array_get_element (array, i);
          if (!JSON_NODE_HOLDS_VALUE (element))
            break;
          GType type = json_node_get_value_type (element);
          if (type != G_TYPE_INT64 && type != G_TYPE_DOUBLE)
            break;

          float weight = json_node_get_double (element);
          if (!isfinite (weight))
            break;

          g_array_append_val (weights, weight);
        }

      if (weights->len == json_array_get_length (array) && weights->len > 0)
        return g_steal_pointer (&weights);
    }

  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Invalid glTF morph weights");
  return NULL;
}

static gboolean
parse_meshes (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  gboolean quantized =
      g_strv_contains ((const char *const *) priv->extensions_required, "KHR_mesh_quantization");
  JsonArray *meshes_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "meshes"))
    return TRUE;

  meshes_j = json_object_get_array_member (root, "meshes");
  len = json_array_get_length (meshes_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *mesh_j = json_array_get_object_element (meshes_j, i);
      JsonArray *primitives;
      int primitives_len, j;
      g_autoptr(Mesh) mesh = g_new0 (Mesh, 1);
      mesh->primitives = g_ptr_array_new_with_free_func ((GDestroyNotify) primitive_free);

      if (json_object_has_member (mesh_j, "name"))
        mesh->name = ghtree_property_sanitize_name (json_object_get_string_member (mesh_j, "name"));

      JsonNode *primitives_node = json_object_get_member (mesh_j, "primitives");
      if (!validate_object_array (primitives_node))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Mesh %d has invalid primitives", i);
          return FALSE;
        }
      primitives = json_node_get_array (primitives_node);
      primitives_len = json_array_get_length (primitives);
      for (j = 0; j < primitives_len; j++)
        {
          JsonObject *primitive_j = json_array_get_object_element (primitives, j);
          JsonNode *attributes_node = json_object_get_member (primitive_j, "attributes");
          if (!attributes_node || !JSON_NODE_HOLDS_OBJECT (attributes_node))
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Primitive %d of mesh %d has no valid attributes object", j, i);
              return FALSE;
            }
          JsonObject *attributes = json_node_get_object (attributes_node);
          g_autoptr(Primitive) primitive = g_new0 (Primitive, 1);
          static const GthreeDrawMode modes[] = {
            GTHREE_DRAW_MODE_POINTS,       GTHREE_DRAW_MODE_LINES,
            GTHREE_DRAW_MODE_LINE_LOOP,    GTHREE_DRAW_MODE_LINE_STRIP,
            GTHREE_DRAW_MODE_TRIANGLES,    GTHREE_DRAW_MODE_TRIANGLE_STRIP,
            GTHREE_DRAW_MODE_TRIANGLE_FAN,
          };
          gint64 mode = get_uint_member (primitive_j, "mode", 4);
          if (mode < 0 || mode >= G_N_ELEMENTS (modes))
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Primitive %d of mesh %d has an invalid draw mode", j, i);
              return FALSE;
            }
          gint64 material = -1;
          g_autoptr(GList) members = json_object_get_members (attributes);
          GList *l;

          primitive->geometry = gthree_geometry_new ();

#ifdef HAVE_DRACO
          g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, primitive_j);
          if (extensions && json_object_has_member (extensions, "KHR_draco_mesh_compression"))
            {
              JsonObject *draco_ext =
                  json_object_get_object_member (extensions, "KHR_draco_mesh_compression");
              int bv_index = json_object_get_int_member (draco_ext, "bufferView");
              if (bv_index < 0 || bv_index >= priv->buffer_views->len)
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "DRACO extension refers to non-existing bufferView %d", bv_index);
                  return FALSE;
                }
              BufferView *bv = g_ptr_array_index (priv->buffer_views, bv_index);
              gsize bv_len;
              const guint8 *bv_data = g_bytes_get_data (bv->bytes, &bv_len);

              g_autoptr(GError) cause = NULL;
              if (!gthree_draco_decode (bv_data, bv_len, primitive->geometry, draco_ext, attributes,
                                        &cause))
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Could not decode Draco primitive: %s", cause->message);
                  return FALSE;
                }
            }
          else
#endif
            {
              for (l = members; l != NULL; l = l->next)
                {
                  const char *attr_name = l->data;
                  gint64 accessor_index = get_uint_member (attributes, attr_name, -1);
                  const char *gthree_name = gltl_attribute_name_to_gthree (attr_name);
                  if (accessor_index < 0 || accessor_index >= priv->accessors->len)
                    {
                      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Mesh attribute refers to non-existing accessor");
                      return FALSE;
                    }
                  Accessor *accessor = g_ptr_array_index (priv->accessors, accessor_index);
                  g_autoptr(GthreeAttribute) attribute =
                                attribute_from_accessor (gthree_name, accessor);
                  gthree_geometry_add_attribute (primitive->geometry, gthree_name, attribute);
                }

              if (json_object_has_member (primitive_j, "indices"))
                {
                  gint64 index_index = get_uint_member (primitive_j, "indices", -1);
                  g_autoptr(GthreeAttribute) attribute = NULL;
                  if (index_index < 0 || index_index >= priv->accessors->len)
                    {
                      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Mesh indices refers to non-existing accessor");
                      return FALSE;
                    }
                  Accessor *accessor = g_ptr_array_index (priv->accessors, index_index);

                  attribute = attribute_from_accessor ("index", accessor);
                  gthree_geometry_set_index (primitive->geometry, attribute);
                }
            }

          if (json_object_has_member (primitive_j, "material"))
            material = get_uint_member (primitive_j, "material", -1);

          if (quantized && !validate_quantized_attributes (primitive->geometry, members, error))
            return FALSE;

          JsonNode *targets = json_object_get_member (primitive_j, "targets");
          if (targets &&
              !add_morph_targets (loader, targets, primitive->geometry, quantized, error))
            return FALSE;

          if (material != -1)
            {
              if (material < 0 || material >= priv->materials->len)
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Primitive refers to non-existing material %" G_GINT64_FORMAT,
                               material);
                  return FALSE;
                }
              primitive->material = g_object_ref (g_ptr_array_index (priv->materials, material));
            }
          else
            primitive->material = g_object_ref (priv->default_material);

          primitive->mode = modes[mode];

          g_ptr_array_add (mesh->primitives, g_steal_pointer (&primitive));
        }

      JsonNode *weights = json_object_get_member (mesh_j, "weights");
      if (weights)
        {
          mesh->weights = parse_morph_weights (weights, error);
          if (!mesh->weights)
            return FALSE;
        }

      g_ptr_array_add (priv->meshes, g_steal_pointer (&mesh));
    }

  return TRUE;
}

static gboolean
parse_cameras (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *cameras_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "cameras"))
    return TRUE;

  cameras_j = json_object_get_array_member (root, "cameras");
  len = json_array_get_length (cameras_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *camera_j = json_array_get_object_element (cameras_j, i);
      g_autoptr(Camera) camera = g_new0 (Camera, 1);
      const char *type = json_object_get_string_member (camera_j, "type");

      if (json_object_has_member (camera_j, "name"))
        camera->name =
            ghtree_property_sanitize_name (json_object_get_string_member (camera_j, "name"));

      if (strcmp (type, "perspective") == 0)
        {
          JsonObject *perspective = json_object_get_object_member (camera_j, "perspective");

          camera->perspective = TRUE;

          camera->yfov = json_object_get_double_member (perspective, "yfov");
          camera->znear = json_object_get_double_member (perspective, "znear");

          camera->aspect_ratio = 1;
          if (json_object_has_member (perspective, "aspectRatio"))
            camera->aspect_ratio = json_object_get_double_member (perspective, "aspectRatio");

          camera->zfar = INFINITY;
          if (json_object_has_member (perspective, "zfar"))
            camera->zfar = json_object_get_double_member (perspective, "zfar");
        }
      else if (strcmp (type, "orthographic") == 0)
        {
          JsonObject *orthographic = json_object_get_object_member (camera_j, "orthographic");

          camera->perspective = FALSE;

          camera->xmag = json_object_get_double_member (orthographic, "xmag");
          camera->ymag = json_object_get_double_member (orthographic, "ymag");
          camera->znear = json_object_get_double_member (orthographic, "znear");
          camera->zfar = json_object_get_double_member (orthographic, "zfar");
        }
      else
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE,
                       "Unsupported camera type %s", type);
          return FALSE;
        }

      camera->instances = g_ptr_array_new_with_free_func (g_object_unref);
      g_ptr_array_add (priv->cameras, g_steal_pointer (&camera));
    }

  return TRUE;
}

static gboolean
parse_lights (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, root);
  JsonNode *extension =
      extensions ? json_object_get_member (extensions, "KHR_lights_punctual") : NULL;
  if (!extension)
    return TRUE;

  JsonNode *lights_node = JSON_NODE_HOLDS_OBJECT (extension)
                              ? json_object_get_member (json_node_get_object (extension), "lights")
                              : NULL;
  if (!validate_object_array (lights_node))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Invalid glTF punctual lights array");
      return FALSE;
    }

  JsonArray *lights = json_node_get_array (lights_node);
  for (guint i = 0; i < json_array_get_length (lights); i++)
    {
      JsonObject *def = json_array_get_object_element (lights, i);
      g_autoptr(Light) light = g_new0 (Light, 1);
      const char *type = get_json_string (json_object_get_member (def, "type"));
      if (g_strcmp0 (type, "directional") == 0)
        light->type = LIGHT_DIRECTIONAL;
      else if (g_strcmp0 (type, "point") == 0)
        light->type = LIGHT_POINT;
      else if (g_strcmp0 (type, "spot") == 0)
        light->type = LIGHT_SPOT;
      else
        goto invalid_light;

      double intensity = get_number_member (def, "intensity", 1);
      if (!(intensity >= 0 && intensity <= G_MAXFLOAT))
        goto invalid_light;
      light->intensity = intensity;

      float rgb[] = { 1, 1, 1 };
      JsonNode *color = json_object_get_member (def, "color");
      if (color)
        {
          if (!JSON_NODE_HOLDS_ARRAY (color))
            goto invalid_light;
          JsonArray *array = json_node_get_array (color);
          if (json_array_get_length (array) != G_N_ELEMENTS (rgb))
            goto invalid_light;
          for (guint c = 0; c < G_N_ELEMENTS (rgb); c++)
            {
              double component = get_json_number (json_array_get_element (array, c));
              if (!(component >= 0 && component <= 1))
                goto invalid_light;
              rgb[c] = component;
            }
        }
      graphene_vec3_init (&light->color, rgb[0], rgb[1], rgb[2]);

      if (light->type != LIGHT_DIRECTIONAL && json_object_has_member (def, "range"))
        {
          double range = get_number_member (def, "range", 0);
          if (!(range > 0 && range <= G_MAXFLOAT) || (float) range == 0)
            goto invalid_light;
          light->range = range;
        }

      if (light->type == LIGHT_SPOT)
        {
          double inner = 0, outer = G_PI_4;
          JsonNode *spot = json_object_get_member (def, "spot");
          if (spot)
            {
              if (!JSON_NODE_HOLDS_OBJECT (spot))
                goto invalid_light;
              JsonObject *angles = json_node_get_object (spot);
              inner = get_number_member (angles, "innerConeAngle", inner);
              outer = get_number_member (angles, "outerConeAngle", outer);
            }
          if (!(inner >= 0 && inner < outer && outer <= G_PI_2) || (float) outer == 0)
            goto invalid_light;
          light->angle = outer;
          light->penumbra = 1 - inner / outer;
        }

      const char *name = get_json_string (json_object_get_member (def, "name"));
      if (name)
        light->name = ghtree_property_sanitize_name (name);
      light->instances = g_ptr_array_new_with_free_func (g_object_unref);
      g_ptr_array_add (priv->lights, g_steal_pointer (&light));
      continue;

    invalid_light:
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                   "Invalid glTF punctual light %u", i);
      return FALSE;
    }

  return TRUE;
}

static gboolean
add_node_light (GthreeLoader *loader, GthreeObject *node, JsonNode *definition, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  gint64 index = JSON_NODE_HOLDS_OBJECT (definition)
                     ? get_uint_member (json_node_get_object (definition), "light", -1)
                     : -1;
  if (index < 0 || index >= priv->lights->len)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Node refers to a non-existing punctual light");
      return FALSE;
    }

  Light *def = g_ptr_array_index (priv->lights, index);
  g_autoptr(GthreeLight) light = NULL;
  GthreeObject *target = NULL;
  switch (def->type)
    {
    case LIGHT_DIRECTIONAL:
      light = GTHREE_LIGHT (gthree_directional_light_new (&def->color, def->intensity));
      target = gthree_directional_light_get_target (GTHREE_DIRECTIONAL_LIGHT (light));
      break;
    case LIGHT_POINT:
      light = GTHREE_LIGHT (gthree_point_light_new (&def->color, def->intensity, def->range));
      break;
    case LIGHT_SPOT:
      light = GTHREE_LIGHT (gthree_spot_light_new (&def->color, def->intensity, def->range,
                                                   def->angle, def->penumbra));
      target = gthree_spot_light_get_target (GTHREE_SPOT_LIGHT (light));
      break;
    }

  if (target)
    {
      gthree_object_set_position_xyz (target, 0, 0, -1);
      gthree_object_add_child (GTHREE_OBJECT (light), target);
    }
  if (def->name)
    gthree_object_set_name (GTHREE_OBJECT (light), def->name);
  gthree_object_add_child (node, GTHREE_OBJECT (light));
  g_ptr_array_add (def->instances, g_steal_pointer (&light));
  return TRUE;
}

static gboolean
parse_skins (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *skins_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "skins"))
    return TRUE;

  skins_j = json_object_get_array_member (root, "skins");
  len = json_array_get_length (skins_j);
  JsonNode *nodes = json_object_get_member (root, "nodes");
  guint node_count = nodes ? json_array_get_length (json_node_get_array (nodes)) : 0;
  for (i = 0; i < len; i++)
    {
      JsonObject *skin_j = json_array_get_object_element (skins_j, i);
      g_autoptr(Skin) skin = g_new0 (Skin, 1);
      skin->inverse_bind_matrices = -1;
      skin->skeleton = -1;

      skin->joints = g_array_new (FALSE, TRUE, sizeof (int));
      if (json_object_has_member (skin_j, "joints"))
        {
          JsonArray *joints = json_object_get_array_member (skin_j, "joints");
          int joints_len = json_array_get_length (joints);

          for (int j = 0; j < joints_len; j++)
            {
              gint64 index = get_json_int (json_array_get_element (joints, j), -1);
              if (index < 0 || index >= node_count)
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Skin %d refers to a non-existing joint", i);
                  return FALSE;
                }
              int joint_index = index;
              NodeInfo *node_info = &priv->node_infos[joint_index];

              g_array_append_val (skin->joints, joint_index);

              node_info->is_bone = TRUE;
            }
        }

      if (json_object_has_member (skin_j, "inverseBindMatrices"))
        {
          gint64 index = get_uint_member (skin_j, "inverseBindMatrices", -1);
          if (index < 0 || index >= priv->accessors->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Skin %d refers to a non-existing inverse bind matrices accessor", i);
              return FALSE;
            }
          Accessor *accessor = g_ptr_array_index (priv->accessors, index);
          if (accessor->item_size != 16)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Skin %d has invalid inverse bind matrices", i);
              return FALSE;
            }
          skin->inverse_bind_matrices = index;
        }

      if (json_object_has_member (skin_j, "skeleton"))
        skin->skeleton = json_object_get_int_member (skin_j, "skeleton");

      g_ptr_array_add (priv->skins, g_steal_pointer (&skin));
    }

  return TRUE;
}

static float
rad_to_deg (float rad)
{
  return rad * 180.0 / G_PI;
}

static gboolean
add_node_children (GPtrArray *nodes, GthreeObject *parent, JsonNode *node, GError **error)
{
  if (!JSON_NODE_HOLDS_ARRAY (node))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Node references must be an array");
      return FALSE;
    }

  JsonArray *children = json_node_get_array (node);
  for (guint i = 0; i < json_array_get_length (children); i++)
    {
      gint64 index = get_json_int (json_array_get_element (children, i), -1);
      if (index < 0 || index >= nodes->len)
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "Invalid glTF node reference %" G_GINT64_FORMAT, index);
          return FALSE;
        }

      GthreeObject *child = g_ptr_array_index (nodes, index);
      for (GthreeObject *ancestor = parent; ancestor;
           ancestor = gthree_object_get_parent (ancestor))
        {
          if (ancestor == child)
            {
              g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Cycle in glTF node hierarchy");
              return FALSE;
            }
        }
      if (gthree_object_get_parent (child))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "glTF node %" G_GINT64_FORMAT " has more than one parent", index);
          return FALSE;
        }

      gthree_object_add_child (parent, child);
    }
  return TRUE;
}

static gboolean
parse_nodes (GthreeLoader *loader, JsonObject *root, GPtrArray *nodes, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  gboolean clone = nodes != priv->nodes;
  JsonArray *nodes_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "nodes"))
    return TRUE;

  nodes_j = json_object_get_array_member (root, "nodes");
  len = json_array_get_length (nodes_j);

  /* First create all all base nodes with the right type and local transform */
  for (i = 0; i < len; i++)
    {
      JsonObject *node_j = json_array_get_object_element (nodes_j, i);
      g_autoptr(GthreeObject) node = NULL;
      graphene_point3d_t scale = { 1.f, 1.f, 1.f }, translate = { 0, 0, 0 };
      graphene_quaternion_t rotate;

      if (priv->node_infos[i].is_bone)
        node = GTHREE_OBJECT (gthree_bone_new ());
      else
        node = GTHREE_OBJECT (gthree_group_new ());

      graphene_quaternion_init_identity (&rotate);

      if (json_object_has_member (node_j, "matrix"))
        {
          JsonArray *matrix_j = json_object_get_array_member (node_j, "matrix");
          graphene_matrix_t m;

          parse_matrix (matrix_j, &m);

          gthree_object_set_matrix_auto_update (node, FALSE);
          gthree_object_set_matrix (node, &m);
        }
      else
        {
          if (json_object_has_member (node_j, "translation"))
            {
              JsonArray *translation_j = json_object_get_array_member (node_j, "translation");
              parse_point3d (translation_j, &translate);
            }
          if (json_object_has_member (node_j, "scale"))
            {
              JsonArray *scale_j = json_object_get_array_member (node_j, "scale");
              parse_point3d (scale_j, &scale);
            }
          if (json_object_has_member (node_j, "rotation"))
            {
              JsonArray *rotation_j = json_object_get_array_member (node_j, "rotation");
              parse_quaternion (rotation_j, &rotate);
            }

          gthree_object_set_position_point3d (node, &translate);
          gthree_object_set_quaternion (node, &rotate);
          gthree_object_set_scale_point3d (node, &scale);
        }

      if (json_object_has_member (node_j, "name"))
        {
          g_autofree char *name =
              ghtree_property_sanitize_name (json_object_get_string_member (node_j, "name"));
          gthree_object_set_name (node, name);
        }

      if (clone)
        gthree_object_set_uuid (node, gthree_object_get_uuid (g_ptr_array_index (priv->nodes, i)));

      g_ptr_array_add (nodes, g_steal_pointer (&node));
    }

  /* Then apply the hierarchy */
  for (i = 0; i < len; i++)
    {
      JsonObject *node_j = json_array_get_object_element (nodes_j, i);
      GthreeObject *parent = g_ptr_array_index (nodes, i);

      JsonNode *children = json_object_get_member (node_j, "children");
      if (children && !add_node_children (nodes, parent, children, error))
        return FALSE;
    }

  /* Then create extra objects like meshes and cameras */
  for (i = 0; i < len; i++)
    {
      JsonObject *node_j = json_array_get_object_element (nodes_j, i);
      GthreeObject *node = g_ptr_array_index (nodes, i);

      if (json_object_has_member (node_j, "mesh"))
        {
          gint64 mesh_id = json_object_get_int_member (node_j, "mesh");
          if (mesh_id < 0 || mesh_id >= priv->meshes->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Node refers to non-existing mesh");
              return FALSE;
            }
          Mesh *mesh_info = g_ptr_array_index (priv->meshes, mesh_id);
          Skin *skin = NULL;
          GthreeObject *original_mesh = clone ? priv->node_infos[i].mesh_object : NULL;
          GthreeObject *toplevel = NULL;
          GthreeObject *parent = node;
          g_autoptr(GArray) node_weights = NULL;
          JsonNode *weights_j = json_object_get_member (node_j, "weights");
          if (weights_j)
            {
              node_weights = parse_morph_weights (weights_j, error);
              if (!node_weights)
                return FALSE;
            }
          GArray *weights = node_weights ? node_weights : mesh_info->weights;

          if (json_object_has_member (node_j, "skin"))
            {
              gint64 skin_id = json_object_get_int_member (node_j, "skin");
              if (skin_id < 0 || skin_id >= priv->skins->len)
                {
                  g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Node refers to non-existing skin");
                  return FALSE;
                }

              // This is used below for each primitive mesh
              skin = g_ptr_array_index (priv->skins, skin_id);
            }

          if (mesh_info->primitives->len > 1)
            {
              g_autoptr(GthreeGroup) group = gthree_group_new ();
              gthree_object_add_child (node, GTHREE_OBJECT (group));
              parent = toplevel = GTHREE_OBJECT (group);
              if (original_mesh)
                original_mesh = gthree_object_get_first_child (original_mesh);
            }

          for (guint j = 0; j < mesh_info->primitives->len; j++)
            {
              Primitive *primitive = g_ptr_array_index (mesh_info->primitives, j);
              GthreeMaterial *base_material = primitive->material;
              GthreeMaterial *material;
              MaterialCacheKey cache_key = { .orig_material = base_material };
              g_autoptr(GthreeMesh) mesh = NULL;

              cache_key.use_vertex_colors =
                  gthree_geometry_has_attribute (primitive->geometry, "color");

              if (primitive->mode == GTHREE_DRAW_MODE_POINTS)
                cache_key.primitive_material_type = GTHREE_TYPE_POINTS_MATERIAL;
              else if (primitive->mode >= GTHREE_DRAW_MODE_LINES)
                cache_key.primitive_material_type = GTHREE_TYPE_LINE_BASIC_MATERIAL;
              else
                {
                  cache_key.use_skinning = skin != NULL;
                  cache_key.use_vertex_tangents =
                      gthree_geometry_has_attribute (primitive->geometry, "tangent");
                  cache_key.use_morph_targets =
                      gthree_geometry_has_morph_attributes (primitive->geometry);
                  cache_key.use_morph_normals =
                      cache_key.use_morph_targets &&
                      gthree_geometry_get_morph_attributes (primitive->geometry, "normal") != NULL;
                }

              material = g_hash_table_lookup (priv->final_materials_hash, &cache_key);
              if (material == NULL)
                {
                  MaterialCacheKey *cache_key_copy = material_cache_key_clone (&cache_key);

                  material = cache_key.primitive_material_type
                                 ? create_primitive_material (base_material,
                                                              cache_key.primitive_material_type)
                                 : gthree_material_clone (base_material);
                  if (cache_key.use_vertex_colors)
                    gthree_material_set_vertex_colors (material, TRUE);
                  if (cache_key.use_skinning)
                    gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (material), TRUE);

                  if (cache_key.use_morph_targets)
                    gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), TRUE);
                  if (cache_key.use_morph_normals)
                    gthree_mesh_material_set_morph_normals (GTHREE_MESH_MATERIAL (material), TRUE);

                  g_hash_table_insert (priv->final_materials_hash, cache_key_copy, material);
                  g_ptr_array_add (priv->final_materials, material);
                  g_ptr_array_add (priv->final_material_sources, base_material);
                }

              if (skin != NULL)
                {
                  g_autoptr(GthreeSkeleton) skeleton = NULL;
                  g_autofree GthreeBone **bones = g_new0 (GthreeBone *, skin->joints->len);
                  g_autofree graphene_matrix_t *bone_inverses =
                      g_new0 (graphene_matrix_t, skin->joints->len);
                  int b;

                  for (b = 0; b < skin->joints->len; b++)
                    {
                      bones[b] = g_ptr_array_index (nodes, g_array_index (skin->joints, int, b));
                      graphene_matrix_init_identity (&bone_inverses[b]);
                    }

                  mesh = GTHREE_MESH (gthree_skinned_mesh_new (primitive->geometry, material));

                  if (skin->inverse_bind_matrices >= 0)
                    {
                      Accessor *accessor =
                          g_ptr_array_index (priv->accessors, skin->inverse_bind_matrices);

                      if (accessor->count != skin->joints->len)
                        g_warning ("Wrong inverse bind matrices size");
                      else
                        {
                          for (b = 0; b < skin->joints->len; b++)
                            gthree_attribute_array_get_matrix (
                                accessor->array, b, accessor->item_offset, &bone_inverses[b]);
                        }
                    }

                  // From three.js, see #15319
                  if (!clone)
                    gthree_skinned_mesh_normalize_skin_weights (GTHREE_SKINNED_MESH (mesh));

                  skeleton = gthree_skeleton_new (bones, skin->joints->len, bone_inverses);
                  gthree_skinned_mesh_bind (GTHREE_SKINNED_MESH (mesh), skeleton,
                                            gthree_object_get_world_matrix (GTHREE_OBJECT (mesh)));
                }
              else
                mesh = gthree_mesh_new (primitive->geometry, material);

              gthree_mesh_set_draw_mode (mesh, primitive->mode);

              if (weights)
                {
                  GArray *morph_targets = gthree_mesh_get_morph_targets (mesh);
                  if (!morph_targets || morph_targets->len != weights->len)
                    {
                      g_set_error_literal (error, GTHREE_LOADER_ERROR,
                                           GTHREE_LOADER_ERROR_INVALID_DATA,
                                           "glTF morph weights do not match the target count");
                      return FALSE;
                    }
                  memcpy (morph_targets->data, weights->data, weights->len * sizeof (float));
                }

              // Animation track paths can target unnamed meshes by UUID.
              if (original_mesh)
                {
                  gthree_object_set_uuid (GTHREE_OBJECT (mesh),
                                          gthree_object_get_uuid (original_mesh));
                  original_mesh = gthree_object_get_next_sibling (original_mesh);
                }

              gthree_object_add_child (parent, GTHREE_OBJECT (mesh));
              if (toplevel == NULL)
                toplevel = GTHREE_OBJECT (mesh);
            }

          if (!clone)
            priv->node_infos[i].mesh_object = toplevel;
          if (mesh_info->name && toplevel)
            gthree_object_set_name (GTHREE_OBJECT (toplevel), mesh_info->name);
        }

      if (json_object_has_member (node_j, "camera"))
        {
          gint64 camera_id = json_object_get_int_member (node_j, "camera");
          if (camera_id < 0 || camera_id >= priv->cameras->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Node refers to non-existing camera");
              return FALSE;
            }
          Camera *camera = g_ptr_array_index (priv->cameras, camera_id);
          g_autoptr(GthreeCamera) camera_node = NULL;

          if (camera->perspective)
            camera_node = (GthreeCamera *) gthree_perspective_camera_new (
                rad_to_deg (camera->yfov), camera->aspect_ratio, camera->znear, camera->zfar);
          else
            camera_node = (GthreeCamera *) gthree_orthographic_camera_new (
                -camera->xmag, camera->xmag, camera->ymag, -camera->ymag, camera->znear,
                camera->zfar);

          if (camera_node)
            {
              if (camera->name)
                gthree_object_set_name (GTHREE_OBJECT (camera_node), camera->name);

              gthree_object_add_child (node, GTHREE_OBJECT (camera_node));
              g_ptr_array_add (camera->instances, g_steal_pointer (&camera_node));
            }
        }

      g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, node_j);
      JsonNode *light =
          extensions ? json_object_get_member (extensions, "KHR_lights_punctual") : NULL;
      if (light && !add_node_light (loader, node, light, error))
        return FALSE;
    }

  return TRUE;
}

static gboolean
parse_scenes (GthreeLoader *loader, JsonObject *root, GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *scenes_j = NULL;
  guint len;
  int i;

  priv->scene = -1;
  JsonNode *default_scene = json_object_get_member (root, "scene");
  if (default_scene)
    {
      JsonNode *scenes = json_object_get_member (root, "scenes");
      gint64 index = get_json_int (default_scene, -1);
      if (index < 0 || !scenes || index >= json_array_get_length (json_node_get_array (scenes)))
        {
          g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                               "Default glTF scene refers to a non-existing scene");
          return FALSE;
        }
      priv->scene = index;
    }

  if (!json_object_has_member (root, "scenes"))
    return TRUE;

  scenes_j = json_object_get_array_member (root, "scenes");
  len = json_array_get_length (scenes_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *scene_j = json_array_get_object_element (scenes_j, i);
      g_autoptr(GthreeScene) scene = gthree_scene_new ();

      if (json_object_has_member (scene_j, "name"))
        {
          g_autofree char *name =
              ghtree_property_sanitize_name (json_object_get_string_member (scene_j, "name"));
          gthree_object_set_name (GTHREE_OBJECT (scene), name);
        }

      JsonNode *children = json_object_get_member (scene_j, "nodes");
      GPtrArray *nodes = priv->nodes;
      g_autoptr(GPtrArray) scene_nodes = NULL;
      if (children && JSON_NODE_HOLDS_ARRAY (children))
        {
          JsonArray *roots = json_node_get_array (children);
          for (guint j = 0; j < json_array_get_length (roots); j++)
            {
              gint64 index = get_json_int (json_array_get_element (roots, j), -1);
              if (index < 0 || index >= nodes->len)
                continue;

              GthreeObject *node = g_ptr_array_index (nodes, index);
              GthreeObject *parent = gthree_object_get_parent (node);
              if (parent && GTHREE_IS_SCENE (parent))
                {
                  // Recreate the whole hierarchy so meshes and skin joints use the same nodes.
                  scene_nodes = g_ptr_array_new_with_free_func (g_object_unref);
                  if (!parse_nodes (loader, root, scene_nodes, error))
                    return FALSE;
                  nodes = scene_nodes;
                  break;
                }
            }
        }

      if (children && !add_node_children (nodes, GTHREE_OBJECT (scene), children, error))
        return FALSE;

      g_ptr_array_add (priv->scenes, g_steal_pointer (&scene));
    }

  return TRUE;
}

static float
animation_output_scale (Accessor *accessor)
{
  GthreeAttributeType type = gthree_attribute_array_get_attribute_type (accessor->array);
  if (type == GTHREE_ATTRIBUTE_TYPE_FLOAT)
    return 1;
  if (!accessor->normalized)
    return 0;

  return normalized_component_scale (type);
}

static void
copy_animation_sample (Accessor *accessor, guint start, int count, float scale, float *dest)
{
  if (gthree_attribute_array_get_stride (accessor->array) == accessor->item_size)
    {
      if (gthree_attribute_array_get_attribute_type (accessor->array) ==
          GTHREE_ATTRIBUTE_TYPE_FLOAT)
        memcpy (
            dest,
            gthree_attribute_array_peek_float_at (accessor->array, start, accessor->item_offset),
            (gsize) count * accessor->item_size * sizeof (float));
      else
        gthree_attribute_array_get_elements_as_float (accessor->array, start, accessor->item_offset,
                                                      dest, count * accessor->item_size);
    }
  else
    {
      for (int i = 0; i < count; i++)
        gthree_attribute_array_get_elements_as_float (
            accessor->array, start + i, accessor->item_offset, dest + i * accessor->item_size,
            accessor->item_size);
    }

  if (scale != 1)
    for (int i = 0; i < count * accessor->item_size; i++)
      dest[i] = MAX (dest[i] * scale, -1.f);
}

typedef struct {
  GObject *object;
  const char *property;
  int offset;
  int size;
  float scale;
} AnimationPropertyTarget;

static char **
parse_animation_pointer (const char *pointer)
{
  if (!pointer || pointer[0] != '/')
    return NULL;

  g_auto (GStrv) parts = g_strsplit (pointer + 1, "/", -1);
  for (char **part = parts; *part; part++)
    {
      char *out = *part;
      for (const char *in = *part; *in; in++)
        {
          if (*in == '~')
            {
              in++;
              if (*in != '0' && *in != '1')
                return NULL;
              *out++ = *in == '0' ? '~' : '/';
            }
          else
            *out++ = *in;
        }
      *out = 0;
    }
  return g_steal_pointer (&parts);
}

static gint64
pointer_array_index (const char *text, guint count)
{
  guint64 index;
  if (!g_ascii_isdigit (text[0]) || (text[0] == '0' && text[1]) ||
      !g_ascii_string_to_unsigned (text, 10, 0, G_MAXUINT, &index, NULL) || index >= count)
    return -1;
  return index;
}

static JsonObject *
get_animation_object_member (JsonObject *object, const char *member)
{
  JsonNode *node = object ? json_object_get_member (object, member) : NULL;
  return node && JSON_NODE_HOLDS_OBJECT (node) ? json_node_get_object (node) : NULL;
}

static JsonObject *
get_animated_texture_info (GthreeLoader *loader,
                           JsonObject *root,
                           char **parts,
                           const char **property,
                           int *size)
{
  guint length = g_strv_length (parts);
  if (length < 6 || !g_str_equal (parts[0], "materials") ||
      !g_str_equal (parts[length - 3], "extensions") ||
      !g_str_equal (parts[length - 2], "KHR_texture_transform") ||
      !json_object_has_member (root, "materials"))
    return NULL;

  const char *component = parts[length - 1];
  if (g_str_equal (component, "rotation"))
    {
      *property = "rotation";
      *size = 1;
    }
  else if (g_str_equal (component, "offset") || g_str_equal (component, "scale"))
    {
      *property = g_str_equal (component, "scale") ? "repeat" : "offset";
      *size = 2;
    }
  else
    return NULL;

  JsonArray *materials = json_object_get_array_member (root, "materials");
  gint64 index = pointer_array_index (parts[1], json_array_get_length (materials));
  if (index < 0)
    return NULL;

  JsonObject *info = json_array_get_object_element (materials, index);
  for (guint i = 2; i < length - 3; i++)
    {
      info = get_animation_object_member (info, parts[i]);
      if (!info)
        return NULL;
    }

  g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, info);
  if (!get_animation_object_member (extensions, "KHR_texture_transform"))
    return NULL;
  return info;
}

static void
animated_texture_unref (gpointer texture)
{
  if (texture)
    g_object_unref (texture);
}

static void
mark_animated_textures (GthreeLoader *loader, JsonObject *root)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  if (!json_object_has_member (root, "animations"))
    return;

  JsonArray *animations = json_object_get_array_member (root, "animations");
  for (guint i = 0; i < json_array_get_length (animations); i++)
    {
      JsonObject *animation = json_array_get_object_element (animations, i);
      JsonNode *channels_node = json_object_get_member (animation, "channels");
      if (!channels_node || !JSON_NODE_HOLDS_ARRAY (channels_node))
        continue;

      JsonArray *channels = json_node_get_array (channels_node);
      for (guint j = 0; j < json_array_get_length (channels); j++)
        {
          JsonNode *channel = json_array_get_element (channels, j);
          JsonNode *target = JSON_NODE_HOLDS_OBJECT (channel)
                                 ? json_object_get_member (json_node_get_object (channel), "target")
                                 : NULL;
          if (!target || !JSON_NODE_HOLDS_OBJECT (target))
            continue;

          JsonObject *target_object = json_node_get_object (target);
          if (g_strcmp0 (get_json_string (json_object_get_member (target_object, "path")),
                         "pointer") != 0)
            continue;
          g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, target_object);
          JsonNode *extension =
              extensions ? json_object_get_member (extensions, "KHR_animation_pointer") : NULL;
          if (!extension || !JSON_NODE_HOLDS_OBJECT (extension))
            continue;

          const char *pointer = get_json_string (
              json_object_get_member (json_node_get_object (extension), "pointer"));
          g_auto (GStrv) parts = parse_animation_pointer (pointer);
          if (!parts)
            continue;

          const char *property;
          int size;
          JsonObject *info = get_animated_texture_info (loader, root, parts, &property, &size);
          if (info)
            {
              if (!priv->animated_textures)
                priv->animated_textures = g_hash_table_new_full (g_direct_hash, g_direct_equal,
                                                                 NULL, animated_texture_unref);
              g_hash_table_insert (priv->animated_textures, info, NULL);
            }
        }
    }
}

static void
add_animation_property (GArray *targets,
                        GObject *object,
                        const char *property,
                        int offset,
                        float scale)
{
  GParamSpec *spec = g_object_class_find_property (G_OBJECT_GET_CLASS (object), property);
  int size = gthree_property_binding_get_property_size (spec);
  if (size)
    {
      AnimationPropertyTarget target = { object, property, offset, size, scale };
      g_array_append_val (targets, target);
    }
}

static int
resolve_material_pointer (GthreeLoader *loader, JsonObject *root, char **parts, GArray *targets)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  if (priv->animated_textures)
    {
      const char *uv_property;
      int uv_size;
      JsonObject *info = get_animated_texture_info (loader, root, parts, &uv_property, &uv_size);
      GObject *texture = info ? g_hash_table_lookup (priv->animated_textures, info) : NULL;
      if (texture)
        {
          add_animation_property (targets, texture, uv_property, 0, 1);
          return uv_size;
        }
    }

  gint64 index = pointer_array_index (parts[1], priv->materials->len);
  if (index < 0)
    return 0;

  JsonArray *definitions = json_object_get_array_member (root, "materials");
  JsonObject *definition = json_array_get_object_element (definitions, index);
  const char *property = NULL;
  int item_size = 1;
  gboolean alpha = FALSE;
  guint length = g_strv_length (parts);
  if (length == 4 && g_str_equal (parts[2], "pbrMetallicRoughness") &&
      get_animation_object_member (definition, parts[2]))
    {
      if (g_str_equal (parts[3], "baseColorFactor"))
        {
          property = "color";
          item_size = 4;
          alpha = TRUE;
        }
      else if (g_str_equal (parts[3], "metallicFactor"))
        property = "metalness";
      else if (g_str_equal (parts[3], "roughnessFactor"))
        property = "roughness";
    }
  else if (length == 3 && g_str_equal (parts[2], "emissiveFactor"))
    {
      property = "emissive-color";
      item_size = 3;
    }
  else if (length == 3 && g_str_equal (parts[2], "alphaCutoff"))
    {
      const char *mode = get_json_string (json_object_get_member (definition, "alphaMode"));
      if (g_strcmp0 (mode, "MASK") != 0)
        return 1;
      property = "alpha-test";
    }
  else if (length == 4 && g_str_equal (parts[2], "occlusionTexture") &&
           g_str_equal (parts[3], "strength") && get_animation_object_member (definition, parts[2]))
    property = "ao-map-intensity";
  else if (length == 5 && g_str_equal (parts[2], "extensions"))
    {
      static const struct {
        const char *extension;
        const char *field;
        const char *property;
        int size;
      } mappings[] = {
        { "KHR_materials_anisotropy", "anisotropyRotation", "anisotropy-rotation", 1 },
        { "KHR_materials_anisotropy", "anisotropyStrength", "anisotropy", 1 },
        { "KHR_materials_clearcoat", "clearcoatFactor", "clearcoat", 1 },
        { "KHR_materials_clearcoat", "clearcoatRoughnessFactor", "clearcoat-roughness", 1 },
        { "KHR_materials_dispersion", "dispersion", "dispersion", 1 },
        { "KHR_materials_emissive_strength", "emissiveStrength", "emissive-intensity", 1 },
        { "KHR_materials_ior", "ior", "ior", 1 },
        { "KHR_materials_iridescence", "iridescenceFactor", "iridescence", 1 },
        { "KHR_materials_iridescence", "iridescenceIor", "iridescence-ior", 1 },
        { "KHR_materials_iridescence", "iridescenceThicknessMinimum", "iridescence-thickness-min",
          1 },
        { "KHR_materials_iridescence", "iridescenceThicknessMaximum", "iridescence-thickness-max",
          1 },
        { "KHR_materials_sheen", "sheenColorFactor", "sheen-color", 3 },
        { "KHR_materials_sheen", "sheenRoughnessFactor", "sheen-roughness", 1 },
        { "KHR_materials_specular", "specularColorFactor", "specular-color", 3 },
        { "KHR_materials_specular", "specularFactor", "specular-intensity", 1 },
        { "KHR_materials_transmission", "transmissionFactor", "transmission", 1 },
        { "KHR_materials_volume", "attenuationColor", "attenuation-color", 3 },
        { "KHR_materials_volume", "attenuationDistance", "attenuation-distance", 1 },
        { "KHR_materials_volume", "thicknessFactor", "thickness", 1 },
      };
      JsonObject *extensions = get_animation_object_member (definition, "extensions");
      if (!get_animation_object_member (extensions, parts[3]))
        return 0;
      if (priv->ignore_optional_extensions &&
          !g_strv_contains ((const char *const *) priv->extensions_required, parts[3]))
        return 0;

      for (guint i = 0; i < G_N_ELEMENTS (mappings); i++)
        if (g_str_equal (parts[3], mappings[i].extension) &&
            g_str_equal (parts[4], mappings[i].field))
          {
            property = mappings[i].property;
            item_size = mappings[i].size;
            break;
          }
    }

  if (!property)
    return 0;

  GthreeMaterial *source = g_ptr_array_index (priv->materials, index);
  if (!gthree_property_binding_get_property_size (
          g_object_class_find_property (G_OBJECT_GET_CLASS (source), property)))
    return 0;

  for (guint i = 0; i < priv->final_materials->len; i++)
    if (g_ptr_array_index (priv->final_material_sources, i) == source)
      {
        GObject *material = g_ptr_array_index (priv->final_materials, i);
        add_animation_property (targets, material, property, 0, 1);
        if (alpha)
          add_animation_property (targets, material, "opacity", 3, 1);
      }

  return item_size;
}

static int
resolve_camera_pointer (GthreeLoaderPrivate *priv, char **parts, GArray *targets)
{
  gint64 index = pointer_array_index (parts[1], priv->cameras->len);
  if (index < 0)
    return 0;

  Camera *camera = g_ptr_array_index (priv->cameras, index);
  if (!g_str_equal (parts[2], camera->perspective ? "perspective" : "orthographic"))
    return 0;

  const char *property;
  const char *opposite = NULL;
  float scale = 1;
  if (g_str_equal (parts[3], "znear"))
    property = "near";
  else if (g_str_equal (parts[3], "zfar"))
    property = "far";
  else if (camera->perspective && g_str_equal (parts[3], "yfov"))
    {
      property = "fov";
      scale = rad_to_deg (1);
    }
  else if (camera->perspective && g_str_equal (parts[3], "aspectRatio"))
    property = "aspect";
  else if (!camera->perspective && g_str_equal (parts[3], "xmag"))
    {
      property = "right";
      opposite = "left";
    }
  else if (!camera->perspective && g_str_equal (parts[3], "ymag"))
    {
      property = "bottom";
      opposite = "top";
    }
  else
    return 0;

  for (guint i = 0; i < camera->instances->len; i++)
    {
      GObject *instance = g_ptr_array_index (camera->instances, i);
      add_animation_property (targets, instance, property, 0, scale);
      if (opposite)
        add_animation_property (targets, instance, opposite, 0, -scale);
    }
  return 1;
}

static int
resolve_light_pointer (GthreeLoaderPrivate *priv, char **parts, GArray *targets)
{
  gint64 index = pointer_array_index (parts[3], priv->lights->len);
  if (index < 0)
    return 0;

  Light *light = g_ptr_array_index (priv->lights, index);
  const char *property;
  int size = 1;
  if (g_str_equal (parts[4], "color"))
    {
      property = "color";
      size = 3;
    }
  else if (g_str_equal (parts[4], "intensity"))
    property = "intensity";
  else if (g_str_equal (parts[4], "range") && light->type != LIGHT_DIRECTIONAL)
    property = "distance";
  else
    return 0;

  for (guint i = 0; i < light->instances->len; i++)
    add_animation_property (targets, g_ptr_array_index (light->instances, i), property, 0, 1);
  return size;
}

static void
copy_animation_track_sample (Accessor *accessor,
                             guint start,
                             int count,
                             float scale,
                             int offset,
                             int width,
                             float property_scale,
                             float *dest)
{
  if (offset == 0 && width == accessor->item_size * count)
    copy_animation_sample (accessor, start, count, scale, dest);
  else
    {
      float item[4];
      copy_animation_sample (accessor, start, 1, scale, item);
      memcpy (dest, item + offset, width * sizeof (float));
    }

  if (property_scale != 1)
    for (int i = 0; i < width; i++)
      dest[i] *= property_scale;
}

static gboolean
parse_animations (GthreeLoader *loader,
                  JsonObject *root,
                  const GthreeLoaderOptions *options,
                  GError **error)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  JsonArray *animations_j = NULL;
  guint len;
  int i;

  if (!json_object_has_member (root, "animations"))
    return TRUE;

  g_autoptr(GthreeLoaderOptions) resolver_options = options && options->animation_pointer_resolver
                                                        ? gthree_loader_options_copy (options)
                                                        : NULL;
  AnimationPointerResolver *resolver =
      resolver_options ? resolver_options->animation_pointer_resolver : NULL;

  animations_j = json_object_get_array_member (root, "animations");
  len = json_array_get_length (animations_j);
  for (i = 0; i < len; i++)
    {
      JsonObject *animation_j = json_array_get_object_element (animations_j, i);
      JsonArray *samplers_j = json_object_get_array_member (animation_j, "samplers");
      JsonArray *channels_j = json_object_get_array_member (animation_j, "channels");
      g_autoptr(GthreeAnimationClip) clip = NULL;
      g_autofree char *name = NULL;
      int j;

      if (json_object_has_member (animation_j, "name"))
        name = g_strdup (json_object_get_string_member (animation_j, "name"));
      else
        name = g_strdup_printf ("animation_%d", i);

      clip = gthree_animation_clip_new (name, 0);

      for (j = 0; j < json_array_get_length (channels_j); j++)
        {
          JsonObject *channel_j = json_array_get_object_element (channels_j, j);
          JsonObject *target_j = json_object_get_object_member (channel_j, "target");
          gint64 sampler_index = get_uint_member (channel_j, "sampler", -1);
          JsonObject *sampler_j;
          gint64 target_node_index = -1;
          int pointer_item_size = 0;
          gint64 weight_index = -1;
          g_autofree char *weight_path = NULL;
          const char *target_path = NULL;
          const char *pointer = NULL;
          g_autofree char *custom_track_name = NULL;
          GthreeObject *target_node = NULL;
          const char *gthree_target_path = NULL;
          const char *target_name = NULL;
          GthreeInterpolationMode interpolation_mode = GTHREE_INTERPOLATION_MODE_LINEAR;
          gboolean cubic_spline = FALSE;
          GthreeValueType value_type = GTHREE_VALUE_TYPE_NUMBER;
          gint64 input_id, output_id;
          Accessor *input_accessor, *output_accessor;
          int k;
          g_autoptr(GPtrArray) target_names = g_ptr_array_new ();
          g_autoptr(GArray) properties = NULL;

          if (sampler_index < 0 || sampler_index >= json_array_get_length (samplers_j) || !target_j)
            {
              g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Animation channel has an invalid sampler or target");
              return FALSE;
            }
          sampler_j = json_array_get_object_element (samplers_j, sampler_index);

          target_path = get_json_string (json_object_get_member (target_j, "path"));
          if (!target_path)
            {
              g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Animation target has an invalid path");
              return FALSE;
            }
          if (strcmp (target_path, "pointer") == 0)
            {
              g_autoptr(JsonObject) extensions = get_enabled_extensions (loader, target_j);
              JsonNode *extension =
                  extensions ? json_object_get_member (extensions, "KHR_animation_pointer") : NULL;
              gboolean required = g_strv_contains ((const char *const *) priv->extensions_required,
                                                   "KHR_animation_pointer");
              if (!extension && priv->ignore_optional_extensions && !required)
                continue;

              pointer = extension && JSON_NODE_HOLDS_OBJECT (extension)
                            ? get_json_string (json_object_get_member (
                                  json_node_get_object (extension), "pointer"))
                            : NULL;
              g_auto (GStrv) parts = parse_animation_pointer (pointer);
              if (!parts || json_object_has_member (target_j, "node"))
                {
                  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                       "Invalid KHR_animation_pointer target");
                  return FALSE;
                }

              guint n_parts = g_strv_length (parts);
              if ((n_parts == 3 || (n_parts == 4 && g_str_equal (parts[2], "weights"))) &&
                  g_str_equal (parts[0], "nodes") &&
                  (g_str_equal (parts[2], "translation") || g_str_equal (parts[2], "rotation") ||
                   g_str_equal (parts[2], "scale") || g_str_equal (parts[2], "weights")))
                {
                  target_node_index = pointer_array_index (parts[1], priv->nodes->len);
                  if (target_node_index < 0)
                    {
                      g_set_error_literal (error, GTHREE_LOADER_ERROR,
                                           GTHREE_LOADER_ERROR_INVALID_DATA,
                                           "Animation pointer refers to a non-existing node");
                      return FALSE;
                    }
                  if (n_parts == 4)
                    {
                      weight_index = pointer_array_index (parts[3], G_MAXINT);
                      if (weight_index < 0)
                        {
                          g_set_error_literal (error, GTHREE_LOADER_ERROR,
                                               GTHREE_LOADER_ERROR_INVALID_DATA,
                                               "Invalid morph weight index in animation pointer");
                          return FALSE;
                        }
                    }
                  target_path = g_intern_string (parts[2]);
                }
              else
                {
                  properties = g_array_new (FALSE, FALSE, sizeof (AnimationPropertyTarget));
                  if (n_parts >= 3 && g_str_equal (parts[0], "materials"))
                    pointer_item_size = resolve_material_pointer (loader, root, parts, properties);
                  else if (n_parts == 4 && g_str_equal (parts[0], "cameras"))
                    pointer_item_size = resolve_camera_pointer (priv, parts, properties);
                  else if (n_parts == 5 && g_str_equal (parts[0], "extensions") &&
                           g_str_equal (parts[1], "KHR_lights_punctual") &&
                           g_str_equal (parts[2], "lights"))
                    pointer_item_size = resolve_light_pointer (priv, parts, properties);
                }

              if (target_node_index < 0 && !pointer_item_size && resolver)
                custom_track_name = resolver->resolve (pointer, resolver->user_data);
              if (custom_track_name && !*custom_track_name)
                g_clear_pointer (&custom_track_name, g_free);
              if (target_node_index < 0 && !pointer_item_size && !custom_track_name)
                {
                  if (required)
                    {
                      g_set_error (error, GTHREE_LOADER_ERROR,
                                   GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE,
                                   "Unsupported KHR_animation_pointer target %s", pointer);
                      return FALSE;
                    }
                  g_warning ("Unsupported KHR_animation_pointer target %s", pointer);
                  continue;
                }
            }
          if (strcmp (target_path, "scale") == 0)
            {
              gthree_target_path = "scale";
              value_type = GTHREE_VALUE_TYPE_VECTOR;
            }
          else if (strcmp (target_path, "translation") == 0)
            {
              gthree_target_path = "position";
              value_type = GTHREE_VALUE_TYPE_VECTOR;
            }
          else if (strcmp (target_path, "rotation") == 0)
            {
              gthree_target_path = "quaternion";
              value_type = GTHREE_VALUE_TYPE_QUATERNION;
            }
          else if (strcmp (target_path, "weights") == 0)
            {
              gthree_target_path = "morphTargetInfluences";
              value_type = GTHREE_VALUE_TYPE_NUMBER;
            }
          else if (!pointer_item_size && !custom_track_name)
            {
              g_warning ("Unsupported animation target path %s", target_path);
              continue;
            }

          if (!pointer_item_size && !custom_track_name)
            {
              if (target_node_index < 0)
                target_node_index = get_uint_member (target_j, "node", -1);
              if (target_node_index < 0 || target_node_index >= priv->nodes->len)
                {
                  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                       "Animation target refers to non-existing node");
                  return FALSE;
                }
              target_node = g_ptr_array_index (priv->nodes, target_node_index);
            }

          input_id = get_uint_member (sampler_j, "input", -1);
          if (input_id < 0 || input_id >= priv->accessors->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Animation sampler input refers to non-existing accessor");
              return FALSE;
            }
          input_accessor = g_ptr_array_index (priv->accessors, input_id);

          output_id = get_uint_member (sampler_j, "output", -1);
          if (output_id < 0 || output_id >= priv->accessors->len)
            {
              g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "Animation sampler output refers to non-existing accessor");
              return FALSE;
            }
          output_accessor = g_ptr_array_index (priv->accessors, output_id);
          if (custom_track_name)
            {
              if (output_accessor->item_size < 1 || output_accessor->item_size > 4)
                {
                  g_set_error_literal (
                      error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                      "Custom animation pointers require scalar or vector samples");
                  return FALSE;
                }
              pointer_item_size = output_accessor->item_size;
            }

          if (json_object_has_member (sampler_j, "interpolation"))
            {
              const char *s = get_json_string (json_object_get_member (sampler_j, "interpolation"));
              if (g_strcmp0 (s, "LINEAR") == 0)
                interpolation_mode = GTHREE_INTERPOLATION_MODE_LINEAR;
              else if (g_strcmp0 (s, "STEP") == 0)
                interpolation_mode = GTHREE_INTERPOLATION_MODE_DISCRETE;
              else if (g_strcmp0 (s, "CUBICSPLINE") == 0)
                cubic_spline = TRUE;
              else
                g_warning ("Unknown interpolation mode %s", s ? s : "(missing)");
            }

          int frame_count = input_accessor->count;
          gint64 sample_count = (gint64) frame_count * (cubic_spline ? 3 : 1);
          int items_per_sample = sample_count ? output_accessor->count / sample_count : 0;
          int item_size = pointer_item_size                            ? pointer_item_size
                          : value_type == GTHREE_VALUE_TYPE_VECTOR     ? 3
                          : value_type == GTHREE_VALUE_TYPE_QUATERNION ? 4
                                                                       : 1;
          float output_scale = animation_output_scale (output_accessor);
          if (input_accessor->item_size != 1 ||
              gthree_attribute_array_get_attribute_type (input_accessor->array) !=
                  GTHREE_ATTRIBUTE_TYPE_FLOAT ||
              (cubic_spline && frame_count < 2) || !items_per_sample ||
              output_accessor->count % sample_count != 0 ||
              output_accessor->item_size != item_size ||
              ((pointer_item_size || value_type != GTHREE_VALUE_TYPE_NUMBER) &&
               items_per_sample != 1) ||
              output_scale == 0 ||
              ((pointer_item_size || value_type == GTHREE_VALUE_TYPE_VECTOR) &&
               output_scale != 1) ||
              output_accessor->count > G_MAXINT / (item_size * (int) sizeof (float)))
            {
              g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                   "Invalid glTF animation sampler accessor type or size");
              return FALSE;
            }

          g_autoptr(GthreeAttributeArray) times =
                        gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, frame_count, 1);
          float *time_data = gthree_attribute_array_peek_float (times);
          copy_animation_sample (input_accessor, 0, frame_count, 1, time_data);
          int key_count = frame_count;
          for (int frame = 0; frame < frame_count; frame++)
            {
              float time = time_data[frame];
              gboolean duplicate = frame > 0 && time == time_data[frame - 1];
              if (!isfinite (time) || time < 0 || (frame > 0 && time < time_data[frame - 1]) ||
                  (cubic_spline && duplicate))
                {
                  g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                                       "Invalid glTF animation input times");
                  return FALSE;
                }
              if (duplicate)
                key_count--;
            }

          if (target_node)
            {
              target_name = pointer ? NULL : gthree_object_get_name (target_node);
              if (!target_name)
                target_name = gthree_object_get_uuid (target_node);
            }

          if (target_node && strcmp (target_path, "weights") == 0)
            {
              if (weight_index >= 0)
                {
                  weight_path = g_strdup_printf ("%s[%" G_GINT64_FORMAT "]", gthree_target_path,
                                                 weight_index);
                  gthree_target_path = weight_path;
                }
              GthreeObject *mesh_object = priv->node_infos[target_node_index].mesh_object;
              g_autoptr(GList) meshes =
                            mesh_object ? gthree_object_find_by_type (mesh_object, GTHREE_TYPE_MESH)
                                        : NULL;
              for (GList *l = meshes; l != NULL; l = l->next)
                {
                  GthreeMesh *mesh = l->data;
                  if (gthree_mesh_has_morph_targets (mesh))
                    {
                      guint n_weights = gthree_mesh_get_morph_targets (mesh)->len;
                      if (weight_index >= 0 ? weight_index >= n_weights || items_per_sample != 1
                                            : n_weights != items_per_sample)
                        {
                          g_set_error_literal (
                              error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                              "glTF animation output does not match the morph target count");
                          return FALSE;
                        }
                      const char *n =
                          pointer ? NULL : gthree_object_get_name (GTHREE_OBJECT (mesh));
                      if (n == NULL)
                        n = gthree_object_get_uuid (GTHREE_OBJECT (mesh));
                      g_ptr_array_add (target_names, (char *) n);
                    }
                }
            }
          else if (target_node)
            g_ptr_array_add (target_names, (char *) target_name);

          guint target_count =
              custom_track_name ? 1 : (properties ? properties->len : target_names->len);
          for (k = 0; k < target_count; k++)
            {
              AnimationPropertyTarget *property =
                  properties && !custom_track_name
                      ? &g_array_index (properties, AnimationPropertyTarget, k)
                      : NULL;
              g_autofree char *track_name =
                  custom_track_name ? g_strdup (custom_track_name)
                  : property
                      ? g_strdup_printf ("%s.%u.%s", pointer, k, property->property)
                      : g_strdup_printf ("%s.%s", (char *) g_ptr_array_index (target_names, k),
                                         gthree_target_path);
              g_autoptr(GthreeKeyframeTrack) track = NULL;
              int value_size = property ? property->size : item_size * items_per_sample;
              int offset = property ? property->offset : 0;
              float property_scale = property ? property->scale : 1;
              GthreeValueType track_type =
                  pointer_item_size
                      ? (value_size == 1 ? GTHREE_VALUE_TYPE_NUMBER : GTHREE_VALUE_TYPE_VECTOR)
                      : value_type;
              g_autoptr(GthreeAttributeArray) input_array =
                            gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, key_count, 1);
              float *input_data = gthree_attribute_array_peek_float (input_array);
              g_autoptr(GthreeAttributeArray) output_array = gthree_attribute_array_new (
                  GTHREE_ATTRIBUTE_TYPE_FLOAT, key_count, value_size);
              g_autoptr(GthreeAttributeArray) tangents = NULL;
              if (cubic_spline)
                tangents = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, key_count,
                                                       2 * value_size);

              if (!cubic_spline && key_count == frame_count && offset == 0 &&
                  value_size == item_size * items_per_sample && property_scale == 1)
                {
                  memcpy (input_data, time_data, (gsize) frame_count * sizeof (float));
                  copy_animation_sample (output_accessor, 0, output_accessor->count, output_scale,
                                         gthree_attribute_array_peek_float (output_array));
                }
              else
                for (int frame = 0, key = 0; frame < frame_count; frame++)
                  {
                    // Keep the last sample for legacy exporters that repeat timestamps.
                    if (frame + 1 < frame_count && time_data[frame] == time_data[frame + 1])
                      continue;

                    input_data[key] = time_data[frame];
                    int start = frame * items_per_sample * (cubic_spline ? 3 : 1);
                    if (cubic_spline)
                      {
                        copy_animation_track_sample (
                            output_accessor, start, items_per_sample, output_scale, offset,
                            value_size, property_scale,
                            gthree_attribute_array_peek_float_at (tangents, key, 0));
                        start += items_per_sample;
                        copy_animation_track_sample (
                            output_accessor, start + items_per_sample, items_per_sample,
                            output_scale, offset, value_size, property_scale,
                            gthree_attribute_array_peek_float_at (tangents, key, value_size));
                      }
                    copy_animation_track_sample (
                        output_accessor, start, items_per_sample, output_scale, offset, value_size,
                        property_scale,
                        gthree_attribute_array_peek_float_at (output_array, key, 0));
                    key++;
                  }

              switch (track_type)
                {
                default:
                case GTHREE_VALUE_TYPE_VECTOR:
                  track = gthree_vector_keyframe_track_new (track_name, input_array, output_array);
                  break;
                case GTHREE_VALUE_TYPE_QUATERNION:
                  track =
                      gthree_quaternion_keyframe_track_new (track_name, input_array, output_array);
                  break;
                case GTHREE_VALUE_TYPE_NUMBER:
                  track = gthree_number_keyframe_track_new (track_name, input_array, output_array);
                  break;
                }

              if (property)
                _gthree_keyframe_track_set_property_target (track, property->object,
                                                            property->property);
              if (custom_track_name)
                _gthree_keyframe_track_require_named_binding (track);
              gthree_keyframe_track_set_interpolation (track, interpolation_mode);
              if (tangents)
                gthree_keyframe_track_set_cubic_spline (track, tangents);

              gthree_animation_clip_add_track (clip, track);
            }
        }

      gthree_animation_clip_reset_duration (clip);

      g_ptr_array_add (priv->animations, g_steal_pointer (&clip));
    }

  return TRUE;
}

static gboolean
validate_root_arrays (JsonObject *root, GError **error)
{
  const char *arrays[] = { "buffers",  "bufferViews", "accessors", "samplers", "images",
                           "textures", "materials",   "meshes",    "cameras",  "skins",
                           "nodes",    "scenes",      "animations" };
  for (guint i = 0; i < G_N_ELEMENTS (arrays); i++)
    {
      JsonNode *node = json_object_get_member (root, arrays[i]);
      if (node && !validate_object_array (node))
        {
          g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                       "glTF %s must be an array of objects", arrays[i]);
          return FALSE;
        }
    }
  return TRUE;
}

/**
 * gthree_loader_parse_gltf:
 * @data: the glTF JSON or binary GLB contents
 * @base_path: (nullable): the directory for resolving relative buffer and image URIs
 * @options: (nullable): loader options, or `NULL` for defaults
 * @error: return location for a #GError
 *
 * Loads a glTF 2.0 asset synchronously. Supply the containing directory if the asset refers
 * to files using relative paths. Embedded resources can be loaded without a directory.
 *
 * Use gthree_loader_get_default_scene_index() to find the declared default scene. Choose a
 * scene explicitly if the asset declares no default. An unknown required extension causes
 * %GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION.
 *
 * Returns: (transfer full) (nullable): the loaded glTF asset, or `NULL` on error
 */
GthreeLoader *
gthree_loader_parse_gltf (GBytes *data,
                          GFile *base_path,
                          const GthreeLoaderOptions *options,
                          GError **error)
{
  g_return_val_if_fail (data != NULL, NULL);

  g_autoptr(JsonParser) parser = json_parser_new ();
  g_autoptr(GthreeLoader) loader = NULL;
  g_autoptr(GBytes) json = NULL;
  g_autoptr(GBytes) bin = NULL;
  gsize size;
  const guint8 *bytes = g_bytes_get_data (data, &size);

  if (size >= 4 && memcmp (bytes, "glTF", 4) == 0)
    {
      if (!get_glb_chunks (data, &json, &bin, error))
        return NULL;
    }
  else
    json = g_bytes_ref (data);

  gsize json_length;
  const char *json_data = g_bytes_get_data (json, &json_length);
  if (json_length == 0 || json_length > G_MAXSSIZE)
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_JSON,
                           "Invalid glTF JSON length");
      return NULL;
    }

  g_autoptr(GError) cause = NULL;
  if (!json_parser_load_from_data (parser, json_data, json_length, &cause))
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_JSON,
                   "Could not parse glTF JSON: %s", cause->message);
      return NULL;
    }
  JsonNode *root_node = json_parser_get_root (parser);
  if (!root_node || !JSON_NODE_HOLDS_OBJECT (root_node))
    {
      g_set_error_literal (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_INVALID_DATA,
                           "The glTF root must be an object");
      return NULL;
    }
  JsonObject *root = json_node_get_object (root_node);
  loader = g_object_new (gthree_loader_get_type (), NULL);
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  priv->ignore_optional_extensions = options && options->ignore_optional_extensions;

  if (!parse_asset (loader, root, error) || !validate_root_arrays (root, error))
    return NULL;

  init_node_info (loader, root);

  if (!parse_buffers (loader, root, bin, base_path, error))
    return NULL;

  if (!parse_buffer_views (loader, root, error))
    return NULL;

  if (!parse_accessors (loader, root, error))
    return NULL;

  if (!parse_samplers (loader, root, error))
    return NULL;

  if (!parse_textures (loader, root, base_path, error))
    return NULL;

  mark_animated_textures (loader, root);

  if (!parse_materials (loader, root, error))
    return NULL;

  if (!parse_meshes (loader, root, error))
    return NULL;

  if (!parse_cameras (loader, root, error))
    return NULL;

  if (!parse_lights (loader, root, error))
    return NULL;

  if (!parse_skins (loader, root, error))
    return NULL;

  if (!parse_nodes (loader, root, priv->nodes, error))
    return NULL;

  if (!parse_scenes (loader, root, error))
    return NULL;

  if (!parse_animations (loader, root, options, error))
    return NULL;

  g_clear_pointer (&priv->animated_textures, g_hash_table_unref);

  return g_steal_pointer (&loader);
}

/**
 * gthree_loader_get_asset_version:
 * @loader: a loaded glTF asset
 *
 * Returns: (transfer none): the declared glTF version
 */
const char *
gthree_loader_get_asset_version (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return priv->asset_version;
}

/**
 * gthree_loader_get_asset_generator:
 * @loader: a loaded glTF asset
 *
 * Returns: (transfer none) (nullable): the generator name, if declared
 */
const char *
gthree_loader_get_asset_generator (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return priv->asset_generator;
}

/**
 * gthree_loader_get_asset_copyright:
 * @loader: a loaded glTF asset
 *
 * Returns: (transfer none) (nullable): copyright information, if declared
 */
const char *
gthree_loader_get_asset_copyright (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return priv->asset_copyright;
}

/**
 * gthree_loader_get_extensions_used:
 * @loader: a loaded glTF asset
 *
 * Returns: (array zero-terminated=1) (transfer none): the declared
 *   `extensionsUsed` list, including any extensions the loader ignored
 */
const char *const *
gthree_loader_get_extensions_used (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return (const char *const *) priv->extensions_used;
}

/**
 * gthree_loader_get_extensions_required:
 * @loader: a loaded glTF asset
 *
 * Returns: (array zero-terminated=1) (transfer none): the declared
 *   `extensionsRequired` list
 */
const char *const *
gthree_loader_get_extensions_required (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return (const char *const *) priv->extensions_required;
}

/**
 * gthree_loader_get_default_scene_index:
 * @loader: a loaded glTF asset
 *
 * Returns: the declared default scene index, or -1 if unspecified
 */
int
gthree_loader_get_default_scene_index (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  return priv->scene;
}

/**
 * gthree_loader_get_n_scenes:
 * @loader: a loaded glTF asset
 *
 * Returns: the number of scenes in the asset
 */
int
gthree_loader_get_n_scenes (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  return priv->scenes->len;
}

/**
 * gthree_loader_get_scene:
 * @loader: a loaded glTF asset
 * @index: a zero-based index less than gthree_loader_get_n_scenes()
 *
 * Gets one loaded scene. Use gthree_loader_get_default_scene_index() to find the scene
 * selected by the asset, if any.
 *
 * Returns: (transfer none): the scene at @index
 */
GthreeScene *
gthree_loader_get_scene (GthreeLoader *loader, int index)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  GthreeScene *scene = g_ptr_array_index (priv->scenes, index);

  return scene;
}

/**
 * gthree_loader_get_n_materials:
 * @loader: a loaded glTF asset
 *
 * Returns: the number of materials exposed by the loader
 */
int
gthree_loader_get_n_materials (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  return priv->final_materials->len;
}

/**
 * gthree_loader_get_material:
 * @loader: a loaded glTF asset
 * @index: a zero-based index less than gthree_loader_get_n_materials()
 *
 * Gets one of the resulting materials. This index refers to the loader's result list, which
 * can include material variants prepared for particular meshes.
 *
 * Returns: (transfer none): the material at @index
 */
GthreeMaterial *
gthree_loader_get_material (GthreeLoader *loader, int index)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);
  GthreeMaterial *material = g_ptr_array_index (priv->final_materials, index);

  return material;
}

/**
 * gthree_loader_get_n_animations:
 * @loader: a loaded glTF asset
 *
 * Returns: the number of loaded animation clips
 */
int
gthree_loader_get_n_animations (GthreeLoader *loader)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  return priv->animations->len;
}

/**
 * gthree_loader_get_animation:
 * @loader: a loaded glTF asset
 * @index: a zero-based index less than gthree_loader_get_n_animations()
 *
 * Gets one animation clip. Play it by creating an action on a mixer rooted at the
 * appropriate scene or model hierarchy.
 *
 * Returns: (transfer none): the clip at @index
 */
GthreeAnimationClip *
gthree_loader_get_animation (GthreeLoader *loader, int index)
{
  GthreeLoaderPrivate *priv = gthree_loader_get_instance_private (loader);

  return g_ptr_array_index (priv->animations, index);
}

/**
 * gthree_load_geometry_from_json:
 * @data: a NUL-terminated JSON string
 * @error: return location for an error
 *
 * Loads a standalone three.js BufferGeometry JSON object. Use gthree_loader_parse_gltf() for
 * a full model with scenes and materials.
 *
 * Returns: (transfer full) (nullable): the geometry, or `NULL` if parsing fails
 */
GthreeGeometry *
gthree_load_geometry_from_json (const char *data, GError **error)
{
  g_autoptr(JsonParser) parser = json_parser_new ();
  JsonNode *root;
  JsonObject *root_obj, *metadata;

  if (!json_parser_load_from_data (parser, data, -1, error))
    return NULL;

  root = json_parser_get_root (parser);
  if (!JSON_NODE_HOLDS_OBJECT (root))
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL, "no root object");
      return NULL;
    }

  root_obj = json_node_get_object (root);

  if (!json_object_has_member (root_obj, "metadata"))
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                   "not a thee.js json file (no metadata)");
      return NULL;
    }
  metadata = json_object_get_object_member (root_obj, "metadata");
  if (!json_object_has_member (metadata, "type") ||
      g_strcmp0 (json_object_get_string_member (metadata, "type"), "BufferGeometry"))
    {
      g_set_error (error, GTHREE_LOADER_ERROR, GTHREE_LOADER_ERROR_FAIL,
                   "not a BufferGeometry file");
      return NULL;
    }

  return gthree_geometry_parse_json (root_obj, error);
}
