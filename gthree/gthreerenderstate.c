#include "gthreerenderstateprivate.h"
#include "gthreescene.h"

GthreeRenderState *
gthree_render_state_new (GthreeRenderer *renderer, GthreeBindingStates *bindings)
{
  GthreeRenderState *state = g_new0 (GthreeRenderState, 1);
  gthree_clipping_init (&state->clipping);
  gthree_lights_init (&state->lighting);

  state->render_list = gthree_render_list_new ();
  state->background = gthree_background_new (renderer, bindings);
  return state;
}

void
gthree_render_state_end (GthreeRenderState *state)
{
  g_clear_error (&state->error);
  g_clear_pointer (&state->lights, g_list_free);
  g_clear_pointer (&state->shadows, g_list_free);
  g_clear_object (&state->scene_environment);
  g_clear_object (&state->scene_environment_pmrem);
  gthree_lights_end (&state->lighting);
}

void
gthree_render_state_begin (GthreeRenderState *state, GthreeScene *scene)
{
  gthree_render_state_end (state);
  gthree_render_list_init (state->render_list);
  g_set_object (&state->scene_environment, gthree_scene_get_environment (scene));
  state->scene_environment_intensity = gthree_scene_get_environment_intensity (scene);
  state->scene_environment_rotation = *gthree_scene_get_environment_rotation (scene);
  state->used_texture_units = 0;
}

void
gthree_render_state_free (GthreeRenderState *state)
{
  gthree_render_state_end (state);
  gthree_clipping_clear (&state->clipping);

  gthree_lights_clear (&state->lighting);
  g_clear_object (&state->transmission_render_target);
  g_clear_pointer (&state->output, gthree_output_free);
  gthree_render_list_free (state->render_list);
  gthree_background_free (state->background);
  g_free (state);
}
