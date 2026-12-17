#include <math.h>
#include <graphene-gobject.h>
#include <epoxy/gl.h>
#include <epoxy/egl.h>

#ifndef DRM_FORMAT_MOD_INVALID
#define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
#endif

#include "gthreetexture.h"
#include "gthreeprivate.h"
#include "gthreeenums.h"
#include "gthreetypebuiltins.h"

/**
 * GthreeTexture:
 *
 * A texture supplies pixel data and settings for interpreting or sampling it. A material can
 * use a texture as color or as data such as normals or roughness. Set the encoding to match
 * the data, and select the UV attribute with gthree_texture_set_channel() for maps that use
 * geometry UVs.
 */

enum {
  LAST_SIGNAL
};

/*static guint texture_signals[LAST_SIGNAL] = { 0, };*/

enum {
  PROP_0,
  PROP_WIDTH,
  PROP_HEIGHT,
  PROP_MEMORY_FORMAT,
  PROP_OFFSET,
  PROP_REPEAT,
  PROP_ROTATION,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

static void gthree_texture_real_load (GthreeTexture *texture, GthreeRenderer *renderer, int slot);
static void gthree_texture_real_unrealize (GthreeResource *resource, GthreeRenderer *renderer);

typedef struct {
  const guchar *data;
  GDestroyNotify data_destroy;
  gpointer data_destroy_data;
  int width;
  int height;
  gsize stride;
  GthreeMemoryFormat memory_format;

  char *name;
  char *uuid;
  int mip_levels;
  gboolean is_pmrem;
  gboolean depth_compare;
  GthreeMapping mapping;
  GthreeWrapping wrap_s;
  GthreeWrapping wrap_t;
  GthreeEncodingFormat encoding;

  GthreeFilter mag_filter;
  GthreeFilter min_filter;

  int anisotropy;

  graphene_vec2_t offset;
  graphene_vec2_t repeat;
  float rotation;

  gboolean generate_mipmaps;
  gboolean mipmaps_auto_update;
  gboolean premultiply_alpha;
  GthreeTextureDataFlags flags;

  guint max_mip_level;

  guint64 source_version;
  guint64 sampler_version;
  guint64 shader_version;

  int channel;
} GthreeTexturePrivate;

typedef struct {
  GthreeResourceRealizeData parent;
  guint gl_texture;
  guint64 uploaded_version;
  guint64 sampler_version;
  guint64 image_version;
  gboolean pmrem_ready;
  gboolean pmrem_update_in_progress;
} GthreeTextureRealizeData;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeTexture, gthree_texture, GTHREE_TYPE_RESOURCE)

int
gthree_memory_format_bytes_per_pixel (GthreeMemoryFormat format)
{
  switch (format)
    {
    case GTHREE_MEMORY_FORMAT_R8:
      return 1;
    case GTHREE_MEMORY_FORMAT_R8G8:
      return 2;
    case GTHREE_MEMORY_FORMAT_R8G8B8:
      return 3;
    case GTHREE_MEMORY_FORMAT_R8G8B8A8:
    case GTHREE_MEMORY_FORMAT_B8G8R8A8:
    case GTHREE_MEMORY_FORMAT_R8G8B8A8_PREMULTIPLIED:
    case GTHREE_MEMORY_FORMAT_B8G8R8A8_PREMULTIPLIED:
    case GTHREE_MEMORY_FORMAT_A8R8G8B8_PREMULTIPLIED:
    case GTHREE_MEMORY_FORMAT_R16G16_FLOAT:
      return 4;
    case GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT:
      return 8;
    case GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT:
      return 16;
    default:
      g_assert_not_reached ();
      return 4;
    }
}

void
gthree_memory_format_to_gl (GthreeMemoryFormat format, GthreeGLFormatInfo *info)
{
  switch (format)
    {
    case GTHREE_MEMORY_FORMAT_R8G8B8A8:
    case GTHREE_MEMORY_FORMAT_R8G8B8A8_PREMULTIPLIED:
      info->gl_format = GL_RGBA;
      info->gl_type = GL_UNSIGNED_BYTE;
      info->gl_internal_format = GL_RGBA8;
      info->gl_internal_format_srgb = GL_SRGB8_ALPHA8;
      break;
    case GTHREE_MEMORY_FORMAT_R8G8B8:
      info->gl_format = GL_RGB;
      info->gl_type = GL_UNSIGNED_BYTE;
      info->gl_internal_format = GL_RGB8;
      info->gl_internal_format_srgb = GL_SRGB8;
      break;
    case GTHREE_MEMORY_FORMAT_B8G8R8A8:
    case GTHREE_MEMORY_FORMAT_B8G8R8A8_PREMULTIPLIED:
    case GTHREE_MEMORY_FORMAT_A8R8G8B8_PREMULTIPLIED:
      if (epoxy_is_desktop_gl ())
        {
          info->gl_format = GL_BGRA;
          info->gl_type = GL_UNSIGNED_INT_8_8_8_8_REV;
        }
      else
        {
          info->gl_format = GL_RGBA;
          info->gl_type = GL_UNSIGNED_BYTE;
        }
      info->gl_internal_format = GL_RGBA8;
      info->gl_internal_format_srgb = GL_SRGB8_ALPHA8;
      break;
    case GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT:
      info->gl_format = GL_RGBA;
      info->gl_type = GL_HALF_FLOAT;
      info->gl_internal_format = GL_RGBA16F;
      info->gl_internal_format_srgb = 0;
      break;
    case GTHREE_MEMORY_FORMAT_R16G16_FLOAT:
      info->gl_format = GL_RG;
      info->gl_type = GL_HALF_FLOAT;
      info->gl_internal_format = GL_RG16F;
      info->gl_internal_format_srgb = 0;
      break;
    case GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT:
      info->gl_format = GL_RGBA;
      info->gl_type = GL_FLOAT;
      info->gl_internal_format = GL_RGBA32F;
      info->gl_internal_format_srgb = 0;
      break;
    case GTHREE_MEMORY_FORMAT_R8:
      info->gl_format = GL_RED;
      info->gl_type = GL_UNSIGNED_BYTE;
      info->gl_internal_format = GL_R8;
      info->gl_internal_format_srgb = 0;
      break;
    case GTHREE_MEMORY_FORMAT_R8G8:
      info->gl_format = GL_RG;
      info->gl_type = GL_UNSIGNED_BYTE;
      info->gl_internal_format = GL_RG8;
      info->gl_internal_format_srgb = 0;
      break;
    default:
      g_assert_not_reached ();
      info->gl_format = GL_RGBA;
      info->gl_type = GL_UNSIGNED_BYTE;
      info->gl_internal_format = GL_RGBA8;
      info->gl_internal_format_srgb = GL_SRGB8_ALPHA8;
      break;
    }
}

