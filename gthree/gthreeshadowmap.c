#include "gthreeshadowmapprivate.h"
#include "gthreeprivate.h"
#include "gthreepostprocessingprivate.h"
#include "gthreeobjectprivate.h"
#include "gthreedebugprivate.h"
#include "gthreeskinnedmesh.h"
#include "gthreemeshdepthmaterial.h"
#include "gthreemeshdistancematerial.h"
#include "gthreemeshmaterial.h"
#include "gthreeline.h"
#include "gthreepoints.h"
#include "gthreespotlight.h"
#include "gthreepointlight.h"
#include "gthreescene.h"
#include "gthreerenderer.h"

void
gthree_shadow_map_init (GthreeShadowMap *shadows,
                        GthreeRenderer *renderer,
                        GthreeGLState *state,
                        GthreeBindingStates *bindings,
                        int max_texture_size,
                        GthreeShadowDrawFunc draw_item)
{
  shadows->renderer = renderer;
  shadows->state = state;
  shadows->bindings = bindings;
  shadows->max_texture_size = max_texture_size;
  glGetIntegerv (GL_MAX_CUBE_MAP_TEXTURE_SIZE, &shadows->max_cube_map_size);
  shadows->draw_item = draw_item;
  shadows->type = GTHREE_SHADOW_MAP_TYPE_PCF;
  shadows->enabled = FALSE;
  shadows->auto_update = TRUE;
  shadows->needs_update = FALSE;

  graphene_vec3_init (&shadows->cube_directions[0], 1, 0, 0);
  graphene_vec3_init (&shadows->cube_directions[1], -1, 0, 0);
  graphene_vec3_init (&shadows->cube_directions[2], 0, 1, 0);
  graphene_vec3_init (&shadows->cube_directions[3], 0, -1, 0);
  graphene_vec3_init (&shadows->cube_directions[4], 0, 0, 1);
  graphene_vec3_init (&shadows->cube_directions[5], 0, 0, -1);

  for (int i = 0; i < 6; i++)
    graphene_vec3_init (&shadows->cube_ups[i], 0, -1, 0);
  graphene_vec3_init (&shadows->cube_ups[2], 0, 0, 1);
  graphene_vec3_init (&shadows->cube_ups[3], 0, 0, -1);
}

void
gthree_shadow_map_clear (GthreeShadowMap *shadows)
{
  g_clear_pointer (&shadows->depth_materials, g_ptr_array_unref);
  g_clear_pointer (&shadows->distance_materials, g_ptr_array_unref);
  g_clear_object (&shadows->vsm_quad);
  g_clear_object (&shadows->vsm_material);
  g_clear_object (&shadows->vsm_target);
}

#define SHADER_MAP_MORPHING_FLAG (1 << 0)
#define SHADER_MAP_SKINNING_FLAG (1 << 1)

static void
ensure_depth_materials (GthreeShadowMap *shadows)
{
  if (shadows->depth_materials)
    return;

  shadows->depth_materials = g_ptr_array_new_with_free_func (g_object_unref);
  shadows->distance_materials = g_ptr_array_new_with_free_func (g_object_unref);

  for (int i = 0; i < 4; i++)
    {
      gboolean useMorphing = (i & SHADER_MAP_MORPHING_FLAG) != 0;
      gboolean useSkinning = (i & SHADER_MAP_SKINNING_FLAG) != 0;

      GthreeMeshDepthMaterial *m = gthree_mesh_depth_material_new ();
      gthree_mesh_depth_material_set_depth_packing_format (m, GTHREE_DEPTH_PACKING_FORMAT_RGBA);

      gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (m), useMorphing);
      gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (m), useSkinning);
      g_ptr_array_add (shadows->depth_materials, m);

      GthreeMeshDistanceMaterial *m2 = gthree_mesh_distance_material_new ();
      gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (m2), useMorphing);
      gthree_mesh_material_set_skinning (GTHREE_MESH_MATERIAL (m2), useSkinning);
      g_ptr_array_add (shadows->distance_materials, m2);
    }
}

