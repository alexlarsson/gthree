#include <math.h>
#include <epoxy/gl.h>

#include "gthreerendertarget.h"
#include "gthreetexture.h"
#include "gthreerenderer.h"
#include "gthreeprivate.h"
#include "gthreedebugprivate.h"

typedef struct {
#ifdef DEBUG_LABELS
  int instance_id;
#endif

  int width;
  int height;
  guint64 configuration_version;

  graphene_rect_t scissor;
  gboolean scissor_test;

  graphene_rect_t viewport;

  gboolean depth_buffer;
  gboolean stencil_buffer;
  gboolean is_cube;
  int samples;
  gboolean resolve_depth_buffer;
  gboolean resolve_stencil_buffer;

  GPtrArray *color_textures;
  GthreeTexture *depth_texture;

} GthreeRenderTargetPrivate;

typedef struct {
  int face;
  int level;
  guint framebuffer;
  guint *colorbuffers;
  guint depthbuffer;
  int samples;
  gboolean needs_resolve;
} MultisampleBuffer;

typedef struct {
  GthreeResourceRealizeData parent;
  guint64 configuration_version;
  guint64 *color_allocations;
  guint64 depth_allocation;
  guint gl_framebuffer;
  guint gl_read_framebuffer;
  guint gl_depthbuffer;
  GArray *multisample_buffers;
  int active_face;
  int active_level;
  guint gl_cube_framebuffers[6];
  guint gl_cube_depthbuffers[6];
  int attachment_levels[6];
} GthreeRenderTargetRealizeData;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeRenderTarget, gthree_render_target, GTHREE_TYPE_RESOURCE)

static GLenum
take_gl_error (void)
{
  GLenum result = GL_NO_ERROR;
  GLenum error;
  while ((error = glGetError ()) != GL_NO_ERROR)
    if (result == GL_NO_ERROR || error == GL_OUT_OF_MEMORY)
      result = error;
  return result;
}

static GthreeTexture *
create_render_target_texture (GthreeMemoryFormat format)
{
  GthreeTexture *texture = gthree_texture_new_empty (0, 0, format);

  gthree_texture_set_wrap_s (texture, GTHREE_WRAPPING_CLAMP);
  gthree_texture_set_wrap_t (texture, GTHREE_WRAPPING_CLAMP);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_mag_filter (texture, GTHREE_FILTER_LINEAR);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR);
  gthree_texture_set_encoding (texture, GTHREE_ENCODING_FORMAT_LINEAR);
  gthree_texture_set_anisotropy (texture, 1);

  return texture;
}

static void
gthree_render_target_init (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

#ifdef DEBUG_LABELS
  static int instance_count = 0;
  priv->instance_id = ++instance_count;
  g_autofree char *texture_name = g_strdup_printf ("rendertarget.%d.TEX", priv->instance_id);
#endif

  priv->configuration_version = 1;
  priv->scissor_test = FALSE;

  priv->color_textures = g_ptr_array_new_with_free_func (g_object_unref);
  GthreeTexture *texture = create_render_target_texture (GTHREE_MEMORY_FORMAT_R8G8B8A8);
  g_ptr_array_add (priv->color_textures, texture);

#ifdef DEBUG_LABELS
  gthree_texture_set_name (texture, texture_name);
#endif

  priv->depth_buffer = TRUE;
  priv->stencil_buffer = TRUE;
  priv->resolve_depth_buffer = TRUE;
  priv->resolve_stencil_buffer = TRUE;
}

static void
gthree_render_target_finalize (GObject *obj)
{
  GthreeRenderTarget *target = GTHREE_RENDER_TARGET (obj);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  g_ptr_array_unref (priv->color_textures);
  g_clear_object (&priv->depth_texture);

  G_OBJECT_CLASS (gthree_render_target_parent_class)->finalize (obj);
}

static void
gthree_render_target_set_used (GthreeResource *resource, gboolean used)
{
  GthreeRenderTarget *target = GTHREE_RENDER_TARGET (resource);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  GTHREE_RESOURCE_CLASS (gthree_render_target_parent_class)->set_used (resource, used);

  for (guint i = 0; i < priv->color_textures->len; i++)
    gthree_resource_set_used (g_ptr_array_index (priv->color_textures, i), used);

  if (priv->depth_texture)
    gthree_resource_set_used (GTHREE_RESOURCE (priv->depth_texture), used);
}

static void
gthree_render_target_unrealize (GthreeResource *resource, GthreeRenderer *renderer)
{
  GthreeRenderTargetPrivate *priv =
      gthree_render_target_get_instance_private (GTHREE_RENDER_TARGET (resource));
  GthreeRenderTargetRealizeData *data = gthree_resource_get_data_for (resource, renderer);
  int i;

  g_clear_pointer (&data->color_allocations, g_free);
  if (data->gl_framebuffer)
    {
      gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_FRAMEBUFFER,
                                   data->gl_framebuffer);
      data->gl_framebuffer = 0;
    }

  if (data->gl_read_framebuffer)
    {
      gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_FRAMEBUFFER,
                                   data->gl_read_framebuffer);
      data->gl_read_framebuffer = 0;
    }

  if (data->gl_depthbuffer)
    {
      gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_RENDERBUFFER,
                                   data->gl_depthbuffer);
      data->gl_depthbuffer = 0;
    }

  if (data->multisample_buffers)
    {
      for (guint n = 0; n < data->multisample_buffers->len; n++)
        {
          MultisampleBuffer *buffer = &g_array_index (data->multisample_buffers, MultisampleBuffer, n);
          if (buffer->framebuffer)
            gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_FRAMEBUFFER,
                                         buffer->framebuffer);
          if (buffer->colorbuffers)
            for (guint attachment = 0; attachment < priv->color_textures->len; attachment++)
              gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_RENDERBUFFER,
                                           buffer->colorbuffers[attachment]);
          g_free (buffer->colorbuffers);
          if (buffer->depthbuffer)
            gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_RENDERBUFFER,
                                         buffer->depthbuffer);
        }
      g_clear_pointer (&data->multisample_buffers, g_array_unref);
    }
  data->active_face = 0;
  data->active_level = 0;

  for (i = 0; i < 6; i++)
    {
      if (data->gl_cube_framebuffers[i])
        {
          gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_FRAMEBUFFER,
                                       data->gl_cube_framebuffers[i]);
          data->gl_cube_framebuffers[i] = 0;
        }
      if (data->gl_cube_depthbuffers[i])
        {
          gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_RENDERBUFFER,
                                       data->gl_cube_depthbuffers[i]);
          data->gl_cube_depthbuffers[i] = 0;
        }
    }
}