static gboolean
memory_format_is_bgra (GthreeMemoryFormat format)
{
  return format == GTHREE_MEMORY_FORMAT_B8G8R8A8 ||
         format == GTHREE_MEMORY_FORMAT_B8G8R8A8_PREMULTIPLIED ||
         format == GTHREE_MEMORY_FORMAT_A8R8G8B8_PREMULTIPLIED;
}

gboolean
gthree_memory_format_needs_bgra_swizzle (GthreeMemoryFormat format)
{
  return memory_format_is_bgra (format) && !epoxy_is_desktop_gl ();
}

static void
gthree_texture_clear_data (GthreeTexturePrivate *priv)
{
  if (priv->data_destroy)
    priv->data_destroy (priv->data_destroy_data);
  priv->data = NULL;
  priv->data_destroy = NULL;
  priv->data_destroy_data = NULL;
}

static void
gthree_texture_notify_data_props (GthreeTexture *texture,
                                  int old_width,
                                  int old_height,
                                  GthreeMemoryFormat old_format)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->width != old_width)
    g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_WIDTH]);
  if (priv->height != old_height)
    g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_HEIGHT]);
  if (priv->memory_format != old_format)
    g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_MEMORY_FORMAT]);
}

static void
gthree_texture_set_data (GthreeTexturePrivate *priv,
                         const guchar *data,
                         int width,
                         int height,
                         gsize stride,
                         GthreeMemoryFormat format,
                         GDestroyNotify destroy,
                         gpointer destroy_data)
{
  gthree_texture_clear_data (priv);
  priv->data = data;
  priv->width = width;
  priv->height = height;
  priv->stride = stride;
  priv->memory_format = format;
  priv->data_destroy = destroy;
  priv->data_destroy_data = destroy_data;
}

static void
gthree_texture_preprocess_data (GthreeTexturePrivate *priv)
{
  int bpp;
  gsize tight_stride;
  guchar *tmp;

  if ((priv->flags & GTHREE_TEXTURE_DATA_KEEP_LIVE) || !priv->data)
    return;

  if (!(priv->flags & GTHREE_TEXTURE_DATA_FLIP_Y))
    return;

  bpp = gthree_memory_format_bytes_per_pixel (priv->memory_format);
  tight_stride = priv->width * bpp;
  tmp = g_malloc (priv->height * tight_stride);

  for (int y = 0; y < priv->height; y++)
    memcpy (tmp + y * tight_stride, priv->data + (priv->height - 1 - y) * priv->stride,
            tight_stride);

  gthree_texture_clear_data (priv);
  priv->data = tmp;
  priv->stride = tight_stride;
  priv->data_destroy = g_free;
  priv->data_destroy_data = tmp;
}

/**
 * gthree_texture_new_from_memory:
 * @data: the source pixels
 * @width: the image width in pixels
 * @height: the image height in pixels
 * @stride: the number of bytes between successive rows
 * @format: the layout and component type of each pixel
 * @flags: options for preparing or retaining the source data
 * @destroy: (nullable): callback used to release the source data
 * @user_data: (nullable): data passed to @destroy
 *
 * Creates a texture from caller-provided memory. Keep the pixels available while the texture
 * uses them. If @flags requires Gthree to copy the pixels, the release callback can run
 * before this function returns.
 *
 * Returns: (transfer full): a new #GthreeTexture
 */
GthreeTexture *
gthree_texture_new_from_memory (const guchar *data,
                                int width,
                                int height,
                                gsize stride,
                                GthreeMemoryFormat format,
                                GthreeTextureDataFlags flags,
                                GDestroyNotify destroy,
                                gpointer user_data)
{
  GthreeTexture *texture = g_object_new (gthree_texture_get_type (), NULL);
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  priv->flags = flags;
  gthree_texture_set_data (priv, data, width, height, stride, format, destroy, user_data);
  gthree_texture_preprocess_data (priv);

  return texture;
}

/**
 * gthree_texture_new_from_bytes:
 * @bytes: the image bytes
 * @width: the image width in pixels
 * @height: the image height in pixels
 * @stride: the number of bytes between successive rows
 * @format: the layout and component type of each pixel
 * @flags: options for preparing or retaining the source data
 *
 * Creates a texture from immutable pixel data. The texture retains @bytes while it uses the
 * original memory.
 *
 * Returns: (transfer full): a new #GthreeTexture
 */
GthreeTexture *
gthree_texture_new_from_bytes (GBytes *bytes,
                               int width,
                               int height,
                               gsize stride,
                               GthreeMemoryFormat format,
                               GthreeTextureDataFlags flags)
{
  GthreeTexture *texture = g_object_new (gthree_texture_get_type (), NULL);
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  priv->flags = flags;
  if (bytes)
    gthree_texture_set_data (priv, g_bytes_get_data (bytes, NULL), width, height, stride, format,
                             (GDestroyNotify) g_bytes_unref, g_bytes_ref (bytes));
  gthree_texture_preprocess_data (priv);

  return texture;
}

static GthreeMemoryFormat
cairo_surface_memory_format (void)
{
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
  return GTHREE_MEMORY_FORMAT_B8G8R8A8_PREMULTIPLIED;
#else
  return GTHREE_MEMORY_FORMAT_A8R8G8B8_PREMULTIPLIED;
#endif
}

/**
 * gthree_texture_new_from_surface:
 * @surface: a Cairo image surface
 *
 * Creates a texture backed by the surface's premultiplied pixel data and keeps a reference
 * to @surface. After drawing into the surface, call gthree_texture_set_from_surface() to
 * prepare it for upload again.
 *
 * Returns: (transfer full): a new #GthreeTexture
 */
GthreeTexture *
gthree_texture_new_from_surface (cairo_surface_t *surface)
{
  GthreeTexture *texture;
  GthreeTexturePrivate *priv;

  g_return_val_if_fail (surface != NULL, NULL);
  g_return_val_if_fail (cairo_surface_get_type (surface) == CAIRO_SURFACE_TYPE_IMAGE, NULL);

  cairo_surface_flush (surface);

  texture = g_object_new (gthree_texture_get_type (), NULL);
  priv = gthree_texture_get_instance_private (texture);

  priv->flags = GTHREE_TEXTURE_DATA_KEEP_LIVE;
  gthree_texture_set_data (
      priv, cairo_image_surface_get_data (surface), cairo_image_surface_get_width (surface),
      cairo_image_surface_get_height (surface), cairo_image_surface_get_stride (surface),
      cairo_surface_memory_format (), (GDestroyNotify) cairo_surface_destroy,
      cairo_surface_reference (surface));
  gthree_texture_preprocess_data (priv);
  return texture;
}

