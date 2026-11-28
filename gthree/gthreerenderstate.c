#include "gthreerenderstateprivate.h"
#include "gthreescene.h"

GthreeRenderState *
gthree_render_state_new (void)
{
  GthreeRenderState *state = g_new0 (GthreeRenderState, 1);
  state->clipping_state = g_array_new (FALSE, FALSE, sizeof (float));
  state->global_clipping_state = g_array_new (FALSE, FALSE, sizeof (float));
  state->light_setup.directional = g_ptr_array_new ();
  state->light_setup.directional_shadow_map = g_ptr_array_new ();
  state->light_setup.directional_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  state->light_setup.directional_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  state->light_setup.point = g_ptr_array_new ();
  state->light_setup.point_shadow_map = g_ptr_array_new ();
  state->light_setup.point_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  state->light_setup.point_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  state->light_setup.spot = g_ptr_array_new ();
  state->light_setup.spot_shadow_map = g_ptr_array_new ();
  state->light_setup.spot_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  state->light_setup.spot_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  state->light_setup.shadow = g_ptr_array_new ();
  state->light_setup.hemi = g_ptr_array_new ();

  state->render_list = gthree_render_list_new ();
  state->shadow_textures = g_ptr_array_new_with_free_func (g_object_unref);
  for (int i = 0; i < 4; i++)
    state->light_uniforms[i] = g_ptr_array_new_with_free_func (g_object_unref);
  return state;
}

void
gthree_render_state_end (GthreeRenderState *state)
{
  g_clear_pointer (&state->lights, g_list_free);
  g_clear_pointer (&state->shadows, g_list_free);
  g_clear_object (&state->scene_environment);
  g_clear_object (&state->scene_environment_pmrem);
  g_ptr_array_set_size (state->shadow_textures, 0);
}

void
gthree_render_state_begin (GthreeRenderState *state, GthreeScene *scene)
{
  gthree_render_state_end (state);
  gthree_render_list_init (state->render_list);
  g_set_object (&state->scene_environment, gthree_scene_get_environment (scene));
  state->scene_environment_intensity = gthree_scene_get_environment_intensity (scene);
  state->used_texture_units = 0;
  state->rendering_shadows = FALSE;
}

static void
snapshot_uniforms (GPtrArray *values, GPtrArray *cache)
{
  if (cache->len > values->len)
    g_ptr_array_set_size (cache, values->len);
  for (guint i = 0; i < values->len; i++)
    {
      GthreeUniforms *source = g_ptr_array_index (values, i);
      if (i < cache->len)
        gthree_uniforms_copy_values (g_ptr_array_index (cache, i), source);
      else
        g_ptr_array_add (cache, gthree_uniforms_clone (source));
      g_ptr_array_index (values, i) = g_ptr_array_index (cache, i);
    }
}

void
gthree_render_state_snapshot_lights (GthreeRenderState *state)
{
  GthreeLightSetup *lights = &state->light_setup;
  GPtrArray *values[] = { lights->directional, lights->point, lights->spot, lights->hemi };
  GPtrArray *maps[] = { lights->directional_shadow_map, lights->point_shadow_map, lights->spot_shadow_map };

  for (int i = 0; i < 4; i++)
    snapshot_uniforms (values[i], state->light_uniforms[i]);
  for (int i = 0; i < 3; i++)
    for (guint j = 0; j < maps[i]->len; j++)
      {
        GthreeTexture *texture = g_ptr_array_index (maps[i], j);
        if (texture)
          g_ptr_array_add (state->shadow_textures, g_object_ref (texture));
      }
}

void
gthree_render_state_free (GthreeRenderState *state)
{
  gthree_render_state_end (state);
  g_array_free (state->clipping_state, TRUE);
  g_array_free (state->global_clipping_state, TRUE);

  g_ptr_array_free (state->light_setup.directional, TRUE);
  g_ptr_array_free (state->light_setup.directional_shadow_map, TRUE);
  g_array_free (state->light_setup.directional_shadow_map_matrix, TRUE);
  g_ptr_array_free (state->light_setup.directional_light_shadows, TRUE);
  g_ptr_array_free (state->light_setup.point, TRUE);
  g_ptr_array_free (state->light_setup.point_shadow_map, TRUE);
  g_array_free (state->light_setup.point_shadow_map_matrix, TRUE);
  g_ptr_array_free (state->light_setup.point_light_shadows, TRUE);
  g_ptr_array_free (state->light_setup.spot, TRUE);
  g_ptr_array_free (state->light_setup.spot_shadow_map, TRUE);
  g_array_free (state->light_setup.spot_shadow_map_matrix, TRUE);
  g_ptr_array_free (state->light_setup.spot_light_shadows, TRUE);
  g_ptr_array_free (state->light_setup.shadow, TRUE);
  g_ptr_array_free (state->light_setup.hemi, TRUE);

  for (int i = 0; i < 4; i++)
    g_ptr_array_unref (state->light_uniforms[i]);
  g_ptr_array_unref (state->shadow_textures);
  g_clear_object (&state->transmission_render_target);
  gthree_render_list_free (state->render_list);
  g_free (state);
}