static void
gthree_render_target_class_init (GthreeRenderTargetClass *klass)
{
  GthreeResourceClass *resource_class = GTHREE_RESOURCE_CLASS (klass);

  resource_class->realize_data_size = sizeof (GthreeRenderTargetRealizeData);

  G_OBJECT_CLASS (klass)->finalize = gthree_render_target_finalize;
  resource_class->unrealize = gthree_render_target_unrealize;
  resource_class->set_used = gthree_render_target_set_used;
}

GthreeRenderTarget *
gthree_render_target_new (int width, int height)
{
  GthreeRenderTarget *target = g_object_new (GTHREE_TYPE_RENDER_TARGET, NULL);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  if (priv->width != width || priv->height != height)
    priv->configuration_version++;
  priv->width = width;
  priv->height = height;

  graphene_rect_init (&priv->scissor, 0, 0, width, height);
  graphene_rect_init (&priv->viewport, 0, 0, width, height);

  return target;
}

/**
 * gthree_render_target_new_with_color_attachments:
 * @width: target width in pixels
 * @height: target height in pixels
 * @formats: (array length=n_attachments): color texture formats in draw-buffer order
 * @n_attachments: number of color attachments, at least one
 *
 * Creates a 2D target with one texture per color attachment and shared
 * depth and stencil buffers. A #GthreeRawShaderMaterial can write to each
 * attachment through the corresponding GLSL fragment output location.
 * The renderer checks the attachment count and formats when selecting the target.
 *
 * Returns: (transfer full): the new render target
 */
GthreeRenderTarget *
gthree_render_target_new_with_color_attachments (int width,
                                                 int height,
                                                 const GthreeMemoryFormat *formats,
                                                 guint n_attachments)
{
  g_return_val_if_fail (formats != NULL, NULL);
  g_return_val_if_fail (n_attachments > 0, NULL);

  GthreeRenderTarget *target = gthree_render_target_new (width, height);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  gthree_render_target_set_color_texture_format (target, 0, formats[0]);
  for (guint i = 1; i < n_attachments; i++)
    g_ptr_array_add (priv->color_textures, create_render_target_texture (formats[i]));

  return target;
}

GthreeRenderTarget *
gthree_render_target_new_cube (int size)
{
  GthreeRenderTarget *target = g_object_new (GTHREE_TYPE_RENDER_TARGET, NULL);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  priv->width = size;
  priv->height = size;
  priv->is_cube = TRUE;

  graphene_rect_init (&priv->scissor, 0, 0, size, size);
  graphene_rect_init (&priv->viewport, 0, 0, size, size);

  gthree_texture_set_mapping (gthree_render_target_get_texture (target),
                              GTHREE_MAPPING_CUBE_REFLECTION);

  return target;
}

gboolean
gthree_render_target_get_is_cube (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->is_cube;
}

/**
 * gthree_render_target_clone:
 *
 * Returns: (transfer full):
 */
GthreeRenderTarget *
gthree_render_target_clone (GthreeRenderTarget *target)
{
  GthreeRenderTarget *clone;
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  GthreeRenderTargetPrivate *clone_priv;

  clone = priv->is_cube ? gthree_render_target_new_cube (priv->width)
                        : gthree_render_target_new (priv->width, priv->height);
  clone_priv = gthree_render_target_get_instance_private (clone);

  clone_priv->scissor = priv->scissor;
  clone_priv->scissor_test = priv->scissor_test;

  clone_priv->viewport = priv->viewport;
  clone_priv->depth_buffer = priv->depth_buffer;
  clone_priv->stencil_buffer = priv->stencil_buffer;
  clone_priv->samples = priv->samples;
  clone_priv->resolve_depth_buffer = priv->resolve_depth_buffer;
  clone_priv->resolve_stencil_buffer = priv->resolve_stencil_buffer;

  if (priv->depth_texture)
    clone_priv->depth_texture = g_object_ref (priv->depth_texture);

  for (guint i = 0; i < priv->color_textures->len; i++)
    {
      GthreeTexture *source = g_ptr_array_index (priv->color_textures, i);
      if (i > 0)
        g_ptr_array_add (clone_priv->color_textures,
                         create_render_target_texture (gthree_texture_get_memory_format (source)));
      gthree_texture_copy_settings (g_ptr_array_index (clone_priv->color_textures, i), source);
    }

  return clone;
}

/**
 * gthree_render_target_get_texture:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_render_target_get_texture (GthreeRenderTarget *target)
{
  return gthree_render_target_get_color_texture (target, 0);
}

guint
gthree_render_target_get_n_color_attachments (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->color_textures->len;
}

/**
 * gthree_render_target_get_color_texture:
 * @target: a render target
 * @attachment: zero-based color attachment index
 *
 * Returns: (transfer none) (nullable): the color texture, or %NULL if the index
 *   is out of range
 */
GthreeTexture *
gthree_render_target_get_color_texture (GthreeRenderTarget *target, guint attachment)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  if (attachment >= priv->color_textures->len)
    return NULL;
  return g_ptr_array_index (priv->color_textures, attachment);
}

/**
 * gthree_render_target_set_color_texture_format:
 * @target: a render target
 * @attachment: zero-based color attachment index
 * @format: the new color texture format
 *
 * Changing the format replaces the texture and invalidates target storage.
 */
void
gthree_render_target_set_color_texture_format (GthreeRenderTarget *target,
                                               guint attachment,
                                               GthreeMemoryFormat format)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  GthreeTexture *texture = gthree_render_target_get_color_texture (target, attachment);
  g_return_if_fail (texture != NULL);

  if (gthree_texture_get_memory_format (texture) == format)
    return;

  GthreeTexture *new_texture = create_render_target_texture (format);
  gthree_texture_set_mapping (new_texture, gthree_texture_get_mapping (texture));
  priv->configuration_version++;

#ifdef DEBUG_LABELS
  const char *name = gthree_texture_get_name (texture);
  if (name)
    gthree_texture_set_name (new_texture, name);
#endif

  g_ptr_array_index (priv->color_textures, attachment) = new_texture;
  g_object_unref (texture);
}

void
gthree_render_target_set_texture_format (GthreeRenderTarget *target, GthreeMemoryFormat format)
{
  gthree_render_target_set_color_texture_format (target, 0, format);
}

int
gthree_render_target_get_width (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->width;
}

int
gthree_render_target_get_height (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->height;
}

void
gthree_render_target_set_size (GthreeRenderTarget *target, int width, int height)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  if (priv->width != width || priv->height != height)
    priv->configuration_version++;
  priv->width = width;
  priv->height = height;

  graphene_rect_init (&priv->scissor, 0, 0, width, height);
  graphene_rect_init (&priv->viewport, 0, 0, width, height);
}

gboolean
gthree_render_target_get_depth_buffer (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->depth_buffer;
}

