#include "gthreeprivate.h"
#include "gthreelightsprivate.h"
#include "gthreelightprobe.h"
#include "gthreepointlight.h"

void
gthree_lights_init (GthreeLights *lighting)
{
  *lighting = (GthreeLights){ 0 };
  lighting->setup.light_probe =
      g_array_sized_new (FALSE, TRUE, sizeof (float), GTHREE_LIGHT_PROBE_N_COEFFICIENTS * 3);
  g_array_set_size (lighting->setup.light_probe, GTHREE_LIGHT_PROBE_N_COEFFICIENTS * 3);
  lighting->setup.light_probe_grids = g_ptr_array_new ();
  lighting->setup.light_probe_grid_maps = g_ptr_array_new_with_free_func (g_object_unref);
  lighting->setup.directional = g_ptr_array_new ();
  lighting->setup.directional_shadow_map = g_ptr_array_new ();
  lighting->setup.directional_shadow_map_matrix =
      g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  lighting->setup.directional_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  lighting->setup.point = g_ptr_array_new ();
  lighting->setup.point_shadow_map = g_ptr_array_new ();
  lighting->setup.point_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  lighting->setup.point_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  lighting->setup.spot = g_ptr_array_new ();
  lighting->setup.spot_shadow_map = g_ptr_array_new ();
  lighting->setup.spot_shadow_map_matrix = g_array_new (FALSE, FALSE, sizeof (graphene_matrix_t));
  lighting->setup.spot_light_shadows = g_ptr_array_new_with_free_func (g_object_unref);
  lighting->setup.shadow = g_ptr_array_new ();
  lighting->setup.hemi = g_ptr_array_new ();
  lighting->setup.rect_area = g_ptr_array_new ();

  lighting->shadow_textures = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < G_N_ELEMENTS (lighting->uniforms); i++)
    lighting->uniforms[i] = g_ptr_array_new_with_free_func (g_object_unref);
}

void
gthree_lights_end (GthreeLights *lighting)
{
  g_ptr_array_set_size (lighting->shadow_textures, 0);
  g_ptr_array_set_size (lighting->setup.light_probe_grid_maps, 0);
}