static GthreeMaterial *
get_depth_material (GthreeShadowMap *shadows,
                    GthreeObject *object,
                    GthreeGeometry *geometry,
                    GthreeMaterial *material,
                    GthreeShadowMapType type,
                    gboolean point,
                    const graphene_vec3_t *light_position,
                    GthreeCamera *camera)
{
  GthreeMaterial *custom = point ? gthree_object_get_custom_distance_material (object)
                                 : gthree_object_get_custom_depth_material (object);
  g_autoptr(GthreeMaterial) result = NULL;

  if (custom)
    result = g_object_ref (custom);
  else
    {
      ensure_depth_materials (shadows);
      int variant = 0;
      if (GTHREE_IS_MESH_MATERIAL (material))
        {
          GthreeMeshMaterial *mesh_material = GTHREE_MESH_MATERIAL (material);
          GPtrArray *morphs = gthree_geometry_get_morph_attributes (geometry, "position");
          if (gthree_mesh_material_get_morph_targets (mesh_material) && morphs && morphs->len > 0)
            variant |= SHADER_MAP_MORPHING_FLAG;
          if (GTHREE_IS_SKINNED_MESH (object))
            {
              if (gthree_mesh_material_get_skinning (mesh_material))
                variant |= SHADER_MAP_SKINNING_FLAG;
              else
                g_warning ("GthreeSkinnedMesh with material.skinning set to false: %p", object);
            }
        }

      GPtrArray *variants = point ? shadows->distance_materials : shadows->depth_materials;
      result = g_object_ref (g_ptr_array_index (variants, variant));
    }

  gthree_material_set_is_visible (result, gthree_material_get_is_visible (material));
  float alpha_test = gthree_material_get_alpha_to_coverage (material)
                         ? 0.5f
                         : gthree_material_get_alpha_test (material);
  g_autoptr(GthreeTexture) map = NULL;
  g_autoptr(GthreeTexture) alpha_map = NULL;
  GObjectClass *klass = G_OBJECT_GET_CLASS (material);
  if (alpha_test > 0)
    {
      if (g_object_class_find_property (klass, "map"))
        g_object_get (material, "map", &map, NULL);
      if (g_object_class_find_property (klass, "alpha-map"))
        g_object_get (material, "alpha-map", &alpha_map, NULL);
    }
  g_autoptr(GthreeTexture) displacement_map = NULL;
  float displacement_scale = 1, displacement_bias = 0;
  if (g_object_class_find_property (klass, "displacement-map"))
    g_object_get (material, "displacement-map", &displacement_map, "displacement-scale",
                  &displacement_scale, "displacement-bias", &displacement_bias, NULL);
  GObjectClass *result_class = G_OBJECT_GET_CLASS (result);
  if (g_object_class_find_property (result_class, "map"))
    g_object_set (result, "map", map, NULL);
  if (g_object_class_find_property (result_class, "alpha-map"))
    g_object_set (result, "alpha-map", alpha_map, NULL);
  if (g_object_class_find_property (result_class, "displacement-map"))
    g_object_set (result, "displacement-map", displacement_map, "displacement-scale",
                  displacement_scale, "displacement-bias", displacement_bias, NULL);
  if (alpha_test != gthree_material_get_alpha_test (result))
    gthree_material_set_alpha_test (result, alpha_test);

  gboolean wireframe = GTHREE_IS_MESH_MATERIAL (material) &&
                       gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material));
  if (GTHREE_IS_MESH_MATERIAL (result))
    {
      gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (result), wireframe);
      if (wireframe)
        gthree_mesh_material_set_wireframe_line_width (
            GTHREE_MESH_MATERIAL (result),
            gthree_mesh_material_get_wireframe_line_width (GTHREE_MESH_MATERIAL (material)));
    }

  GthreeShadowSide shadow_side = gthree_material_get_shadow_side (material);
  GthreeSide side = gthree_material_get_side (material);
  if (shadow_side != GTHREE_SHADOW_SIDE_AUTO)
    side = (GthreeSide) shadow_side;
  else if (type != GTHREE_SHADOW_MAP_TYPE_VSM && side != GTHREE_SIDE_DOUBLE)
    side = side == GTHREE_SIDE_FRONT ? GTHREE_SIDE_BACK : GTHREE_SIDE_FRONT;
  if (gthree_material_get_side (result) != side)
    gthree_material_set_side (result, side);

  gboolean clip = gthree_material_get_clip_shadows (material);
  gthree_material_set_clip_shadows (result, clip);
  GArray *planes = gthree_material_get_clipping_planes (result);
  if (result != material)
    {
      g_array_set_size (planes, 0);
      if (clip)
        {
          GArray *source = gthree_material_get_clipping_planes (material);
          g_array_append_vals (planes, source->data, source->len);
          gthree_material_set_clip_intersection (result,
                                                 gthree_material_get_clip_intersection (material));
        }
    }

  if (point && GTHREE_IS_MESH_DISTANCE_MATERIAL (result))
    {
      gthree_mesh_distance_material_set_reference_point (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                         light_position);
      gthree_mesh_distance_material_set_near_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                       gthree_camera_get_near (camera));
      gthree_mesh_distance_material_set_far_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                      gthree_camera_get_far (camera));
    }

  return g_steal_pointer (&result);
}