void
gthree_render_target_set_depth_buffer (GthreeRenderTarget *target, gboolean depth_buffer)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  depth_buffer = !!depth_buffer;
  if (priv->depth_buffer != depth_buffer)
    {
      priv->depth_buffer = depth_buffer;
      priv->configuration_version++;
    }
}

gboolean
gthree_render_target_get_stencil_buffer (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->stencil_buffer;
}

void
gthree_render_target_set_stencil_buffer (GthreeRenderTarget *target, gboolean stencil_buffer)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  stencil_buffer = !!stencil_buffer;
  if (priv->stencil_buffer != stencil_buffer)
    {
      priv->stencil_buffer = stencil_buffer;
      priv->configuration_version++;
    }
}

/**
 * gthree_render_target_get_depth_texture:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_render_target_get_depth_texture (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->depth_texture;
}

/**
 * gthree_render_target_set_depth_texture:
 * @target: a render target
 * @texture: (nullable): texture to receive the depth buffer
 *
 * Allocates 2D or cube depth storage matching the target. Depth textures use
 * level zero and do not generate mipmaps.
 */
void
gthree_render_target_set_depth_texture (GthreeRenderTarget *target, GthreeTexture *texture)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);

  if (texture)
    {
      GthreeFilter filter = gthree_texture_get_min_filter (texture);
      if (filter == GTHREE_FILTER_NEAREST_MIPMAP_NEAREST ||
          filter == GTHREE_FILTER_NEAREST_MIPMAP_LINEAR)
        gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
      else if (filter == GTHREE_FILTER_LINEAR_MIPMAP_NEAREST ||
               filter == GTHREE_FILTER_LINEAR_MIPMAP_LINEAR)
        gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR);
      gthree_texture_set_generate_mipmaps (texture, FALSE);
      gthree_texture_set_mapping (texture, priv->is_cube ? GTHREE_MAPPING_CUBE_REFLECTION
                                                         : GTHREE_MAPPING_UV);
    }
  if (g_set_object (&priv->depth_texture, texture))
    priv->configuration_version++;
}

/**
 * gthree_render_target_get_samples:
 * @target: a render target
 *
 * Returns: the requested sample count, or zero to disable MSAA
 */
int
gthree_render_target_get_samples (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->samples;
}

/**
 * gthree_render_target_set_samples:
 * @target: a render target
 * @samples: requested sample count, or zero to disable MSAA
 *
 * MSAA supports 2D targets, cubemap faces and allocated mip levels. The driver
 * selects a supported count for all color and depth formats, capped by its limits.
 * Unsupported multisample formats fall back to single-sample rendering.
 */
void
gthree_render_target_set_samples (GthreeRenderTarget *target, int samples)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  g_return_if_fail (samples >= 0);
  if (priv->samples != samples)
    {
      priv->samples = samples;
      priv->configuration_version++;
    }
}

static MultisampleBuffer *
find_multisample_buffer (GthreeRenderTargetRealizeData *data, int face, int level)
{
  if (data->multisample_buffers)
    for (guint i = 0; i < data->multisample_buffers->len; i++)
      {
        MultisampleBuffer *buffer = &g_array_index (data->multisample_buffers, MultisampleBuffer, i);
        if (buffer->face == face && buffer->level == level)
          return buffer;
      }
  return NULL;
}

/**
 * gthree_render_target_get_effective_samples:
 * @target: a render target
 * @renderer: the renderer owning the target storage
 *
 * Returns: the sample count for the last selected face and mip level, or zero
 *   when single-sampled or not realized
 */
int
gthree_render_target_get_effective_samples (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  if (!gthree_resource_is_realized_for (GTHREE_RESOURCE (target), renderer))
    return 0;
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  MultisampleBuffer *buffer = find_multisample_buffer (data, data->active_face, data->active_level);
  return data->configuration_version == priv->configuration_version && buffer ? buffer->samples : 0;
}

gboolean
gthree_render_target_get_resolve_depth_buffer (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->resolve_depth_buffer;
}

/**
 * gthree_render_target_set_resolve_depth_buffer:
 * @target: a render target
 * @resolve: whether to resolve depth after rendering, initially true
 *
 * Disabling depth resolves also disables stencil resolves, matching three.js.
 * Multisampled depth remains available for subsequent draws to this target.
 */
void
gthree_render_target_set_resolve_depth_buffer (GthreeRenderTarget *target, gboolean resolve)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  priv->resolve_depth_buffer = !!resolve;
}

gboolean
gthree_render_target_get_resolve_stencil_buffer (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->resolve_stencil_buffer;
}

/**
 * gthree_render_target_set_resolve_stencil_buffer:
 * @target: a render target
 * @resolve: whether to resolve stencil along with depth, initially true
 */
void
gthree_render_target_set_resolve_stencil_buffer (GthreeRenderTarget *target, gboolean resolve)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  priv->resolve_stencil_buffer = !!resolve;
}

static GLenum
depth_internal_format (GthreeRenderTargetPrivate *priv)
{
  return priv->stencil_buffer && !priv->depth_texture ? GL_DEPTH24_STENCIL8 : GL_DEPTH_COMPONENT24;
}

static void
setup_renderbuffer_storage (GthreeRenderTarget *render_target,
                            guint gl_renderbuffer,
                            int samples,
                            int level)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (render_target);
  GLenum format = depth_internal_format (priv);
  glBindRenderbuffer (GL_RENDERBUFFER, gl_renderbuffer);
  if (samples > 0)
    glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, format, MAX (1, priv->width >> level),
                                      MAX (1, priv->height >> level));
  else
    glRenderbufferStorage (GL_RENDERBUFFER, format, MAX (1, priv->width >> level),
                           MAX (1, priv->height >> level));
  glFramebufferRenderbuffer (GL_FRAMEBUFFER,
                             format == GL_DEPTH24_STENCIL8 ? GL_DEPTH_STENCIL_ATTACHMENT
                                                          : GL_DEPTH_ATTACHMENT,
                             GL_RENDERBUFFER, gl_renderbuffer);
  glBindRenderbuffer (GL_RENDERBUFFER, 0);
}

