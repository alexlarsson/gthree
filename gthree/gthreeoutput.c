#include "gthreeoutputprivate.h"
#include "gthreeprivate.h"

struct _GthreeOutput {
  GthreeRenderTarget *scene_target;
  GthreeRenderTarget *effect_target;
  GthreePass *output_pass;
  gint64 previous_time;
};

GthreeOutput *
gthree_output_new (void)
{
  GthreeOutput *output = g_new0 (GthreeOutput, 1);
  output->scene_target = gthree_render_target_new (1, 1);
  output->effect_target = gthree_render_target_new (1, 1);
  gthree_render_target_set_texture_format (output->effect_target,
                                           GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (output->effect_target, FALSE);
  gthree_render_target_set_stencil_buffer (output->effect_target, FALSE);
  output->output_pass = gthree_output_pass_new ();
  return output;
}

void
gthree_output_free (GthreeOutput *output)
{
  g_object_unref (output->scene_target);
  g_object_unref (output->effect_target);
  g_object_unref (output->output_pass);
  g_free (output);
}

gboolean
gthree_output_begin (GthreeOutput *output,
                     GthreeRenderer *renderer,
                     GthreeOutputBufferType type,
                     int samples,
                     int width,
                     int height)
{
  GthreeMemoryFormat format = type == GTHREE_OUTPUT_BUFFER_TYPE_FLOAT
                                  ? GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT
                                  : GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT;
  gthree_render_target_set_texture_format (output->scene_target, format);
  gthree_render_target_set_samples (output->scene_target, samples);
  gthree_render_target_set_size (output->scene_target, width, height);
  gthree_render_target_set_size (output->effect_target, width, height);
  return gthree_renderer_set_render_target (renderer, output->scene_target, 0, 0, NULL);
}

void
gthree_output_render (GthreeOutput *output, GthreeRenderer *renderer, GPtrArray *effects)
{
  GthreeRenderTarget *read = output->scene_target;
  GthreeRenderTarget *write = output->effect_target;
  gint64 now = g_get_monotonic_time ();
  float delta = output->previous_time ? (now - output->previous_time) / (float) G_USEC_PER_SEC : 0;
  output->previous_time = now;
  int width = gthree_render_target_get_width (read);
  int height = gthree_render_target_get_height (read);

  graphene_rect_t viewport = *gthree_renderer_get_viewport (renderer);
  graphene_rect_t scissor = *gthree_renderer_get_scissor (renderer);
  gboolean scissor_test = gthree_renderer_get_scissor_test (renderer);

  for (int i = 0; i < effects->len; i++)
    {
      GthreePass *pass = g_ptr_array_index (effects, i);
      if (!pass->enabled)
        continue;
      gthree_pass_resize (pass, width, height);
      gthree_pass_render (pass, renderer, write, read, delta, FALSE, FALSE);
      if (gthree_renderer_has_render_error (renderer))
        return;
      if (pass->need_swap)
        {
          GthreeRenderTarget *tmp = read;
          read = write;
          write = tmp;
        }
    }

  gthree_renderer_set_viewport (renderer, viewport.origin.x, viewport.origin.y, viewport.size.width,
                                viewport.size.height);
  gthree_renderer_set_scissor (renderer, scissor.origin.x, scissor.origin.y, scissor.size.width,
                               scissor.size.height);
  gthree_renderer_set_scissor_test (renderer, scissor_test);
  gthree_pass_render (output->output_pass, renderer, write, read, delta, TRUE, FALSE);
}