static void
draw_shadow_caster (GthreeShadowMap *shadows,
                    GthreeObject *object,
                    GthreeCamera *shadow_camera,
                    GthreeShadowMapType type,
                    gboolean point,
                    const graphene_vec3_t *light_position)
{
  GthreeGeometry *geometry;
  GthreeMaterial *material = NULL;
  GthreeMesh *mesh = NULL;

  if (GTHREE_IS_MESH (object))
    {
      mesh = GTHREE_MESH (object);
      geometry = gthree_mesh_get_geometry (mesh);
    }
  else if (GTHREE_IS_LINE (object))
    {
      geometry = gthree_line_get_geometry (GTHREE_LINE (object));
      material = gthree_line_get_material (GTHREE_LINE (object));
    }
  else
    {
      geometry = gthree_points_get_geometry (GTHREE_POINTS (object));
      material = gthree_points_get_material (GTHREE_POINTS (object));
    }

  if (geometry == NULL)
    return;

  gthree_object_update_matrix_view (object, gthree_camera_get_world_inverse_matrix (shadow_camera));
  gthree_binding_states_reset (shadows->bindings);
  gthree_object_update (object, shadows->renderer);

  gboolean uses_groups = mesh && gthree_mesh_get_n_materials (mesh) > 1;
  int draws = uses_groups ? gthree_geometry_get_n_groups (geometry) : 1;
  for (int i = 0; i < draws; i++)
    {
      GthreeGeometryGroup *group = uses_groups ? gthree_geometry_get_group (geometry, i) : NULL;
      if (mesh)
        material = gthree_mesh_get_material (mesh, group ? group->material_index : 0);
      if (!material || !gthree_material_get_is_visible (material))
        continue;

      g_autoptr(GthreeMaterial) depth = get_depth_material (
          shadows, object, geometry, material, type, point, light_position, shadow_camera);
      GthreeRenderListItem item = { object, geometry, depth, group };
      shadows->draw_item (shadows->renderer, shadow_camera, NULL, depth, &item);
    }
}