static int
select_samples (GthreeRenderTargetPrivate *priv, const GLenum *color_formats)
{
  GLint maximum;
  glGetIntegerv (GL_MAX_SAMPLES, &maximum);
  int requested = MIN (priv->samples, maximum);
  if (!requested || (epoxy_is_desktop_gl () && epoxy_gl_version () < 42 &&
                     !epoxy_has_gl_extension ("GL_ARB_internalformat_query")))
    return requested;

  GLint color_count = 0;
  glGetInternalformativ (GL_RENDERBUFFER, color_formats[0], GL_NUM_SAMPLE_COUNTS, 1, &color_count);
  g_autofree GLint *color_samples = g_new (GLint, color_count);
  if (color_count)
    glGetInternalformativ (GL_RENDERBUFFER, color_formats[0], GL_SAMPLES, color_count,
                           color_samples);

  guint n_colors = priv->color_textures->len;
  guint n_formats = n_colors + (priv->depth_buffer ? 1 : 0);
  for (guint i = 1; i < n_formats && color_count > 0; i++)
    {
      GLenum format = i < n_colors ? color_formats[i] : depth_internal_format (priv);
      if (format == color_formats[0])
        continue;
      GLint count = 0;
      glGetInternalformativ (GL_RENDERBUFFER, format, GL_NUM_SAMPLE_COUNTS, 1, &count);
      g_autofree GLint *samples = g_new (GLint, count);
      if (count)
        glGetInternalformativ (GL_RENDERBUFFER, format, GL_SAMPLES, count, samples);
      int common = 0;
      for (int j = 0; j < color_count; j++)
        for (int k = 0; k < count; k++)
          if (color_samples[j] == samples[k])
            {
              color_samples[common++] = color_samples[j];
              break;
            }
      color_count = common;
    }
  int best = 0, smallest = G_MAXINT;
  for (int i = 0; i < color_count; i++)
    if (color_samples[i] > 0 && color_samples[i] <= maximum)
      {
        smallest = MIN (smallest, color_samples[i]);
        if (color_samples[i] <= requested)
          best = MAX (best, color_samples[i]);
      }
  return best ? best : (smallest == G_MAXINT ? 0 : smallest);
}

static void
set_draw_buffers (guint n_colors, int attachment)
{
  GLenum *buffers = g_newa (GLenum, n_colors);
  for (guint i = 0; i < n_colors; i++)
    buffers[i] = attachment < 0 || i == (guint) attachment ? GL_COLOR_ATTACHMENT0 + i : GL_NONE;
  glDrawBuffers (n_colors, buffers);
}

static gboolean
setup_multisample (GthreeRenderTarget *target,
                   GthreeRenderTargetRealizeData *data,
                   int face,
                   int level,
                   GError **error)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  guint n_colors = priv->color_textures->len;
  GLenum *color_formats = g_newa (GLenum, n_colors);
  for (guint i = 0; i < n_colors; i++)
    {
      GthreeTexture *texture = g_ptr_array_index (priv->color_textures, i);
      GthreeGLFormatInfo info;
      gthree_memory_format_to_gl (gthree_texture_get_memory_format (texture), &info);
      color_formats[i] = info.gl_internal_format;
    }
  int samples = select_samples (priv, color_formats);
  GLenum query_error = take_gl_error ();
  if (query_error != GL_NO_ERROR)
    {
      g_set_error (error, GTHREE_RENDERER_ERROR,
                   query_error == GL_OUT_OF_MEMORY ? GTHREE_RENDERER_ERROR_ALLOCATION
                                                    : GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                   "Unable to query multisample render target formats (GL error 0x%x)", query_error);
      return FALSE;
    }
  MultisampleBuffer buffer = { .face = face, .level = level };
  g_autofree guint *colorbuffers = samples > 0 ? g_new0 (guint, n_colors) : NULL;
  while (samples > 0)
    {
      glGenFramebuffers (1, &buffer.framebuffer);
      glBindFramebuffer (GL_FRAMEBUFFER, buffer.framebuffer);
      glGenRenderbuffers (n_colors, colorbuffers);
      for (guint i = 0; i < n_colors; i++)
        {
          glBindRenderbuffer (GL_RENDERBUFFER, colorbuffers[i]);
          glRenderbufferStorageMultisample (GL_RENDERBUFFER, samples, color_formats[i],
                                            MAX (1, priv->width >> level),
                                            MAX (1, priv->height >> level));
          glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, GL_RENDERBUFFER,
                                     colorbuffers[i]);
        }
      glGetRenderbufferParameteriv (GL_RENDERBUFFER, GL_RENDERBUFFER_SAMPLES, &buffer.samples);
      if (n_colors > 1)
        set_draw_buffers (n_colors, -1);
      if (priv->depth_buffer)
        {
          glGenRenderbuffers (1, &buffer.depthbuffer);
          setup_renderbuffer_storage (target, buffer.depthbuffer, samples, level);
        }
      glBindRenderbuffer (GL_RENDERBUFFER, 0);
      GLenum status = glCheckFramebufferStatus (GL_FRAMEBUFFER);
      GLenum gl_error = take_gl_error ();
      if (status == GL_FRAMEBUFFER_COMPLETE && gl_error == GL_NO_ERROR)
        {
          buffer.colorbuffers = g_steal_pointer (&colorbuffers);
          break;
        }
      glDeleteFramebuffers (1, &buffer.framebuffer);
      glDeleteRenderbuffers (n_colors, colorbuffers);
      glDeleteRenderbuffers (1, &buffer.depthbuffer);
      memset (colorbuffers, 0, n_colors * sizeof (guint));
      buffer.framebuffer = 0;
      buffer.depthbuffer = 0;
      buffer.samples = 0;
      if (gl_error == GL_OUT_OF_MEMORY)
        {
          g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_ALLOCATION,
                               "Unable to allocate multisample render target");
          return FALSE;
        }
      samples--;
    }
  if (!data->multisample_buffers)
    data->multisample_buffers = g_array_new (FALSE, FALSE, sizeof (MultisampleBuffer));
  g_array_append_val (data->multisample_buffers, buffer);
  return TRUE;
}

static gboolean
storage_is_current (GthreeRenderTargetPrivate *priv,
                    GthreeRenderTargetRealizeData *data,
                    GthreeRenderer *renderer)
{
  if (data->configuration_version != priv->configuration_version ||
      data->color_allocations == NULL ||
      (priv->depth_texture &&
       data->depth_allocation !=
           gthree_resource_get_allocation_id (GTHREE_RESOURCE (priv->depth_texture), renderer)))
    return FALSE;

  for (guint i = 0; i < priv->color_textures->len; i++)
    if (data->color_allocations[i] !=
        gthree_resource_get_allocation_id (g_ptr_array_index (priv->color_textures, i), renderer))
      return FALSE;

  return TRUE;
}

void
gthree_render_target_mark_changed (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  MultisampleBuffer *buffer = find_multisample_buffer (data, data->active_face, data->active_level);
  if (buffer)
    buffer->needs_resolve = buffer->samples > 0;
}