/**
 * gthree_texture_set_from_surface:
 * @texture: a texture
 * @surface: a Cairo image surface
 *
 * Flushes @surface, sets it as the texture source and marks the texture for upload. Use this
 * after drawing into an image surface that already backs the texture.
 */
void
gthree_texture_set_from_surface (GthreeTexture *texture, cairo_surface_t *surface)
{
  GthreeTexturePrivate *priv;

  g_return_if_fail (GTHREE_IS_TEXTURE (texture));
  g_return_if_fail (surface != NULL);
  g_return_if_fail (cairo_surface_get_type (surface) == CAIRO_SURFACE_TYPE_IMAGE);

  cairo_surface_flush (surface);

  priv = gthree_texture_get_instance_private (texture);
  {
    int old_width = priv->width;
    int old_height = priv->height;
    GthreeMemoryFormat old_format = priv->memory_format;

    gthree_texture_set_data (
        priv, cairo_image_surface_get_data (surface), cairo_image_surface_get_width (surface),
        cairo_image_surface_get_height (surface), cairo_image_surface_get_stride (surface),
        cairo_surface_memory_format (), (GDestroyNotify) cairo_surface_destroy,
        cairo_surface_reference (surface));
    gthree_texture_preprocess_data (priv);
    gthree_texture_notify_data_props (texture, old_width, old_height, old_format);
  }
  gthree_texture_set_needs_update (texture);
}

static GthreeMemoryFormat
pixbuf_memory_format (GdkPixbuf *pixbuf)
{
  return gdk_pixbuf_get_has_alpha (pixbuf) ? GTHREE_MEMORY_FORMAT_R8G8B8A8
                                           : GTHREE_MEMORY_FORMAT_R8G8B8;
}

/**
 * gthree_texture_new_from_pixbuf:
 * @pixbuf: the source #GdkPixbuf
 *
 * Creates a texture from RGB or RGBA pixels and flips the rows for the default UV
 * orientation. Set the encoding separately if the pixbuf contains sRGB color data.
 *
 * Returns: (transfer full): a new #GthreeTexture
 */
GthreeTexture *
gthree_texture_new_from_pixbuf (GdkPixbuf *pixbuf)
{
  GthreeTexture *texture;
  GthreeTexturePrivate *priv;

  g_return_val_if_fail (GDK_IS_PIXBUF (pixbuf), NULL);

  texture = g_object_new (gthree_texture_get_type (), NULL);
  priv = gthree_texture_get_instance_private (texture);

  priv->flags = GTHREE_TEXTURE_DATA_FLIP_Y;
  gthree_texture_set_data (priv, gdk_pixbuf_get_pixels (pixbuf), gdk_pixbuf_get_width (pixbuf),
                           gdk_pixbuf_get_height (pixbuf), gdk_pixbuf_get_rowstride (pixbuf),
                           pixbuf_memory_format (pixbuf), g_object_unref, g_object_ref (pixbuf));
  gthree_texture_preprocess_data (priv);
  return texture;
}

void
gthree_texture_set_from_pixbuf (GthreeTexture *texture, GdkPixbuf *pixbuf)
{
  GthreeTexturePrivate *priv;

  g_return_if_fail (GTHREE_IS_TEXTURE (texture));
  g_return_if_fail (GDK_IS_PIXBUF (pixbuf));

  priv = gthree_texture_get_instance_private (texture);
  {
    int old_width = priv->width;
    int old_height = priv->height;
    GthreeMemoryFormat old_format = priv->memory_format;

    gthree_texture_set_data (priv, gdk_pixbuf_get_pixels (pixbuf), gdk_pixbuf_get_width (pixbuf),
                             gdk_pixbuf_get_height (pixbuf), gdk_pixbuf_get_rowstride (pixbuf),
                             pixbuf_memory_format (pixbuf), g_object_unref, g_object_ref (pixbuf));
    gthree_texture_preprocess_data (priv);
    gthree_texture_notify_data_props (texture, old_width, old_height, old_format);
  }
  gthree_texture_set_needs_update (texture);
}

/**
 * gthree_texture_new_empty:
 * @width: image width in pixels
 * @height: image height in pixels
 * @format: image memory format
 *
 * Returns: (transfer full): a texture description without CPU image data
 */
GthreeTexture *
gthree_texture_new_empty (int width, int height, GthreeMemoryFormat format)
{
  GthreeTexture *texture = g_object_new (gthree_texture_get_type (), NULL);
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  priv->width = width;
  priv->height = height;
  priv->memory_format = format;

  return texture;
}

static void
gthree_texture_init (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  priv->uuid = g_uuid_string_random ();
  priv->source_version = 1;
  priv->sampler_version = 1;
  priv->shader_version = 1;

  priv->anisotropy = 1;
  priv->generate_mipmaps = TRUE;
  priv->depth_compare = TRUE;
  priv->mipmaps_auto_update = TRUE;
  priv->wrap_s = GTHREE_WRAPPING_CLAMP;
  priv->wrap_t = GTHREE_WRAPPING_CLAMP;
  priv->mag_filter = GTHREE_FILTER_LINEAR;
  priv->min_filter = GTHREE_FILTER_LINEAR_MIPMAP_LINEAR;
  priv->mapping = GTHREE_MAPPING_UV;
  priv->encoding = GTHREE_ENCODING_FORMAT_LINEAR;

  priv->memory_format = GTHREE_MEMORY_FORMAT_R8G8B8A8;

  graphene_vec2_init (&priv->offset, 0, 0);
  graphene_vec2_init (&priv->repeat, 1, 1);
}

void
gthree_texture_copy_settings (GthreeTexture *texture, GthreeTexture *source)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  GthreeTexturePrivate *source_priv = gthree_texture_get_instance_private (source);

  priv->mapping = source_priv->mapping;
  priv->wrap_s = source_priv->wrap_s;
  priv->wrap_t = source_priv->wrap_t;
  priv->encoding = source_priv->encoding;
  priv->memory_format = source_priv->memory_format;
  priv->min_filter = source_priv->min_filter;
  priv->mag_filter = source_priv->mag_filter;
  priv->anisotropy = source_priv->anisotropy;
  priv->offset = source_priv->offset;
  priv->repeat = source_priv->repeat;
  priv->rotation = source_priv->rotation;
  priv->generate_mipmaps = source_priv->generate_mipmaps;
  priv->mipmaps_auto_update = source_priv->mipmaps_auto_update;
  priv->mip_levels = source_priv->mip_levels;
  priv->is_pmrem = source_priv->is_pmrem;
  priv->depth_compare = source_priv->depth_compare;
  priv->premultiply_alpha = source_priv->premultiply_alpha;
  priv->channel = source_priv->channel;
  priv->sampler_version++;
  priv->shader_version++;
  gthree_texture_set_needs_update (texture);
}