void
gthree_lights_clear (GthreeLights *lighting)
{
  gthree_lights_end (lighting);
  g_array_unref (lighting->setup.light_probe);
  g_ptr_array_unref (lighting->setup.light_probe_grids);
  g_ptr_array_unref (lighting->setup.light_probe_grid_maps);
  g_ptr_array_free (lighting->setup.directional, TRUE);
  g_ptr_array_free (lighting->setup.directional_shadow_map, TRUE);
  g_array_free (lighting->setup.directional_shadow_map_matrix, TRUE);
  g_ptr_array_free (lighting->setup.directional_light_shadows, TRUE);
  g_ptr_array_free (lighting->setup.point, TRUE);
  g_ptr_array_free (lighting->setup.point_shadow_map, TRUE);
  g_array_free (lighting->setup.point_shadow_map_matrix, TRUE);
  g_ptr_array_free (lighting->setup.point_light_shadows, TRUE);
  g_ptr_array_free (lighting->setup.spot, TRUE);
  g_ptr_array_free (lighting->setup.spot_shadow_map, TRUE);
  g_array_free (lighting->setup.spot_shadow_map_matrix, TRUE);
  g_ptr_array_free (lighting->setup.spot_light_shadows, TRUE);
  g_ptr_array_free (lighting->setup.shadow, TRUE);
  g_ptr_array_free (lighting->setup.hemi, TRUE);
  g_ptr_array_free (lighting->setup.rect_area, TRUE);

  for (guint i = 0; i < G_N_ELEMENTS (lighting->uniforms); i++)
    g_ptr_array_unref (lighting->uniforms[i]);
  g_ptr_array_unref (lighting->shadow_textures);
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

static void
snapshot_lights (GthreeLights *lighting)
{
  GthreeLightSetup *lights = &lighting->setup;
  GPtrArray *values[] = { lights->directional, lights->point, lights->spot, lights->hemi,
                          lights->rect_area, lights->light_probe_grids };
  GPtrArray *maps[] = { lights->directional_shadow_map, lights->point_shadow_map,
                        lights->spot_shadow_map };

  for (guint i = 0; i < G_N_ELEMENTS (values); i++)
    snapshot_uniforms (values[i], lighting->uniforms[i]);
  for (int i = 0; i < 3; i++)
    for (guint j = 0; j < maps[i]->len; j++)
      {
        GthreeTexture *texture = g_ptr_array_index (maps[i], j);
        if (texture)
          g_ptr_array_add (lighting->shadow_textures, g_object_ref (texture));
      }
}

static gboolean
light_has_shadow (GthreeLight *light,
                  GthreeRenderer *renderer,
                  GthreeShadowMapType type,
                  gboolean preparing)
{
  if (renderer == NULL || !gthree_object_get_cast_shadow (GTHREE_OBJECT (light)))
    return FALSE;

  GthreeLightShadow *shadow = gthree_light_get_shadow (light);
  if (!shadow || (type == GTHREE_SHADOW_MAP_TYPE_VSM && GTHREE_IS_POINT_LIGHT (light)))
    return FALSE;
  if (preparing)
    return TRUE;
  if (gthree_light_shadow_get_map_type (shadow) != type)
    return FALSE;

  GthreeRenderTarget *map = gthree_light_shadow_get_map (shadow);
  return map != NULL && gthree_resource_is_realized_for (GTHREE_RESOURCE (map), renderer);
}

void
gthree_lights_setup (GthreeLights *lighting,
                     GList *collected,
                     GthreeCamera *camera,
                     GthreeRenderer *shadow_renderer,
                     GthreeShadowMapType shadow_map_type,
                     gboolean preparing)
{
  GthreeLightSetup *setup = &lighting->setup;
  GList *l;

  graphene_vec3_init (&setup->ambient, 0, 0, 0);
  setup->hash.has_light_probe = FALSE;
  memset (setup->light_probe->data, 0, setup->light_probe->len * sizeof (float));
  g_ptr_array_set_size (setup->light_probe_grids, 0);
  g_ptr_array_set_size (setup->light_probe_grid_maps, 0);

  g_ptr_array_set_size (setup->directional, 0);
  g_ptr_array_set_size (setup->directional_shadow_map, 0);
  g_array_set_size (setup->directional_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->directional_light_shadows, 0);
  g_ptr_array_set_size (setup->point, 0);
  g_ptr_array_set_size (setup->point_shadow_map, 0);
  g_array_set_size (setup->point_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->point_light_shadows, 0);
  g_ptr_array_set_size (setup->spot, 0);
  g_ptr_array_set_size (setup->spot_shadow_map, 0);
  g_array_set_size (setup->spot_shadow_map_matrix, 0);
  g_ptr_array_set_size (setup->spot_light_shadows, 0);
  g_ptr_array_set_size (setup->hemi, 0);
  g_ptr_array_set_size (setup->rect_area, 0);

  setup->light_has_shadow = TRUE;
  for (l = collected; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      if (light_has_shadow (light, shadow_renderer, shadow_map_type, preparing))
        gthree_light_setup (light, camera, setup);
    }

  setup->light_has_shadow = FALSE;
  for (l = collected; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      if (!light_has_shadow (light, shadow_renderer, shadow_map_type, preparing))
        gthree_light_setup (light, camera, setup);
    }

  setup->hash.num_directional = setup->directional->len;
  setup->hash.num_point = setup->point->len;
  setup->hash.num_spot = setup->spot->len;
  setup->hash.num_hemi = setup->hemi->len;
  setup->hash.num_rect_area = setup->rect_area->len;
  setup->hash.num_light_probe_grids = setup->light_probe_grids->len;
  setup->hash.num_shadow = setup->shadow->len;
  setup->hash.num_dir_shadows = setup->directional_light_shadows->len;
  setup->hash.num_spot_shadows = setup->spot_light_shadows->len;
  setup->hash.num_point_shadows = setup->point_light_shadows->len;
  snapshot_lights (lighting);
}

void
gthree_lights_apply_uniforms (GthreeLights *lighting,
                              GthreeUniforms *m_uniforms,
                              gboolean update_only)
{
  GthreeLightSetup *light_setup = &lighting->setup;
  gthree_uniforms_setq_vec3 (m_uniforms, GTHREE_QUARK (ambientLightColor), &light_setup->ambient);
  gthree_uniforms_setq_float3_array (m_uniforms, GTHREE_QUARK (lightProbe), light_setup->light_probe);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (lightProbeGrids),
                              light_setup->light_probe_grids, update_only);
  gthree_uniforms_setq_texture_array (m_uniforms, GTHREE_QUARK (lightProbeGridMaps),
                                      light_setup->light_probe_grid_maps);

  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (directionalLights),
                               light_setup->directional, update_only);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (pointLights), light_setup->point,
                               update_only);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (spotLights), light_setup->spot,
                               update_only);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (hemisphereLights), light_setup->hemi,
                               update_only);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (rectAreaLights), light_setup->rect_area,
                               update_only);

  gthree_uniforms_setq_texture_array (m_uniforms, GTHREE_QUARK (directionalShadowMap),
                                      light_setup->directional_shadow_map);
  gthree_uniforms_setq_matrix4_array (m_uniforms, GTHREE_QUARK (directionalShadowMatrix),
                                      light_setup->directional_shadow_map_matrix);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (directionalLightShadows),
                               light_setup->directional_light_shadows, update_only);

  gthree_uniforms_setq_texture_array (m_uniforms, GTHREE_QUARK (spotShadowMap),
                                      light_setup->spot_shadow_map);
  gthree_uniforms_setq_matrix4_array (m_uniforms, GTHREE_QUARK (spotShadowMatrix),
                                      light_setup->spot_shadow_map_matrix);
  gthree_uniforms_setq_matrix4_array (m_uniforms, GTHREE_QUARK (spotLightMatrix),
                                      light_setup->spot_shadow_map_matrix);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (spotLightShadows),
                               light_setup->spot_light_shadows, update_only);

  gthree_uniforms_setq_texture_array (m_uniforms, GTHREE_QUARK (pointShadowMap),
                                      light_setup->point_shadow_map);
  gthree_uniforms_setq_matrix4_array (m_uniforms, GTHREE_QUARK (pointShadowMatrix),
                                      light_setup->point_shadow_map_matrix);
  gthree_uniforms_setq_uarray (m_uniforms, GTHREE_QUARK (pointLightShadows),
                               light_setup->point_light_shadows, update_only);
}

void
gthree_lights_mark_uniforms (GthreeUniforms *uniforms, gboolean needs_update)
{
  const GQuark quarks[] = { GTHREE_QUARK (ambientLightColor), GTHREE_QUARK (lightProbe),
                            GTHREE_QUARK (lightProbeGrids), GTHREE_QUARK (lightProbeGridMaps),
                            GTHREE_QUARK (directionalLights),
                            GTHREE_QUARK (pointLights),       GTHREE_QUARK (hemisphereLights),
                            GTHREE_QUARK (spotLights),        GTHREE_QUARK (rectAreaLights) };

  for (guint i = 0; i < G_N_ELEMENTS (quarks); i++)
    {
      GthreeUniform *uniform = gthree_uniforms_lookup (uniforms, quarks[i]);
      if (uniform)
        gthree_uniform_set_needs_update (uniform, needs_update);
    }
}