gboolean
gthree_render_target_resolve (GthreeRenderTarget *target, GthreeRenderer *renderer, GError **error)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  MultisampleBuffer *buffer = find_multisample_buffer (data, data->active_face, data->active_level);
  if (!buffer || !buffer->needs_resolve || !storage_is_current (priv, data, renderer))
    return TRUE;
  GLint read_framebuffer, draw_framebuffer;
  glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &read_framebuffer);
  glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &draw_framebuffer);
  gboolean scissor = glIsEnabled (GL_SCISSOR_TEST);
  glDisable (GL_SCISSOR_TEST);
  glBindFramebuffer (GL_READ_FRAMEBUFFER, buffer->framebuffer);
  glBindFramebuffer (GL_DRAW_FRAMEBUFFER,
                     priv->is_cube ? data->gl_cube_framebuffers[buffer->face] : data->gl_framebuffer);
  GLbitfield mask = GL_COLOR_BUFFER_BIT;
  if (priv->depth_buffer && priv->resolve_depth_buffer)
    {
      mask |= GL_DEPTH_BUFFER_BIT;
      if (priv->stencil_buffer && !priv->depth_texture && priv->resolve_stencil_buffer)
        mask |= GL_STENCIL_BUFFER_BIT;
    }
  int width = MAX (1, priv->width >> buffer->level);
  int height = MAX (1, priv->height >> buffer->level);
  guint n_colors = priv->color_textures->len;
  if (n_colors == 1)
    glBlitFramebuffer (0, 0, width, height, 0, 0, width, height, mask, GL_NEAREST);
  else
    {
      for (guint i = 0; i < n_colors; i++)
        {
          glReadBuffer (GL_COLOR_ATTACHMENT0 + i);
          set_draw_buffers (n_colors, i);
          glBlitFramebuffer (0, 0, width, height, 0, 0, width, height, mask, GL_NEAREST);
          mask = GL_COLOR_BUFFER_BIT;
        }
      glReadBuffer (GL_COLOR_ATTACHMENT0);
      set_draw_buffers (n_colors, -1);
    }
  GLenum gl_error = take_gl_error ();
  glBindFramebuffer (GL_READ_FRAMEBUFFER, read_framebuffer);
  glBindFramebuffer (GL_DRAW_FRAMEBUFFER, draw_framebuffer);
  if (scissor)
    glEnable (GL_SCISSOR_TEST);
  if (gl_error != GL_NO_ERROR)
    {
      g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                   "Unable to resolve multisample render target (GL error 0x%x)", gl_error);
      return FALSE;
    }
  buffer->needs_resolve = FALSE;
  return TRUE;
}

// Setup GL resources for a non-texture depth buffer
static void
setup_depth_renderbuffer (GthreeRenderTarget *render_target,
                          GthreeRenderTargetRealizeData *data,
                          GthreeRenderer *renderer)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (render_target);

  if (priv->depth_texture)
    {
      GLenum target = priv->is_cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
      gthree_texture_bind (priv->depth_texture, renderer, -1, target);
      gthree_texture_set_dimensions (priv->depth_texture, priv->width, priv->height);

      glTexParameteri (target, GL_TEXTURE_COMPARE_MODE,
                       gthree_texture_get_depth_compare (priv->depth_texture)
                           ? GL_COMPARE_REF_TO_TEXTURE
                           : GL_NONE);
      glTexParameteri (target, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
      gthree_texture_set_parameters (target, priv->depth_texture);
      if (priv->is_cube)
        glTexParameteri (target, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);

      for (int face = 0; face < (priv->is_cube ? 6 : 1); face++)
        {
          GLenum face_target = priv->is_cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : target;
          glTexImage2D (face_target, 0, GL_DEPTH_COMPONENT24, priv->width, priv->height, 0,
                        GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
          glBindFramebuffer (GL_FRAMEBUFFER, priv->is_cube ? data->gl_cube_framebuffers[face]
                                                           : data->gl_framebuffer);
          glFramebufferTexture2D (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, face_target,
                                  gthree_texture_get_gl_texture (priv->depth_texture, renderer), 0);
        }
    }
  else
    {
      if (priv->is_cube)
        {
          int i;
          for (i = 0; i < 6; i++)
            {
              glBindFramebuffer (GL_FRAMEBUFFER, data->gl_cube_framebuffers[i]);
              glGenRenderbuffers (1, &data->gl_cube_depthbuffers[i]);
              setup_renderbuffer_storage (render_target, data->gl_cube_depthbuffers[i], 0, 0);
#ifdef DEBUG_LABELS
              {
                g_autofree char *label =
                    g_strdup_printf ("rendertarget.%d.RB.cube_depth.%d", priv->instance_id, i);
                gthree_debug_label (GL_RENDERBUFFER, data->gl_cube_depthbuffers[i], label);
              }
#endif
            }
        }
      else
        {
          glBindFramebuffer (GL_FRAMEBUFFER, data->gl_framebuffer);
          glGenRenderbuffers (1, &data->gl_depthbuffer);
          setup_renderbuffer_storage (render_target, data->gl_depthbuffer, 0, 0);
#ifdef DEBUG_LABELS
          {
            g_autofree char *label =
                g_strdup_printf ("rendertarget.%d.RB.depth", priv->instance_id);
            gthree_debug_label (GL_RENDERBUFFER, data->gl_depthbuffer, label);
          }
#endif
        }
    }

  glBindFramebuffer (GL_FRAMEBUFFER, 0);
}

guint
gthree_render_target_get_gl_framebuffer (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  return data->gl_framebuffer;
}

guint
gthree_render_target_get_gl_draw_framebuffer (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  MultisampleBuffer *buffer = find_multisample_buffer (data, data->active_face, data->active_level);
  if (buffer && buffer->framebuffer)
    return buffer->framebuffer;
  return priv->is_cube ? data->gl_cube_framebuffers[data->active_face] : data->gl_framebuffer;
}

guint
gthree_render_target_get_gl_framebuffer_for_face (GthreeRenderTarget *target,
                                                  GthreeRenderer *renderer,
                                                  int face)
{
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  g_return_val_if_fail (face >= 0 && face < 6, 0);
  return data->gl_cube_framebuffers[face];
}

const graphene_rect_t *
gthree_render_target_get_viewport (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return &priv->viewport;
}

void
gthree_render_target_set_viewport (GthreeRenderTarget *target,
                                   float x,
                                   float y,
                                   float width,
                                   float height)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  graphene_rect_init (&priv->viewport, x, y, width, height);
}

const graphene_rect_t *
gthree_render_target_get_scissor (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return &priv->scissor;
}

void
gthree_render_target_set_scissor (GthreeRenderTarget *target,
                                  float x,
                                  float y,
                                  float width,
                                  float height)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  graphene_rect_init (&priv->scissor, x, y, width, height);
}

gboolean
gthree_render_target_get_scissor_test (GthreeRenderTarget *target)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  return priv->scissor_test;
}

void
gthree_render_target_set_scissor_test (GthreeRenderTarget *target, gboolean scissor_test)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  priv->scissor_test = scissor_test;
}

static gboolean
texture_needs_generate_mipmaps (GthreeTexture *texture)
{
  GthreeFilter min_filter = gthree_texture_get_min_filter (texture);

  return gthree_texture_get_generate_mipmaps (texture) && min_filter != GTHREE_FILTER_NEAREST &&
         min_filter != GTHREE_FILTER_LINEAR;
}