static void
gthree_texture_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeTexture *texture = GTHREE_TEXTURE (obj);
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  switch (prop_id)
    {
    case PROP_WIDTH:
      g_value_set_int (value, priv->width);
      break;
    case PROP_HEIGHT:
      g_value_set_int (value, priv->height);
      break;
    case PROP_MEMORY_FORMAT:
      g_value_set_enum (value, priv->memory_format);
      break;
    case PROP_OFFSET:
      g_value_set_boxed (value, &priv->offset);
      break;
    case PROP_REPEAT:
      g_value_set_boxed (value, &priv->repeat);
      break;
    case PROP_ROTATION:
      g_value_set_float (value, priv->rotation);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_texture_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeTexture *texture = GTHREE_TEXTURE (obj);

  switch (prop_id)
    {
    case PROP_OFFSET:
      gthree_texture_set_offset (texture, g_value_get_boxed (value));
      break;
    case PROP_REPEAT:
      gthree_texture_set_repeat (texture, g_value_get_boxed (value));
      break;
    case PROP_ROTATION:
      gthree_texture_set_rotation (texture, g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_texture_finalize (GObject *obj)
{
  GthreeTexture *texture = GTHREE_TEXTURE (obj);
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  g_free (priv->uuid);
  g_free (priv->name);
  gthree_texture_clear_data (priv);

  G_OBJECT_CLASS (gthree_texture_parent_class)->finalize (obj);
}

static void
gthree_texture_class_init (GthreeTextureClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeResourceClass *resource_class = GTHREE_RESOURCE_CLASS (klass);

  resource_class->realize_data_size = sizeof (GthreeTextureRealizeData);

  gobject_class->finalize = gthree_texture_finalize;
  gobject_class->get_property = gthree_texture_get_property;
  gobject_class->set_property = gthree_texture_set_property;

  resource_class->unrealize = gthree_texture_real_unrealize;

  klass->load = gthree_texture_real_load;

  obj_props[PROP_WIDTH] = g_param_spec_int ("width", NULL, NULL, 0, G_MAXINT, 0,
                                            G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_HEIGHT] = g_param_spec_int ("height", NULL, NULL, 0, G_MAXINT, 0,
                                             G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MEMORY_FORMAT] =
      g_param_spec_enum ("memory-format", NULL, NULL, GTHREE_TYPE_MEMORY_FORMAT,
                         GTHREE_MEMORY_FORMAT_R8G8B8A8, G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
  GParamFlags transform_flags =
      G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY;
  obj_props[PROP_OFFSET] =
      g_param_spec_boxed ("offset", NULL, NULL, GRAPHENE_TYPE_VEC2, transform_flags);
  obj_props[PROP_REPEAT] =
      g_param_spec_boxed ("repeat", NULL, NULL, GRAPHENE_TYPE_VEC2, transform_flags);
  obj_props[PROP_ROTATION] =
      g_param_spec_float ("rotation", NULL, NULL, -G_MAXFLOAT, G_MAXFLOAT, 0, transform_flags);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

/**
 * gthree_texture_set_from_bytes:
 * @texture: a texture
 * @bytes: (nullable): the new pixels, or `NULL` to clear the CPU image data
 * @width: the image width in pixels
 * @height: the image height in pixels
 * @stride: the number of bytes between successive rows
 * @format: the layout and component type of each pixel
 *
 * Replaces the image data and schedules an update while keeping the texture's mapping and
 * sampling settings.
 */
void
gthree_texture_set_from_bytes (GthreeTexture *texture,
                               GBytes *bytes,
                               int width,
                               int height,
                               gsize stride,
                               GthreeMemoryFormat format)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  int old_width = priv->width;
  int old_height = priv->height;
  GthreeMemoryFormat old_format = priv->memory_format;

  if (bytes)
    {
      gthree_texture_set_data (priv, g_bytes_get_data (bytes, NULL), width, height, stride, format,
                               (GDestroyNotify) g_bytes_unref, g_bytes_ref (bytes));
      gthree_texture_preprocess_data (priv);
    }
  else
    {
      gthree_texture_clear_data (priv);
      priv->width = width;
      priv->height = height;
      priv->stride = stride;
      priv->memory_format = format;
    }

  gthree_texture_notify_data_props (texture, old_width, old_height, old_format);
  gthree_texture_set_needs_update (texture);
}

int
gthree_texture_get_width (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->width;
}

int
gthree_texture_get_height (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->height;
}

GthreeMemoryFormat
gthree_texture_get_memory_format (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->memory_format;
}

/**
 * gthree_texture_set_needs_update:
 * @texture: a texture
 *
 * Marks the source image for upload on subsequent use. Use this after modifying shared image
 * memory in place. Mapping and sampler setters apply their changes without this call.
 */
void
gthree_texture_set_needs_update (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  priv->source_version++;
  gthree_resource_mark_dirty (GTHREE_RESOURCE (texture));
}

gboolean
gthree_texture_get_needs_update (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  return data->uploaded_version != priv->source_version;
}

void
gthree_texture_mark_image_changed (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  data->image_version++;
}

void
gthree_texture_mark_uploaded (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  data->uploaded_version = priv->source_version;
  gthree_texture_mark_image_changed (texture, renderer);
  gthree_resource_mark_clean_for (GTHREE_RESOURCE (texture), renderer);
}

void
gthree_texture_begin_pmrem_update (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  data->pmrem_update_in_progress = TRUE;
}

gboolean
gthree_texture_get_pmrem_update_in_progress (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  return data->pmrem_update_in_progress;
}

void
gthree_texture_set_needs_pmrem_update (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  data->pmrem_update_in_progress = FALSE;
  data->pmrem_ready = TRUE;
  gthree_texture_mark_image_changed (texture, renderer);
}

gboolean
gthree_texture_get_pmrem_ready (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  return data->pmrem_ready;
}

guint64
gthree_texture_get_image_version (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  return data->image_version;
}

guint64
gthree_texture_get_shader_version (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->shader_version;
}

void
gthree_texture_set_dimensions (GthreeTexture *texture, int width, int height)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  int old_width = priv->width;
  int old_height = priv->height;
  priv->width = width;
  priv->height = height;
  gthree_texture_notify_data_props (texture, old_width, old_height, priv->memory_format);
}

/**
 * gthree_texture_set_mapping:
 * @texture: a texture
 * @mapping: the mapping used to sample the texture
 *
 * Selects how the texture is addressed. For a panoramic environment image, use
 * %GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION.
 */
void
gthree_texture_set_mapping (GthreeTexture *texture, GthreeMapping mapping)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->mapping != mapping)
    {
      gboolean was_cube = priv->mapping == GTHREE_MAPPING_CUBE_REFLECTION ||
                          priv->mapping == GTHREE_MAPPING_CUBE_REFRACTION;
      gboolean is_cube =
          mapping == GTHREE_MAPPING_CUBE_REFLECTION || mapping == GTHREE_MAPPING_CUBE_REFRACTION;
      if (was_cube != is_cube)
        gthree_resource_unrealize_all (GTHREE_RESOURCE (texture));
      priv->mapping = mapping;
      priv->shader_version++;
    }
}

GthreeMapping
gthree_texture_get_mapping (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->mapping;
}

/**
 * gthree_texture_set_wrap_s:
 * @texture: a texture
 * @wrap_s: the wrap mode for U coordinates
 *
 * Controls sampling when the U coordinate falls outside the image's unit interval. The
 * default is %GTHREE_WRAPPING_CLAMP.
 */
void
gthree_texture_set_wrap_s (GthreeTexture *texture, GthreeWrapping wrap_s)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->wrap_s != wrap_s)
    {
      priv->wrap_s = wrap_s;
      priv->sampler_version++;
    }
}