static void
shadow_map_render_object (GthreeShadowMap *shadows,
                          GthreeObject *object,
                          guint32 camera_layers,
                          graphene_frustum_t *frustum,
                          GthreeCamera *shadow_camera,
                          const graphene_vec3_t *light_position,
                          GthreeShadowMapType type,
                          gboolean point)
{
  if (!gthree_object_get_visible (object))
    return;

  if (gthree_object_check_layer (object, camera_layers) &&
      (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_POINTS (object)) &&
      (gthree_object_get_cast_shadow (object) ||
       (type == GTHREE_SHADOW_MAP_TYPE_VSM && gthree_object_get_receive_shadow (object))) &&
      (!gthree_object_get_is_frustum_culled (object) ||
       gthree_object_is_in_frustum (object, frustum)))
    draw_shadow_caster (shadows, object, shadow_camera, type, point, light_position);

  GthreeObject *child;
  GthreeObjectIter iter;
  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    shadow_map_render_object (shadows, child, camera_layers, frustum, shadow_camera, light_position,
                              type, point);
}

static GthreeRenderTarget *
new_shadow_target (GthreeShadowMapType type, gboolean point, int width, int height)
{
  GthreeRenderTarget *target =
      point ? gthree_render_target_new_cube (width) : gthree_render_target_new (width, height);
  gboolean pcf = type == GTHREE_SHADOW_MAP_TYPE_PCF;
  GthreeFilter filter = pcf ? GTHREE_FILTER_LINEAR : GTHREE_FILTER_NEAREST;
  GthreeTexture *color = gthree_render_target_get_texture (target);
  gthree_texture_set_mag_filter (color, type == GTHREE_SHADOW_MAP_TYPE_VSM ? GTHREE_FILTER_LINEAR
                                                                           : GTHREE_FILTER_NEAREST);
  gthree_texture_set_min_filter (color, gthree_texture_get_mag_filter (color));

  g_autoptr(GthreeTexture) depth = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_mag_filter (depth, filter);
  gthree_texture_set_min_filter (depth, filter);
  gthree_texture_set_depth_compare (depth, pcf);
  gthree_render_target_set_depth_texture (target, depth);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  return target;
}