static void
generate_mipmap (guint target, GthreeTexture *texture, int width, int height)
{
  glGenerateMipmap (target);
  gthree_texture_set_max_mip_level (texture, log2 (MAX (width, height)));
}

static void
allocate_mipmaps (guint target, GthreeTexture *texture, int width, int height)
{
  int levels = gthree_texture_get_mip_levels (texture);

  if (levels > 0)
    {
      GthreeGLFormatInfo info;
      gthree_memory_format_to_gl (gthree_texture_get_memory_format (texture), &info);
      for (int face = 0; face < (target == GL_TEXTURE_CUBE_MAP ? 6 : 1); face++)
        for (int level = 1; level < levels; level++)
          glTexImage2D (target == GL_TEXTURE_CUBE_MAP ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face
                                                      : GL_TEXTURE_2D,
                        level, info.gl_internal_format, MAX (1, width >> level),
                        MAX (1, height >> level), 0, info.gl_format, info.gl_type, NULL);
      glTexParameteri (target, GL_TEXTURE_MAX_LEVEL, levels - 1);
      gthree_texture_set_max_mip_level (texture, levels - 1);
    }
  else if (texture_needs_generate_mipmaps (texture))
    generate_mipmap (target, texture, width, height);
}

static void
update_mipmaps (GthreeRenderTarget *target, GthreeRenderer *renderer, gboolean automatic)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  guint gl_target = priv->is_cube ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;

  for (guint i = 0; i < priv->color_textures->len; i++)
    {
      GthreeTexture *texture = g_ptr_array_index (priv->color_textures, i);
      if (texture_needs_generate_mipmaps (texture) &&
          (!automatic || gthree_texture_get_mipmaps_auto_update (texture)))
        {
          gthree_texture_bind (texture, renderer, -1, gl_target);
          generate_mipmap (gl_target, texture, priv->width, priv->height);
          glBindTexture (gl_target, 0);
        }
    }
}

void
gthree_render_target_update_mipmap_auto (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  update_mipmaps (target, renderer, TRUE);
}

/**
 * gthree_render_target_update_mipmap:
 * @target: a #GthreeRenderTarget already realized for @renderer
 * @renderer: the renderer with its context current
 *
 * Regenerates mipmaps for each color texture that enables mipmap generation and
 * uses a mipmap minification filter, regardless of gthree_texture_get_mipmaps_auto_update().
 */
void
gthree_render_target_update_mipmap (GthreeRenderTarget *target, GthreeRenderer *renderer)
{
  g_return_if_fail (gthree_renderer_is_active (renderer));

  if (gthree_render_target_resolve (target, renderer, NULL))
    update_mipmaps (target, renderer, FALSE);
}

gboolean
gthree_render_target_realize (GthreeRenderTarget *target, GthreeRenderer *renderer, GError **error)
{
  g_return_val_if_fail (gthree_renderer_is_active (renderer), FALSE);
  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);

  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  guint n_colors = priv->color_textures->len;

  if (data->parent.realized_for && storage_is_current (priv, data, renderer))
    return TRUE;

  if (priv->width <= 0 || priv->height <= 0 || (priv->is_cube && priv->width != priv->height))
    {
      g_set_error_literal (
          error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
          "Render target requires positive dimensions; cube targets must be square");
      return FALSE;
    }

  if (n_colors > 1)
    {
      GLint max_attachments, max_draw_buffers;
      glGetIntegerv (GL_MAX_COLOR_ATTACHMENTS, &max_attachments);
      glGetIntegerv (GL_MAX_DRAW_BUFFERS, &max_draw_buffers);
      if (n_colors > (guint) MIN (max_attachments, max_draw_buffers))
        {
          g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                       "Render target requests %u color attachments, but this context supports %d",
                       n_colors, MIN (max_attachments, max_draw_buffers));
          return FALSE;
        }
    }

  gthree_resource_unrealize (GTHREE_RESOURCE (target), renderer);
  gthree_resource_set_realized_for (GTHREE_RESOURCE (target), renderer);

  if (priv->is_cube)
    {
      int i;
      GthreeGLFormatInfo gl_info;
      GthreeTexture *texture = gthree_render_target_get_texture (target);

      glGenFramebuffers (6, data->gl_cube_framebuffers);

      gthree_texture_set_dimensions (texture, priv->width, priv->height);
      gthree_texture_bind (texture, renderer, -1, GL_TEXTURE_CUBE_MAP);
      gthree_texture_set_parameters (GL_TEXTURE_CUBE_MAP, texture);

      gthree_memory_format_to_gl (gthree_texture_get_memory_format (texture), &gl_info);

      for (i = 0; i < 6; i++)
        {
          glTexImage2D (GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, gl_info.gl_internal_format,
                        priv->width, priv->height, 0, gl_info.gl_format, gl_info.gl_type, NULL);
          glBindFramebuffer (GL_FRAMEBUFFER, data->gl_cube_framebuffers[i]);
          glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                  GL_TEXTURE_CUBE_MAP_POSITIVE_X + i,
                                  gthree_texture_get_gl_texture (texture, renderer), 0);
        }

      allocate_mipmaps (GL_TEXTURE_CUBE_MAP, texture, priv->width, priv->height);

      glBindTexture (GL_TEXTURE_CUBE_MAP, 0);
      glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }
  else
    {
      glGenFramebuffers (1, &data->gl_framebuffer);

      for (guint i = 0; i < n_colors; i++)
        {
          GthreeTexture *texture = g_ptr_array_index (priv->color_textures, i);
          gthree_texture_set_dimensions (texture, priv->width, priv->height);
          gthree_texture_bind (texture, renderer, -1, GL_TEXTURE_2D);
          gthree_texture_set_parameters (GL_TEXTURE_2D, texture);
          gthree_texture_setup_framebuffer (texture, renderer, priv->width, priv->height,
                                            data->gl_framebuffer, GL_COLOR_ATTACHMENT0 + i,
                                            GL_TEXTURE_2D);
          allocate_mipmaps (GL_TEXTURE_2D, texture, priv->width, priv->height);
        }
      glBindTexture (GL_TEXTURE_2D, 0);
    }

  if (priv->depth_buffer)
    setup_depth_renderbuffer (target, data, renderer);

  GLenum status = GL_FRAMEBUFFER_COMPLETE;
  for (int face = 0; face < (priv->is_cube ? 6 : 1); face++)
    {
      GLuint framebuffer = priv->is_cube ? data->gl_cube_framebuffers[face] : data->gl_framebuffer;
      glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
      if (n_colors > 1)
        set_draw_buffers (n_colors, -1);
#ifdef DEBUG_LABELS
      g_autofree char *label =
          priv->is_cube ? g_strdup_printf ("rendertarget.%d.FB.cube.%d", priv->instance_id, face)
                        : g_strdup_printf ("rendertarget.%d.FB", priv->instance_id);
      gthree_debug_label (GL_FRAMEBUFFER, framebuffer, label);
#endif
      status = glCheckFramebufferStatus (GL_FRAMEBUFFER);
      data->attachment_levels[face] = 0;
      if (status != GL_FRAMEBUFFER_COMPLETE)
        break;
    }
  GLenum gl_error = take_gl_error ();
  if (status != GL_FRAMEBUFFER_COMPLETE || gl_error != GL_NO_ERROR)
    {
      g_set_error (error, GTHREE_RENDERER_ERROR,
                   gl_error == GL_OUT_OF_MEMORY ? GTHREE_RENDERER_ERROR_ALLOCATION
                                                : GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                   "Unable to realize render target (framebuffer 0x%x, GL error 0x%x)", status,
                   gl_error);
      gthree_resource_unrealize (GTHREE_RESOURCE (target), renderer);
      return FALSE;
    }

  data->color_allocations = g_new (guint64, n_colors);
  for (guint i = 0; i < n_colors; i++)
    {
      GthreeTexture *texture = g_ptr_array_index (priv->color_textures, i);
      gthree_texture_mark_image_changed (texture, renderer);
      data->color_allocations[i] =
          gthree_resource_get_allocation_id (GTHREE_RESOURCE (texture), renderer);
    }
  data->configuration_version = priv->configuration_version;
  data->depth_allocation =
      priv->depth_texture
          ? gthree_resource_get_allocation_id (GTHREE_RESOURCE (priv->depth_texture), renderer)
          : 0;

  return TRUE;
}