GthreeWrapping
gthree_texture_get_wrap_s (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->wrap_s;
}

/**
 * gthree_texture_set_wrap_t:
 * @texture: a texture
 * @wrap_t: the wrap mode for V coordinates
 *
 * Controls sampling when the V coordinate falls outside the image's unit interval. The
 * default is %GTHREE_WRAPPING_CLAMP.
 */
void
gthree_texture_set_wrap_t (GthreeTexture *texture, GthreeWrapping wrap_t)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->wrap_t != wrap_t)
    {
      priv->wrap_t = wrap_t;
      priv->sampler_version++;
    }
}

GthreeWrapping
gthree_texture_get_wrap_t (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->wrap_t;
}

/**
 * gthree_texture_set_mag_filter:
 * @texture: a texture
 * @mag_filter: the filter for magnification
 *
 * Controls how the sampler interpolates texels when the image is drawn larger than its pixel
 * size. Use %GTHREE_FILTER_NEAREST for sharp pixel edges or %GTHREE_FILTER_LINEAR for
 * interpolation.
 */
void
gthree_texture_set_mag_filter (GthreeTexture *texture, GthreeFilter mag_filter)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->mag_filter != mag_filter)
    {
      priv->mag_filter = mag_filter;
      priv->sampler_version++;
    }
}

GthreeFilter
gthree_texture_get_mag_filter (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->mag_filter;
}

/**
 * gthree_texture_set_min_filter:
 * @texture: a texture
 * @min_filter: the filter for minification
 *
 * Controls how the sampler combines texels when the image is drawn smaller than its pixel
 * size. Filters that use mipmaps require available mip levels.
 */
void
gthree_texture_set_min_filter (GthreeTexture *texture, GthreeFilter min_filter)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->min_filter != min_filter)
    {
      priv->min_filter = min_filter;
      priv->sampler_version++;
    }
}

GthreeFilter
gthree_texture_get_min_filter (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->min_filter;
}

gboolean
gthree_texture_get_generate_mipmaps (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->generate_mipmaps;
}

void
gthree_texture_set_generate_mipmaps (GthreeTexture *texture, gboolean generate_mipmaps)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->generate_mipmaps != generate_mipmaps)
    {
      priv->generate_mipmaps = generate_mipmaps;
      priv->sampler_version++;
    }
}

/**
 * gthree_texture_get_mipmaps_auto_update:
 * @texture: a #GthreeTexture
 *
 * Returns: whether mipmaps are regenerated automatically, initially %TRUE
 */
gboolean
gthree_texture_get_mipmaps_auto_update (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->mipmaps_auto_update;
}

/**
 * gthree_texture_set_mipmaps_auto_update:
 * @texture: a #GthreeTexture
 * @auto_update: whether to regenerate mipmaps automatically
 *
 * Controls mipmap regeneration after image uploads and rendering to level zero.
 * Requires gthree_texture_set_generate_mipmaps() to be enabled. Disabling updates
 * preserves existing mip levels and does not prevent render-target mip-chain
 * allocation or explicit gthree_render_target_update_mipmap() calls.
 */
void
gthree_texture_set_mipmaps_auto_update (GthreeTexture *texture, gboolean auto_update)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  auto_update = !!auto_update;
  if (priv->mipmaps_auto_update != auto_update)
    {
      priv->mipmaps_auto_update = auto_update;
      priv->sampler_version++;
    }
}

/**
 * gthree_texture_set_repeat:
 * @texture: a texture
 * @repeat: the scale along U and V
 *
 * Scales the UV coordinates around the texture origin. To tile an image outside its original
 * UV range, use a repeating wrap mode for the corresponding axis.
 */
void
gthree_texture_set_repeat (GthreeTexture *texture, const graphene_vec2_t *repeat)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  g_return_if_fail (repeat != NULL);
  if (!graphene_vec2_equal (&priv->repeat, repeat))
    {
      priv->repeat = *repeat;
      g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_REPEAT]);
    }
}

const graphene_vec2_t *
gthree_texture_get_repeat (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return &priv->repeat;
}

/**
 * gthree_texture_set_offset:
 * @texture: a texture
 * @offset: the translation along U and V
 *
 * Offsets the UV coordinates after the repeat and rotation have been applied.
 */
void
gthree_texture_set_offset (GthreeTexture *texture, const graphene_vec2_t *offset)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  g_return_if_fail (offset != NULL);
  if (!graphene_vec2_equal (&priv->offset, offset))
    {
      priv->offset = *offset;
      g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_OFFSET]);
    }
}

const graphene_vec2_t *
gthree_texture_get_offset (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return &priv->offset;
}

/**
 * gthree_texture_set_rotation:
 * @texture: a texture
 * @rotation: the UV rotation angle in radians
 *
 * Sets the texture rotation about the UV origin. See gthree_texture_get_uv_transform() for
 * how rotation combines with repeat and offset.
 */
void
gthree_texture_set_rotation (GthreeTexture *texture, float rotation)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  if (priv->rotation != rotation)
    {
      priv->rotation = rotation;
      g_object_notify_by_pspec (G_OBJECT (texture), obj_props[PROP_ROTATION]);
    }
}

