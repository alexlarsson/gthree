#include <math.h>

#include "gthreeeffectcomposer.h"
#include "gthreerenderer.h"

/**
 * GthreeEffectComposer:
 *
 * Runs an ordered sequence of rendering and post-processing passes. Start with a pass that
 * draws the scene, then add passes that consume or modify its image. The composer supplies
 * the intermediate render targets and can send the completed image to the default
 * framebuffer.
 */

typedef struct {
  GthreeRenderTarget *render_target1;
  GthreeRenderTarget *render_target2;

  GthreeRenderTarget *write_buffer;
  GthreeRenderTarget *read_buffer;

  gboolean render_to_screen;
  GPtrArray *passes;

  int width;
  int height;
  int pixel_ratio;
  gboolean size_set;
  gboolean follows_renderer;
  int samples;

  GthreePass *copy_pass;

} GthreeEffectComposerPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeEffectComposer, gthree_effect_composer, G_TYPE_OBJECT)

static void resize_buffers (GthreeEffectComposer *composer);

static void
gthree_effect_composer_init (GthreeEffectComposer *composer)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);

  priv->passes = g_ptr_array_new_with_free_func (g_object_unref);
  priv->render_to_screen = TRUE;
  priv->pixel_ratio = 1;

  g_autoptr(GthreeShader) shader = gthree_clone_shader_from_library ("copy");
  priv->copy_pass = gthree_shader_pass_new (shader, NULL);
}

static void
gthree_effect_composer_finalize (GObject *obj)
{
  GthreeEffectComposer *composer = GTHREE_EFFECT_COMPOSER (obj);
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);

  if (priv->render_target1)
    g_object_unref (priv->render_target1);

  if (priv->render_target2)
    g_object_unref (priv->render_target2);

  g_ptr_array_unref (priv->passes);
  g_object_unref (priv->copy_pass);

  G_OBJECT_CLASS (gthree_effect_composer_parent_class)->finalize (obj);
}

static void
gthree_effect_composer_class_init (GthreeEffectComposerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_effect_composer_finalize;
}

/**
 * gthree_effect_composer_new:
 *
 * Creates a composer with an empty list of passes and final onscreen output enabled.
 *
 * Returns: (transfer full): a new #GthreeEffectComposer
 */
GthreeEffectComposer *
gthree_effect_composer_new (void)
{
  GthreeEffectComposer *composer = g_object_new (GTHREE_TYPE_EFFECT_COMPOSER, NULL);

  return composer;
}

int
gthree_effect_composer_get_samples (GthreeEffectComposer *composer)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  return priv->samples;
}

/**
 * gthree_effect_composer_set_samples:
 * @composer: an effect composer
 * @samples: requested MSAA count, or zero to disable, initially zero
 *
 * Applies to both composer buffers. Internal buffers owned by individual
 * effects retain their own sample settings.
 */
void
gthree_effect_composer_set_samples (GthreeEffectComposer *composer, int samples)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  g_return_if_fail (samples >= 0);
  priv->samples = samples;
  if (priv->render_target1)
    gthree_render_target_set_samples (priv->render_target1, samples);
  if (priv->render_target2)
    gthree_render_target_set_samples (priv->render_target2, samples);
}

static void
swap_buffers (GthreeEffectComposer *composer)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  GthreeRenderTarget *tmp;

  tmp = priv->write_buffer;
  priv->write_buffer = priv->read_buffer;
  priv->read_buffer = tmp;
}

/**
 * gthree_effect_composer_add_pass:
 * @composer: an effect composer
 * @pass: a pass to append
 *
 * Adds @pass after the existing passes and takes a reference to it. Enabled passes run in
 * the order they were added.
 */
void
gthree_effect_composer_add_pass (GthreeEffectComposer *composer, GthreePass *pass)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  g_ptr_array_add (priv->passes, g_object_ref (pass));

  if (priv->width != 0)
    gthree_pass_resize (pass, priv->width * priv->pixel_ratio, priv->height * priv->pixel_ratio);
}

void
gthree_effect_composer_insert_pass (GthreeEffectComposer *composer, GthreePass *pass, int index)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);

  g_ptr_array_insert (priv->passes, index, g_object_ref (pass));

  if (priv->width != 0)
    gthree_pass_resize (pass, priv->width * priv->pixel_ratio, priv->height * priv->pixel_ratio);
}