gboolean
gthree_render_target_prepare (GthreeRenderTarget *target,
                              GthreeRenderer *renderer,
                              int face,
                              int level,
                              GError **error)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  if (face < 0 || face >= (priv->is_cube ? 6 : 1) || level < 0 || level > 30 ||
      (level > 0 && priv->depth_texture))
    {
      g_set_error_literal (
          error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
          "Invalid render target face or mip level; depth textures require level zero");
      return FALSE;
    }
  if (!gthree_render_target_realize (target, renderer, error))
    return FALSE;
  for (guint i = 0; i < priv->color_textures->len; i++)
    if (level > gthree_texture_get_max_mip_level (g_ptr_array_index (priv->color_textures, i)))
      {
        g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                     "Mip level %d is not allocated for color attachment %u", level, i);
        return FALSE;
      }
  GthreeRenderTargetRealizeData *data =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  if ((data->active_face != face || data->active_level != level) &&
      !gthree_render_target_resolve (target, renderer, error))
    return FALSE;
  if (data->attachment_levels[face] != level)
    {
      glBindFramebuffer (GL_FRAMEBUFFER,
                         priv->is_cube ? data->gl_cube_framebuffers[face] : data->gl_framebuffer);
      GLenum texture_target = priv->is_cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : GL_TEXTURE_2D;
      for (guint i = 0; i < priv->color_textures->len; i++)
        {
          GthreeTexture *texture = g_ptr_array_index (priv->color_textures, i);
          glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + i, texture_target,
                                  gthree_texture_get_gl_texture (texture, renderer), level);
        }
      if (priv->depth_buffer)
        setup_renderbuffer_storage (
            target, priv->is_cube ? data->gl_cube_depthbuffers[face] : data->gl_depthbuffer, 0,
            level);
      GLenum status = glCheckFramebufferStatus (GL_FRAMEBUFFER);
      GLenum gl_error = take_gl_error ();
      if (status != GL_FRAMEBUFFER_COMPLETE || gl_error != GL_NO_ERROR)
        {
          g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER,
                       "Unable to attach mip level %d (framebuffer 0x%x, GL error 0x%x)", level,
                       status, gl_error);
          gthree_resource_unrealize (GTHREE_RESOURCE (target), renderer);
          return FALSE;
        }
      data->attachment_levels[face] = level;
    }
  if (priv->samples > 0 && !find_multisample_buffer (data, face, level) &&
      !setup_multisample (target, data, face, level, error))
    return FALSE;
  data->active_face = face;
  data->active_level = level;
  return TRUE;
}

/**
 * gthree_render_target_read_color_pixels:
 * @target: a target with current storage realized by @renderer
 * @renderer: an active renderer with its context current
 * @attachment: zero-based color attachment index
 * @face: cube face 0..5, or zero for 2D targets
 * @level: allocated mip level
 * @area: (nullable): region in mip pixels, measured from the lower left; %NULL for the whole mip
 * @format: output format: R8G8B8A8 bytes or R32G32B32A32_FLOAT native floats
 * @data: (array length=size): caller-allocated writable destination bytes
 * @size: (in): destination capacity in bytes
 * @stride: bytes per row, or zero for tightly packed rows
 * @flip_y: whether to return the top row first
 * @error: return location for a validation or GL failure
 *
 * Reads color values without color-space conversion or premultiplication.
 * The GL implementation must support the requested read format for this
 * attachment. Row padding is untouched. Restores read/draw framebuffer bindings,
 * pixel-pack state and the pack buffer, and preserves the selected render target
 * and its attachments. Does not allocate target image storage or generate mips.
 * On failure the destination may contain partial output.
 *
 * Returns: whether the download succeeded
 */