float
gthree_texture_get_rotation (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->rotation;
}

/**
 * gthree_texture_get_uv_transform:
 * @texture: a texture
 * @matrix: (out caller-allocates): UV transform in the upper-left 3 by 3 portion
 *
 * Scales, rotates, then translates UV coordinates, following KHR_texture_transform.
 * Rotation is in radians, with the same UV orientation as glTF and three.js.
 */
void
gthree_texture_get_uv_transform (GthreeTexture *texture, graphene_matrix_t *matrix)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  float sx = graphene_vec2_get_x (&priv->repeat);
  float sy = graphene_vec2_get_y (&priv->repeat);
  float c = cosf (priv->rotation), s = sinf (priv->rotation);
  float values[16] = { sx * c,
                       -sx * s,
                       0,
                       0,
                       sy * s,
                       sy * c,
                       0,
                       0,
                       graphene_vec2_get_x (&priv->offset),
                       graphene_vec2_get_y (&priv->offset),
                       1,
                       0,
                       0,
                       0,
                       0,
                       1 };
  graphene_matrix_init_from_float (matrix, values);
}

static guint
wrap_to_gl (GthreeWrapping wrap)
{
  switch (wrap)
    {
    default:
    case GTHREE_WRAPPING_REPEAT:
      return GL_REPEAT;
    case GTHREE_WRAPPING_CLAMP:
      return GL_CLAMP_TO_EDGE;
    case GTHREE_WRAPPING_MIRRORED:
      return GL_MIRRORED_REPEAT;
    }
}

static guint
filter_to_gl (GthreeFilter filter)
{
  switch (filter)
    {
    default:
    case GTHREE_FILTER_NEAREST:
      return GL_NEAREST;

    case GTHREE_FILTER_NEAREST_MIPMAP_NEAREST:
      return GL_NEAREST_MIPMAP_NEAREST;

    case GTHREE_FILTER_NEAREST_MIPMAP_LINEAR:
      return GL_NEAREST_MIPMAP_LINEAR;

    case GTHREE_FILTER_LINEAR:
      return GL_LINEAR;

    case GTHREE_FILTER_LINEAR_MIPMAP_NEAREST:
      return GL_LINEAR_MIPMAP_NEAREST;

    case GTHREE_FILTER_LINEAR_MIPMAP_LINEAR:
      return GL_LINEAR_MIPMAP_LINEAR;
    }
}

void
gthree_texture_set_parameters (guint texture_type, GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  glTexParameteri (texture_type, GL_TEXTURE_WRAP_S, wrap_to_gl (priv->wrap_s));
  glTexParameteri (texture_type, GL_TEXTURE_WRAP_T, wrap_to_gl (priv->wrap_t));
  glTexParameteri (texture_type, GL_TEXTURE_MAG_FILTER, filter_to_gl (priv->mag_filter));
  glTexParameteri (texture_type, GL_TEXTURE_MIN_FILTER, filter_to_gl (priv->min_filter));
}

void
gthree_texture_update_parameters (GthreeTexture *texture,
                                  GthreeRenderer *renderer,
                                  guint target,
                                  gboolean uploaded)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  gboolean changed = data->sampler_version != priv->sampler_version;

  if (changed)
    {
      gthree_texture_set_parameters (target, texture);
      data->sampler_version = priv->sampler_version;
    }

  if ((changed || uploaded) && priv->generate_mipmaps && priv->mipmaps_auto_update &&
      data->image_version > 0)
    {
      glGenerateMipmap (target);
      gthree_texture_set_max_mip_level (texture, log2 (MAX (priv->width, priv->height)));
    }
}

static void
gthree_texture_real_unrealize (GthreeResource *resource, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data = gthree_resource_get_data_for (resource, renderer);

  g_assert (data->gl_texture != 0);

  gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_TEXTURE, data->gl_texture);

  data->gl_texture = 0;
  data->uploaded_version = 0;
  data->sampler_version = 0;
  data->image_version = 0;
  data->pmrem_ready = FALSE;
  data->pmrem_update_in_progress = FALSE;
}

void
gthree_texture_realize (GthreeTexture *texture, GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);

  if (!data->gl_texture)
    {
      gthree_resource_set_realized_for (GTHREE_RESOURCE (texture), renderer);

      glGenTextures (1, &data->gl_texture);
#ifdef DEBUG_LABELS
      {
        GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

        if (priv->name)
          glObjectLabel (GL_TEXTURE, data->gl_texture, strlen (priv->name), priv->name);
      }
#endif
    }
}

/**
 * gthree_texture_take_gl_texture:
 * @texture: a texture describing the supplied image's dimensions and format
 * @renderer: the renderer owning the realization
 * @gl_texture: a nonzero GL texture name whose ownership is transferred
 *
 * Adopts a texture in the renderer's current context. Its target must match
 * @texture. Gthree applies the texture's sampler settings and deletes the name
 * on replacement or unrealization. The supplied image replaces this renderer's
 * CPU upload snapshot; other renderers keep their own realizations.
 */
void
gthree_texture_take_gl_texture (GthreeTexture *texture, GthreeRenderer *renderer, guint gl_texture)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));
  g_return_if_fail (gl_texture != 0);

  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);

  if (data->gl_texture && data->gl_texture != gl_texture)
    gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_TEXTURE, data->gl_texture);

  if (!data->parent.realized_for)
    gthree_resource_set_realized_for (GTHREE_RESOURCE (texture), renderer);
  else if (data->gl_texture != gl_texture)
    gthree_resource_update_allocation_id (GTHREE_RESOURCE (texture), renderer);

  data->gl_texture = gl_texture;
  data->sampler_version = 0;
  gthree_texture_notify_gl_changed (texture, renderer);
}

/**
 * gthree_texture_notify_gl_changed:
 * @texture: a texture already realized for @renderer
 * @renderer: the renderer whose image was modified
 *
 * Publishes completed external GPU writes with the renderer's context current.
 * All required faces and mip levels must be valid. This invalidates derived
 * images without uploading CPU data. Raw GL callers must also reset renderer
 * state before resuming rendering if they changed GL state.
 */
void
gthree_texture_notify_gl_changed (GthreeTexture *texture, GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));
  g_return_if_fail (gthree_resource_is_realized_for (GTHREE_RESOURCE (texture), renderer));

  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);
  data->pmrem_update_in_progress = FALSE;
  data->pmrem_ready = TRUE;
  gthree_texture_mark_uploaded (texture, renderer);
}