static gboolean
should_render_pass_to_screen (GthreeEffectComposer *composer, int index)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  GthreePass *pass = g_ptr_array_index (priv->passes, index);
  int i;

  if (!pass->can_render_to_screen)
    return FALSE;

  /* The last enabled pass should render to the screen if possible.
     I.e. if all enabled passes after it also can render to the screen
     and don't need a texture_source. */
  for (i = index + 1; i < priv->passes->len; i++)
    {
      pass = g_ptr_array_index (priv->passes, i);
      if (pass->enabled && (pass->need_source_texture || !pass->can_render_to_screen))
        return FALSE;
    }

  return TRUE;
}

// deltaTime value is in seconds
/**
 * gthree_effect_composer_render:
 * @composer: an effect composer
 * @renderer: an active renderer with its OpenGL context current
 * @delta_time: elapsed time since the preceding frame, in seconds
 *
 * Executes the enabled passes in order. Passes can use @delta_time for animation. The
 * composer allocates intermediate targets on first use and restores the renderer's previous
 * render target when finished.
 */
void
gthree_effect_composer_render (GthreeEffectComposer *composer,
                               GthreeRenderer *renderer,
                               float delta_time)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  g_autoptr(GthreeRenderTarget) current_render_target = NULL;
  gboolean mask_active;
  gboolean should_render_to_screen = FALSE;
  gboolean rendered_to_screen = FALSE;
  gboolean last_pass_rendered_to_buffer = FALSE;
  int i;

  if (priv->render_target1 == NULL)
    gthree_effect_composer_reset (composer, renderer, NULL);
  else if (priv->follows_renderer &&
           priv->pixel_ratio != gthree_renderer_get_pixel_ratio (renderer))
    {
      priv->pixel_ratio = gthree_renderer_get_pixel_ratio (renderer);
      resize_buffers (composer);
    }

  int saved_face = gthree_renderer_get_active_cube_face (renderer);
  int saved_mip = gthree_renderer_get_active_mipmap_level (renderer);
  GthreeToneMapping tone_mapping = gthree_renderer_get_tone_mapping (renderer);

  current_render_target = gthree_renderer_get_render_target (renderer);
  if (current_render_target)
    g_object_ref (current_render_target);

  mask_active = FALSE;
  for (i = 0; i < priv->passes->len; i++)
    {
      GthreePass *pass = g_ptr_array_index (priv->passes, i);

      if (!pass->enabled)
        continue;

      should_render_to_screen =
          priv->render_to_screen && should_render_pass_to_screen (composer, i) &&
          (priv->samples == 0 || pass->need_source_texture);

      rendered_to_screen = should_render_to_screen;
      // If we already drew to a buffer and the pass doesn't copy (e.g. a render pass)
      // then we can't draw to the screen because we would loose previously rendered
      // passes to draw upon (unless the pass clears anyway)
      if (last_pass_rendered_to_buffer && !pass->does_copy && !pass->clear)
        rendered_to_screen = FALSE;

      last_pass_rendered_to_buffer = !rendered_to_screen;

      gthree_pass_render (pass, renderer, priv->write_buffer, priv->read_buffer, delta_time,
                          rendered_to_screen, mask_active);

      if (pass->need_swap)
        {
          if (mask_active)
            {
#ifdef TODO
              var context = this.renderer.context;
              context.stencilFunc (context.NOTEQUAL, 1, 0xffffffff);
              this.copyPass.render (this.renderer, this.writeBuffer, this.readBuffer, deltaTime);
              context.stencilFunc (context.EQUAL, 1, 0xffffffff);
#endif
            }
          swap_buffers (composer);

#ifdef TODO
          if (THREE.MaskPass != = undefined)
            {
              if (pass instanceof THREE.MaskPass)
                {
                  mask_active = TRUE;
                }
              else if (pass instanceof THREE.ClearMaskPass)
                {
                  mask_active = FALSE;
                }
            }
#endif
        }
    }

  if (!rendered_to_screen && priv->render_to_screen)
    {
      gthree_pass_render (priv->copy_pass, renderer, priv->write_buffer, priv->read_buffer,
                          delta_time, TRUE, mask_active);
    }

  gthree_renderer_set_tone_mapping (renderer, tone_mapping);
  gthree_renderer_set_render_target (renderer, current_render_target, saved_face, saved_mip, NULL);
}