gboolean
gthree_render_target_read_color_pixels (GthreeRenderTarget *target,
                                        GthreeRenderer *renderer,
                                        guint attachment,
                                        int face,
                                        int level,
                                        const cairo_rectangle_int_t *area,
                                        GthreeMemoryFormat format,
                                        guint8 *data,
                                        gsize size,
                                        gsize stride,
                                        gboolean flip_y,
                                        GError **error)
{
  GthreeRenderTargetPrivate *priv = gthree_render_target_get_instance_private (target);
  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);
  if (!gthree_renderer_is_active (renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE,
                           "The renderer has been unrealized");
      return FALSE;
    }
  GthreeTexture *texture = gthree_render_target_get_color_texture (target, attachment);
  if (!texture || face < 0 || face >= (priv->is_cube ? 6 : 1) || level < 0 || level > 30 ||
      level > gthree_texture_get_max_mip_level (texture) || priv->width <= 0 || priv->height <= 0 ||
      (format != GTHREE_MEMORY_FORMAT_R8G8B8A8 &&
       format != GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT))
    {
      g_set_error_literal (
          error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
          "Invalid readback attachment, face, mip level, dimensions or output format");
      return FALSE;
    }
  int width = MAX (1, priv->width >> level);
  int height = MAX (1, priv->height >> level);
  cairo_rectangle_int_t full = { 0, 0, width, height };
  if (!area)
    area = &full;
  if (area->x < 0 || area->y < 0 || area->width <= 0 || area->height <= 0 || area->x > width ||
      area->width > width - area->x || area->y > height || area->height > height - area->y)
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
                           "Readback region lies outside the requested mip level");
      return FALSE;
    }
  gsize pixel_size = format == GTHREE_MEMORY_FORMAT_R8G8B8A8 ? 4 : 4 * sizeof (float);
  if ((gsize) area->width > G_MAXSIZE / pixel_size)
    goto invalid_buffer;
  gsize row_bytes = area->width * pixel_size;
  if (stride == 0)
    stride = row_bytes;
  if (!data || stride < row_bytes ||
      (gsize) (area->height - 1) > (G_MAXSIZE - row_bytes) / stride ||
      size < (area->height - 1) * stride + row_bytes)
    goto invalid_buffer;

  if (!gthree_resource_is_realized_for (GTHREE_RESOURCE (target), renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
                           "Render target has no realized image storage for this renderer");
      return FALSE;
    }
  GthreeRenderTargetRealizeData *realized =
      gthree_resource_get_data_for (GTHREE_RESOURCE (target), renderer);
  if (!storage_is_current (priv, realized, renderer))
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
                           "Render target storage is no longer current");
      return FALSE;
    }

  if (!gthree_render_target_resolve (target, renderer, error))
    return FALSE;

  GLint previous_read_framebuffer, pack_buffer, alignment, row_length, skip_pixels, skip_rows;
  glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &previous_read_framebuffer);
  glGetIntegerv (GL_PIXEL_PACK_BUFFER_BINDING, &pack_buffer);
  glGetIntegerv (GL_PACK_ALIGNMENT, &alignment);
  glGetIntegerv (GL_PACK_ROW_LENGTH, &row_length);
  glGetIntegerv (GL_PACK_SKIP_PIXELS, &skip_pixels);
  glGetIntegerv (GL_PACK_SKIP_ROWS, &skip_rows);
  GLint swap_bytes = 0;
  if (epoxy_is_desktop_gl ())
    {
      glGetIntegerv (GL_PACK_SWAP_BYTES, &swap_bytes);
      glPixelStorei (GL_PACK_SWAP_BYTES, GL_FALSE);
    }
  if (!realized->gl_read_framebuffer)
    glGenFramebuffers (1, &realized->gl_read_framebuffer);
  GLenum status = GL_FRAMEBUFFER_UNDEFINED;
  if (realized->gl_read_framebuffer)
    {
      glBindFramebuffer (GL_READ_FRAMEBUFFER, realized->gl_read_framebuffer);
      glFramebufferTexture2D (GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              priv->is_cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + face : GL_TEXTURE_2D,
                              gthree_texture_get_gl_texture (texture, renderer), level);
      status = glCheckFramebufferStatus (GL_READ_FRAMEBUFFER);
    }
  glBindBuffer (GL_PIXEL_PACK_BUFFER, 0);
  glPixelStorei (GL_PACK_ALIGNMENT, 1);
  glPixelStorei (GL_PACK_SKIP_PIXELS, 0);
  glPixelStorei (GL_PACK_SKIP_ROWS, 0);
  gboolean whole_rows = stride % pixel_size == 0 && stride / pixel_size <= G_MAXINT;
  glPixelStorei (GL_PACK_ROW_LENGTH, whole_rows ? stride / pixel_size : 0);
  GLenum type = format == GTHREE_MEMORY_FORMAT_R8G8B8A8 ? GL_UNSIGNED_BYTE : GL_FLOAT;
  if (status == GL_FRAMEBUFFER_COMPLETE)
    {
      if (whole_rows)
        glReadPixels (area->x, area->y, area->width, area->height, GL_RGBA, type, data);
      else
        for (int y = 0; y < area->height; y++)
          glReadPixels (area->x, area->y + y, area->width, 1, GL_RGBA, type, data + y * stride);
    }
  GLenum gl_error = take_gl_error ();
  glPixelStorei (GL_PACK_ALIGNMENT, alignment);
  glPixelStorei (GL_PACK_ROW_LENGTH, row_length);
  glPixelStorei (GL_PACK_SKIP_PIXELS, skip_pixels);
  glPixelStorei (GL_PACK_SKIP_ROWS, skip_rows);
  if (epoxy_is_desktop_gl ())
    glPixelStorei (GL_PACK_SWAP_BYTES, swap_bytes);
  glBindBuffer (GL_PIXEL_PACK_BUFFER, pack_buffer);
  glBindFramebuffer (GL_READ_FRAMEBUFFER, previous_read_framebuffer);
  if (status != GL_FRAMEBUFFER_COMPLETE || gl_error != GL_NO_ERROR)
    {
      g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
                   "Unable to read target pixels (framebuffer 0x%x, GL error 0x%x)", status,
                   gl_error);
      return FALSE;
    }
  if (flip_y)
    {
      g_autofree guint8 *row = g_malloc (row_bytes);
      for (int y = 0; y < area->height / 2; y++)
        {
          guint8 *top = data + y * stride;
          guint8 *bottom = data + (area->height - 1 - y) * stride;
          memcpy (row, top, row_bytes);
          memcpy (top, bottom, row_bytes);
          memcpy (bottom, row, row_bytes);
        }
    }
  return TRUE;

invalid_buffer:
  g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK,
                       "Readback buffer capacity or row stride is insufficient");
  return FALSE;
}

/**
 * gthree_render_target_read_pixels:
 * @target: a target with current storage realized by @renderer
 * @renderer: an active renderer with its context current
 * @face: cube face 0..5, or zero for 2D targets
 * @level: allocated mip level
 * @area: (nullable): region in mip pixels, measured from the lower left; %NULL for the whole mip
 * @format: output format: R8G8B8A8 bytes or R32G32B32A32_FLOAT native floats
 * @data: (array length=size): caller-allocated writable destination bytes
 * @size: (in): destination capacity in bytes
 * @stride: bytes per row, or zero for tightly packed rows
 * @flip_y: whether to return the top row first
 * @error: return location for a validation or GL failure
 *
 * Reads color attachment zero using gthree_render_target_read_color_pixels().
 *
 * Returns: whether the download succeeded
 */
gboolean
gthree_render_target_read_pixels (GthreeRenderTarget *target,
                                  GthreeRenderer *renderer,
                                  int face,
                                  int level,
                                  const cairo_rectangle_int_t *area,
                                  GthreeMemoryFormat format,
                                  guint8 *data,
                                  gsize size,
                                  gsize stride,
                                  gboolean flip_y,
                                  GError **error)
{
  return gthree_render_target_read_color_pixels (target, renderer, 0, face, level, area, format,
                                                 data, size, stride, flip_y, error);
}