static gboolean
blur_variance_map (GthreeShadowMap *shadows,
                   GthreeLightShadow *shadow,
                   GthreeRenderTarget *map,
                   int width,
                   int height)
{
  if (!shadows->vsm_quad)
    {
      GthreeUniformsDefinition uniforms[] = {
        { "shadowPass", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
        { "blurRadius", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
        { "blurSamples", GTHREE_UNIFORM_TYPE_INT, NULL },
        { "horizontalPass", GTHREE_UNIFORM_TYPE_INT, NULL },
      };
      shadows->vsm_material = gthree_postprocessing_material ("VSM blur", "vsm_blur_frag.glsl",
                                                              uniforms, G_N_ELEMENTS (uniforms));
      shadows->vsm_quad = gthree_fullscreen_quad_pass_new (GTHREE_MATERIAL (shadows->vsm_material));
      shadows->vsm_target = gthree_render_target_new (width, height);
      gthree_render_target_set_depth_buffer (shadows->vsm_target, FALSE);
      gthree_render_target_set_stencil_buffer (shadows->vsm_target, FALSE);
    }
  else if (gthree_render_target_get_width (shadows->vsm_target) != width ||
           gthree_render_target_get_height (shadows->vsm_target) != height)
    gthree_render_target_set_size (shadows->vsm_target, width, height);

  GthreeUniforms *uniforms = gthree_postprocessing_uniforms (shadows->vsm_material);
  gthree_uniforms_set_float (uniforms, "blurRadius", gthree_light_shadow_get_radius (shadow));
  gthree_uniforms_set_int (uniforms, "blurSamples", gthree_light_shadow_get_blur_samples (shadow));

  GthreeRenderTarget *outputs[] = { shadows->vsm_target, map };
  GthreeTexture *inputs[] = { gthree_render_target_get_depth_texture (map),
                              gthree_render_target_get_texture (shadows->vsm_target) };

  gboolean dither = glIsEnabled (GL_DITHER);
  glDisable (GL_DITHER);
  gboolean success = TRUE;
  for (int pass = 0; pass < 2 && success; pass++)
    {
      gthree_uniforms_set_int (uniforms, "horizontalPass", pass);
      gthree_uniforms_set_texture (uniforms, "shadowPass", inputs[pass]);
      success = gthree_postprocessing_draw (shadows->vsm_quad, shadows->vsm_material,
                                            shadows->renderer, outputs[pass]) &&
                !gthree_renderer_has_render_error (shadows->renderer);
    }
  gthree_uniforms_set_texture (uniforms, "shadowPass", NULL);
  if (dither)
    glEnable (GL_DITHER);

  return success;
}

void
gthree_shadow_map_render (GthreeShadowMap *shadows,
                          GthreeScene *scene,
                          GthreeCamera *camera,
                          GList *shadow_lights,
                          GthreeShadowMapType type,
                          GthreeRenderTarget *saved_target,
                          int current_active_cube_face,
                          int current_active_mipmap_level)
{
  if (!shadows->enabled || shadow_lights == NULL)
    return;

  GthreeRenderer *renderer = shadows->renderer;
  gboolean update = shadows->auto_update || shadows->needs_update;
  guint32 camera_layers = gthree_object_get_layer_mask (GTHREE_OBJECT (camera));
  g_autoptr(GthreeRenderTarget) current_render_target =
                saved_target ? g_object_ref (saved_target) : NULL;

  gthree_debug_push ("rendering shadow maps");

  for (GList *l = shadow_lights; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      GthreeLightShadow *shadow = gthree_light_get_shadow (light);
      gboolean point = GTHREE_IS_POINT_LIGHT (light);

      if (shadow == NULL)
        continue;

      GthreeRenderTarget *old_map = gthree_light_shadow_get_map (shadow);
      if (point && type == GTHREE_SHADOW_MAP_TYPE_VSM)
        {
          if (old_map)
            gthree_light_shadow_set_map (shadow, NULL);
          continue;
        }

      gboolean incompatible = old_map && gthree_light_shadow_get_map_type (shadow) != type;
      gboolean needs_storage =
          old_map && !gthree_resource_is_realized_for (GTHREE_RESOURCE (old_map), renderer);
      if (!incompatible && !needs_storage &&
          (!update || (!gthree_light_shadow_get_auto_update (shadow) &&
                       !gthree_light_shadow_get_needs_update (shadow))))
        continue;

      int width = MIN (gthree_light_shadow_get_map_width (shadow), shadows->max_texture_size);
      int height = MIN (gthree_light_shadow_get_map_height (shadow), shadows->max_texture_size);
      if (point)
        width = height = MIN (width, shadows->max_cube_map_size);

      g_autoptr(GthreeRenderTarget) map = old_map && !incompatible
                                              ? g_object_ref (old_map)
                                              : new_shadow_target (type, point, width, height);
      if (gthree_render_target_get_width (map) != width ||
          gthree_render_target_get_height (map) != height)
        gthree_render_target_set_size (map, width, height);

      GthreeCamera *shadow_camera = gthree_light_shadow_get_camera (shadow);
      if (point && gthree_point_light_get_distance (GTHREE_POINT_LIGHT (light)) > 0)
        gthree_camera_set_far (shadow_camera,
                               gthree_point_light_get_distance (GTHREE_POINT_LIGHT (light)));
      if (GTHREE_IS_SPOT_LIGHT_SHADOW (shadow))
        gthree_spot_light_shadow_update (GTHREE_SPOT_LIGHT_SHADOW (shadow),
                                         GTHREE_SPOT_LIGHT (light), width, height);

      gthree_debug_push ("shadow maps light %p", light);

      graphene_matrix_t *shadowMatrix = gthree_light_shadow_get_matrix (shadow);

      graphene_vec4_t _lightPositionWorld4;
      graphene_matrix_get_row (gthree_object_get_world_matrix (GTHREE_OBJECT (light)), 3,
                               &_lightPositionWorld4);
      graphene_vec3_t _lightPositionWorld;
      graphene_vec4_get_xyz (&_lightPositionWorld4, &_lightPositionWorld);

      gthree_object_set_position (GTHREE_OBJECT (shadow_camera), &_lightPositionWorld);

      if (point)
        {
          // for point lights we set the shadow matrix to be a translation-only matrix
          // equal to inverse of the light's position
          graphene_point3d_t p;
          graphene_matrix_init_translate (
              shadowMatrix, graphene_point3d_init (&p, -graphene_vec3_get_x (&_lightPositionWorld),
                                                   -graphene_vec3_get_y (&_lightPositionWorld),
                                                   -graphene_vec3_get_z (&_lightPositionWorld)));
        }
      else
        {
          g_autoptr(GthreeObject) light_target = NULL;
          g_object_get (light, "target", &light_target, NULL);

          graphene_vec4_t _lookTarget;
          graphene_matrix_get_row (gthree_object_get_world_matrix (light_target), 3, &_lookTarget);

          graphene_point3d_t p;
          gthree_object_look_at_xyz (
              GTHREE_OBJECT (shadow_camera), graphene_vec4_get_x (&_lookTarget),
              graphene_vec4_get_y (&_lookTarget), graphene_vec4_get_z (&_lookTarget));
          gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
          gthree_camera_update_matrix (shadow_camera);

          // compute shadow matrix
          graphene_matrix_init_scale (shadowMatrix, 0.5, 0.5, 0.5);
          graphene_matrix_translate (shadowMatrix, graphene_point3d_init (&p, 0.5, 0.5, 0.5));

          graphene_matrix_multiply (gthree_camera_get_projection_matrix (shadow_camera),
                                    shadowMatrix, shadowMatrix);
          graphene_matrix_multiply (gthree_camera_get_world_inverse_matrix (shadow_camera),
                                    shadowMatrix, shadowMatrix);
        }

      gboolean success = TRUE;
      int face_count = point ? 6 : 1;
      for (int face = 0; face < face_count && success; face++)
        {
          if (point)
            {
              graphene_vec3_t look_target;
              graphene_vec3_add (&_lightPositionWorld, &shadows->cube_directions[face],
                                 &look_target);
              gthree_object_set_up (GTHREE_OBJECT (shadow_camera), &shadows->cube_ups[face]);
              gthree_object_look_at (GTHREE_OBJECT (shadow_camera), &look_target);
              gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
              gthree_camera_update_matrix (shadow_camera);
            }

          success = gthree_renderer_set_render_target (renderer, map, face, 0, NULL);
          if (!success)
            break;

          gthree_gl_state_set_depth_test (shadows->state, TRUE);
          gthree_gl_state_set_depth_write (shadows->state, TRUE);
          gthree_renderer_clear (renderer, TRUE, TRUE, FALSE);

          graphene_matrix_t projection;
          graphene_frustum_t frustum;
          gthree_camera_get_proj_screen_matrix (shadow_camera, &projection);
          graphene_frustum_init_from_matrix (&frustum, &projection);
          shadow_map_render_object (shadows, GTHREE_OBJECT (scene), camera_layers, &frustum,
                                    shadow_camera, &_lightPositionWorld, type, point);
          success = !gthree_renderer_has_render_error (renderer);
        }

      if (success && type == GTHREE_SHADOW_MAP_TYPE_VSM)
        success = blur_variance_map (shadows, shadow, map, width, height);

      gthree_debug_pop ();
      if (!success)
        break;

      gthree_light_shadow_set_map (shadow, map);
      gthree_light_shadow_set_map_type (shadow, type);
      gthree_light_shadow_set_needs_update (shadow, FALSE);
    }

  if (shadows->type == type && !gthree_renderer_has_render_error (renderer))
    shadows->needs_update = FALSE;

  gthree_renderer_set_render_target (renderer, current_render_target, current_active_cube_face,
                                     current_active_mipmap_level, NULL);
  gthree_debug_pop ();
}