/**
 * gthree_effect_composer_reset:
 * @composer: an effect composer
 * @renderer: the renderer that supplies the default size and pixel ratio
 * @render_target: (nullable): an explicit target, or `NULL` to allocate default targets
 *
 * Replaces the intermediate targets and resizes the passes to match. With an explicit
 * target, the composer retains it and clones its configuration for the second buffer. By
 * default the intermediate textures store half-float RGBA color.
 */
void
gthree_effect_composer_reset (GthreeEffectComposer *composer,
                              GthreeRenderer *renderer,
                              GthreeRenderTarget *render_target)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  int i;

  if (priv->render_target1)
    g_object_unref (priv->render_target1);

  if (priv->render_target2)
    g_object_unref (priv->render_target2);

  priv->follows_renderer = render_target == NULL;
  if (render_target == NULL)
    {
      if (!priv->size_set)
        {
          priv->width = gthree_renderer_get_width (renderer);
          priv->height = gthree_renderer_get_height (renderer);
        }
      priv->pixel_ratio = gthree_renderer_get_pixel_ratio (renderer);

      priv->render_target1 = gthree_render_target_new (priv->width * priv->pixel_ratio,
                                                       priv->height * priv->pixel_ratio);
      gthree_render_target_set_texture_format (priv->render_target1,
                                               GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
      gthree_render_target_set_stencil_buffer (priv->render_target1, FALSE);
      gthree_render_target_set_samples (priv->render_target1, priv->samples);
    }
  else
    {
      priv->render_target1 = g_object_ref (render_target);
      priv->width = gthree_render_target_get_width (render_target);
      priv->height = gthree_render_target_get_height (render_target);
      priv->pixel_ratio = 1;
      priv->samples = gthree_render_target_get_samples (render_target);
    }

  priv->render_target2 = gthree_render_target_clone (priv->render_target1);

  priv->write_buffer = priv->render_target1;
  priv->read_buffer = priv->render_target2;

  for (i = 0; i < priv->passes->len; i++)
    {
      GthreePass *pass = g_ptr_array_index (priv->passes, i);
      gthree_pass_resize (pass, priv->width * priv->pixel_ratio, priv->height * priv->pixel_ratio);
    }
}

gboolean
gthree_effect_composer_get_render_to_screen (GthreeEffectComposer *composer)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  return priv->render_to_screen;
}

void
gthree_effect_composer_set_render_to_screen (GthreeEffectComposer *composer,
                                             gboolean render_to_screen)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  priv->render_to_screen = !!render_to_screen;
}

static void
resize_buffers (GthreeEffectComposer *composer)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  int effective_width, effective_height, i;

  effective_width = priv->width * priv->pixel_ratio;
  effective_height = priv->height * priv->pixel_ratio;

  if (priv->render_target1)
    gthree_render_target_set_size (priv->render_target1, effective_width, effective_height);
  if (priv->render_target2)
    gthree_render_target_set_size (priv->render_target2, effective_width, effective_height);

  for (i = 0; i < priv->passes->len; i++)
    {
      GthreePass *pass = g_ptr_array_index (priv->passes, i);
      gthree_pass_resize (pass, effective_width, effective_height);
    }
}

/**
 * gthree_effect_composer_set_size:
 * @composer: an effect composer
 * @width: width in logical pixels, or target pixels for a custom target
 * @height: height in logical pixels, or target pixels for a custom target
 *
 * Default intermediate buffers follow the renderer's pixel ratio, including
 * changes between frames. Custom targets supplied to
 * gthree_effect_composer_reset() use a pixel ratio of one.
 */
void
gthree_effect_composer_set_size (GthreeEffectComposer *composer, int width, int height)
{
  GthreeEffectComposerPrivate *priv = gthree_effect_composer_get_instance_private (composer);
  priv->width = width;
  priv->height = height;
  priv->size_set = TRUE;
  resize_buffers (composer);
}