gboolean
gthree_texture_set_from_dmabuf (GthreeTexture *texture,
                                GthreeRenderer *renderer,
                                int fd,
                                uint32_t fourcc,
                                uint64_t modifier,
                                int width,
                                int height,
                                uint32_t offset,
                                uint32_t stride,
                                GError **error)
{
  g_return_val_if_fail (gthree_renderer_is_active (renderer), FALSE);

  if (!epoxy_has_egl ())
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           "DMABUF import requires EGL support");
      return FALSE;
    }

  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  EGLDisplay egl_display = eglGetCurrentDisplay ();

  if (egl_display == EGL_NO_DISPLAY)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "No EGL display available");
      return FALSE;
    }

  if (!epoxy_has_egl_extension (egl_display, "EGL_EXT_image_dma_buf_import"))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED,
                           "EGL_EXT_image_dma_buf_import not available");
      return FALSE;
    }

  EGLAttrib attribs[17];
  int i = 0;

  attribs[i++] = EGL_WIDTH;
  attribs[i++] = width;
  attribs[i++] = EGL_HEIGHT;
  attribs[i++] = height;
  attribs[i++] = EGL_LINUX_DRM_FOURCC_EXT;
  attribs[i++] = fourcc;
  attribs[i++] = EGL_DMA_BUF_PLANE0_FD_EXT;
  attribs[i++] = fd;
  attribs[i++] = EGL_DMA_BUF_PLANE0_OFFSET_EXT;
  attribs[i++] = offset;
  attribs[i++] = EGL_DMA_BUF_PLANE0_PITCH_EXT;
  attribs[i++] = stride;

  if (modifier != DRM_FORMAT_MOD_INVALID &&
      epoxy_has_egl_extension (egl_display, "EGL_EXT_image_dma_buf_import_modifiers"))
    {
      attribs[i++] = EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT;
      attribs[i++] = (EGLAttrib) (modifier & 0xFFFFFFFF);
      attribs[i++] = EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT;
      attribs[i++] = (EGLAttrib) (modifier >> 32);
    }

  attribs[i++] = EGL_NONE;

  EGLImage image =
      eglCreateImage (egl_display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, attribs);
  if (image == EGL_NO_IMAGE)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "eglCreateImage failed (EGL error 0x%x)",
                   eglGetError ());
      return FALSE;
    }

  GLuint gl_tex;
  glGenTextures (1, &gl_tex);
  glBindTexture (GL_TEXTURE_2D, gl_tex);
  glEGLImageTargetTexture2DOES (GL_TEXTURE_2D, image);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

  eglDestroyImage (egl_display, image);

  gthree_texture_take_gl_texture (texture, renderer, gl_tex);

  int old_width = priv->width;
  int old_height = priv->height;
  priv->width = width;
  priv->height = height;
  gthree_texture_notify_data_props (texture, old_width, old_height, priv->memory_format);

  return TRUE;
}

void
gthree_texture_bind (GthreeTexture *texture, GthreeRenderer *renderer, int slot, int target)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);

  if (!data->gl_texture)
    gthree_texture_realize (texture, renderer);

  if (slot >= 0)
    glActiveTexture (GL_TEXTURE0 + slot);
  glBindTexture (target, data->gl_texture);
}

void
gthree_texture_setup_framebuffer (GthreeTexture *texture,
                                  GthreeRenderer *renderer,
                                  int width,
                                  int height,
                                  guint framebuffer,
                                  int attachment,
                                  int texture_target)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  GthreeGLFormatInfo gl_info;
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (texture), renderer);

  gthree_memory_format_to_gl (priv->memory_format, &gl_info);

  glTexImage2D (texture_target, 0, gl_info.gl_internal_format, width, height, 0, gl_info.gl_format,
                gl_info.gl_type, 0);
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  glFramebufferTexture2D (GL_FRAMEBUFFER, attachment, texture_target, data->gl_texture, 0);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
}

static int
gthree_texture_get_gl_target (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  switch (priv->mapping)
    {
    case GTHREE_MAPPING_CUBE_REFLECTION:
    case GTHREE_MAPPING_CUBE_REFRACTION:
      return GL_TEXTURE_CUBE_MAP;
    default:
      return GL_TEXTURE_2D;
    }
}

void
gthree_swizzle_bgra_to_rgba (guchar *dst,
                             const guchar *src,
                             guint width,
                             guint height,
                             gsize stride,
                             gboolean flip_y)
{
  for (guint y = 0; y < height; y++)
    {
      guint src_y = flip_y ? (height - 1 - y) : y;
      const guchar *row = src + src_y * stride;
      guchar *dst_row = dst + y * width * 4;
      for (guint x = 0; x < width; x++)
        {
          dst_row[x * 4 + 0] = row[x * 4 + 2];
          dst_row[x * 4 + 1] = row[x * 4 + 1];
          dst_row[x * 4 + 2] = row[x * 4 + 0];
          dst_row[x * 4 + 3] = row[x * 4 + 3];
        }
    }
}

void
gthree_expand_rgb_to_rgba (guchar *dst,
                           const guchar *src,
                           guint width,
                           guint height,
                           gsize stride,
                           gboolean flip_y)
{
  for (guint y = 0; y < height; y++)
    {
      const guchar *row = src + (flip_y ? height - 1 - y : y) * stride;
      guchar *out = dst + y * width * 4;
      for (guint x = 0; x < width; x++)
        {
          memcpy (out + x * 4, row + x * 3, 3);
          out[x * 4 + 3] = 255;
        }
    }
}

static void
gthree_texture_real_load (GthreeTexture *texture, GthreeRenderer *renderer, int slot)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  int gl_target = gthree_texture_get_gl_target (texture);

  gthree_texture_bind (texture, renderer, slot, gl_target);

  gboolean uploaded = FALSE;

  if (gthree_texture_get_needs_update (texture, renderer) && priv->data)
    {
      GthreeGLFormatInfo gl_info;
      guint gl_internal_format;
      const guchar *data = priv->data;
      g_autofree guchar *tmp = NULL;
      gboolean needs_swizzle;
      gboolean expand_rgb = !epoxy_is_desktop_gl () &&
                            priv->encoding == GTHREE_ENCODING_FORMAT_SRGB &&
                            priv->memory_format == GTHREE_MEMORY_FORMAT_R8G8B8;

      gthree_memory_format_to_gl (priv->memory_format, &gl_info);

      gl_internal_format = gl_info.gl_internal_format;
      if (priv->encoding == GTHREE_ENCODING_FORMAT_SRGB && gl_info.gl_internal_format_srgb)
        gl_internal_format = gl_info.gl_internal_format_srgb;

      if (expand_rgb)
        {
          gl_internal_format = GL_SRGB8_ALPHA8;
          gl_info.gl_format = GL_RGBA;
        }

      int bpp = gthree_memory_format_bytes_per_pixel (priv->memory_format);
      gsize row_bytes = (gsize) priv->width * bpp;
      gsize row_length = priv->stride / bpp;
      int alignment = priv->stride % 4 == 0 ? 4 : 1;
      gsize gl_stride = (row_length * bpp + alignment - 1) & ~((gsize) alignment - 1);
      needs_swizzle = gthree_memory_format_needs_bgra_swizzle (priv->memory_format);

      gboolean needs_flip = (priv->flags & GTHREE_TEXTURE_DATA_FLIP_Y) &&
                            (priv->flags & GTHREE_TEXTURE_DATA_KEEP_LIVE);

      if (needs_swizzle || expand_rgb)
        {
          tmp = g_malloc (priv->width * priv->height * 4);
          if (expand_rgb)
            gthree_expand_rgb_to_rgba (tmp, data, priv->width, priv->height, priv->stride,
                                       needs_flip);
          else
            gthree_swizzle_bgra_to_rgba (tmp, data, priv->width, priv->height, priv->stride,
                                         needs_flip);
        }
      else if (needs_flip || gl_stride != priv->stride)
        {
          tmp = g_malloc (priv->height * row_bytes);
          for (int y = 0; y < priv->height; y++)
            {
              int src_y = needs_flip ? priv->height - 1 - y : y;
              memcpy (tmp + y * row_bytes, data + src_y * priv->stride, row_bytes);
            }
        }

      if (tmp)
        {
          data = tmp;
          alignment = 1;
          row_length = priv->width;
        }

      glPixelStorei (GL_UNPACK_ALIGNMENT, alignment);
      glPixelStorei (GL_UNPACK_ROW_LENGTH, row_length == priv->width ? 0 : row_length);
      glTexImage2D (GL_TEXTURE_2D, 0, gl_internal_format, priv->width, priv->height, 0,
                    gl_info.gl_format, gl_info.gl_type, data);

      if (row_length != priv->width)
        glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);

      gthree_texture_mark_uploaded (texture, renderer);
      uploaded = TRUE;
    }

  gthree_texture_update_parameters (texture, renderer, gl_target, uploaded);
}

void
gthree_texture_load (GthreeTexture *texture, GthreeRenderer *renderer, int slot)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  GthreeTextureClass *class = GTHREE_TEXTURE_GET_CLASS (texture);

  class->load (texture, renderer, slot);
}

void
gthree_texture_set_max_mip_level (GthreeTexture *texture, int level)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  priv->max_mip_level = level;
}

void
gthree_texture_set_mip_levels (GthreeTexture *texture, int levels)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  priv->mip_levels = levels;
}

int
gthree_texture_get_mip_levels (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->mip_levels;
}

void
gthree_texture_set_is_pmrem (GthreeTexture *texture, gboolean is_pmrem)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  priv->is_pmrem = is_pmrem;
}

gboolean
gthree_texture_get_is_pmrem (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->is_pmrem;
}

void
gthree_texture_set_depth_compare (GthreeTexture *texture, gboolean compare)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  priv->depth_compare = compare;
}

gboolean
gthree_texture_get_depth_compare (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);
  return priv->depth_compare;
}

int
gthree_texture_get_max_mip_level (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->max_mip_level;
}

/**
 * gthree_texture_set_encoding:
 * @texture: a texture
 * @encoding: the encoding of the stored pixels
 *
 * Describes the encoding used when sampling the texture. Use %GTHREE_ENCODING_FORMAT_SRGB
 * for sRGB color textures, and %GTHREE_ENCODING_FORMAT_LINEAR for linear color or numeric
 * maps such as roughness and normals.
 */
void
gthree_texture_set_encoding (GthreeTexture *texture, GthreeEncodingFormat encoding)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->encoding != encoding)
    {
      priv->encoding = encoding;
      priv->shader_version++;
      gthree_texture_set_needs_update (texture);
    }
}

GthreeEncodingFormat
gthree_texture_get_encoding (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->encoding;
}

void
gthree_texture_set_name (GthreeTexture *texture, const char *name)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  g_free (priv->name);
  priv->name = g_strdup (name);
}

const char *
gthree_texture_get_name (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->name;
}

void
gthree_texture_set_uuid (GthreeTexture *texture, const char *uuid)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  g_free (priv->uuid);
  priv->uuid = g_strdup (uuid);
}

const char *
gthree_texture_get_uuid (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->uuid;
}

/**
 * gthree_texture_set_anisotropy:
 * @texture: a texture
 * @anisotropy: the requested anisotropic sampling level
 *
 * Stores the requested anisotropic sampling level. The OpenGL renderer currently configures
 * the minification and magnification filters independently of this setting.
 */
void
gthree_texture_set_anisotropy (GthreeTexture *texture, int anisotropy)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->anisotropy != anisotropy)
    {
      priv->anisotropy = anisotropy;
      priv->sampler_version++;
    }
}

int
gthree_texture_get_anisotropy (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->anisotropy;
}

/**
 * gthree_texture_set_channel:
 * @texture: a texture
 * @channel: the UV attribute index from 0 to 3
 *
 * Chooses the UV attribute for maps that use mesh UVs. Channels 0, 1, 2 and 3 correspond to
 * `uv`, `uv1`, `uv2` and `uv3`. Add the selected attribute to the geometry.
 */
void
gthree_texture_set_channel (GthreeTexture *texture, int channel)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  if (priv->channel != channel)
    {
      priv->channel = channel;
      priv->shader_version++;
    }
}

int
gthree_texture_get_channel (GthreeTexture *texture)
{
  GthreeTexturePrivate *priv = gthree_texture_get_instance_private (texture);

  return priv->channel;
}

/**
 * gthree_texture_get_gl_texture:
 * @texture: a texture
 * @renderer: the renderer owning the realization
 *
 * Returns: the borrowed GL name, or zero before realization; do not delete it
 */
guint
gthree_texture_get_gl_texture (GthreeTexture *texture, GthreeRenderer *renderer)
{
  GthreeTextureRealizeData *data =
      gthree_resource_get_data_for ((GthreeResource *) texture, renderer);

  return data->gl_texture;
}

gboolean
gthree_texture_is_cube_mapping (GthreeTexture *texture)
{
  GthreeMapping mapping = gthree_texture_get_mapping (texture);
  return mapping == GTHREE_MAPPING_CUBE_REFLECTION || mapping == GTHREE_MAPPING_CUBE_REFRACTION;
}
