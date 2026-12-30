#include "gthreeshadowmapprivate.h"
#include "gthreeprivate.h"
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
  else if (side != GTHREE_SIDE_DOUBLE)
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
          shadows, object, geometry, material, point, light_position, shadow_camera);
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
                          gboolean point)
{
  if (!gthree_object_get_visible (object))
    return;

  if (gthree_object_check_layer (object, camera_layers) &&
      (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_POINTS (object)) &&
      gthree_object_get_cast_shadow (object) &&
      (!gthree_object_get_is_frustum_culled (object) ||
       gthree_object_is_in_frustum (object, frustum)))
    draw_shadow_caster (shadows, object, shadow_camera, point, light_position);

  GthreeObject *child;
  GthreeObjectIter iter;
  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    shadow_map_render_object (shadows, child, camera_layers, frustum, shadow_camera, light_position,
                              point);
}

void
gthree_shadow_map_render (GthreeShadowMap *shadows,
                          GthreeScene *scene,
                          GthreeCamera *camera,
                          GList *shadow_lights,
                          GthreeRenderTarget *saved_target,
                          int current_active_cube_face,
                          int current_active_mipmap_level)
{
  g_autoptr(GthreeRenderTarget) current_render_target = NULL;
  GthreeRenderer *renderer = shadows->renderer;
  GList *l;
  int faceCount;
  graphene_vec3_t c;

  if (!shadows->enabled)
    return;

  if (!shadows->auto_update && !shadows->needs_update)
    return;

  if (shadow_lights == NULL)
    return;

  gthree_debug_push ("rendering shadow maps");

  g_set_object (&current_render_target, saved_target);

  // Set GL state for depth map.
  gthree_gl_state_set_depth_test (shadows->state, TRUE);

  gthree_gl_state_set_clear_color (shadows->state, graphene_vec3_init (&c, 1, 1, 1), 1,
                                   gthree_renderer_get_output_color_space (renderer));

#ifdef TODO
  _state.setScissorTest (false);
#endif

  // render depth map
  for (l = shadow_lights; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      GthreeLightShadow *shadow = gthree_light_get_shadow (light);
      gboolean is_point_light = GTHREE_IS_POINT_LIGHT (light);

      if (shadow == NULL)
        {
          g_warning ("light has no shadow.");
          continue;
        }

      GthreeCamera *shadow_camera = gthree_light_shadow_get_camera (shadow);

      int shadow_map_width =
          MIN (gthree_light_shadow_get_map_width (shadow), shadows->max_texture_size);
      int shadow_map_height =
          MIN (gthree_light_shadow_get_map_height (shadow), shadows->max_texture_size);

      gthree_debug_push ("shadow maps light %p", light);

      if (is_point_light)
        shadow_map_height = shadow_map_width = MIN (shadow_map_width, shadows->max_cube_map_size);

      GthreeRenderTarget *shadow_map = gthree_light_shadow_get_map (shadow);

      if (shadow_map == NULL)
        {
          shadow_map = is_point_light
                           ? gthree_render_target_new_cube (shadow_map_width)
                           : gthree_render_target_new (shadow_map_width, shadow_map_height);

          GthreeTexture *texture = gthree_render_target_get_texture (shadow_map);
          gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
          gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);

          GthreeTexture *depth_tex = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
          gthree_texture_set_mag_filter (depth_tex, GTHREE_FILTER_LINEAR);
          gthree_texture_set_min_filter (depth_tex, GTHREE_FILTER_LINEAR);
          gthree_render_target_set_depth_texture (shadow_map, depth_tex);
          gthree_render_target_set_stencil_buffer (shadow_map, FALSE);
          g_object_unref (depth_tex);

          gthree_light_shadow_set_map (shadow, shadow_map);
          g_object_unref (shadow_map);

          gthree_camera_update (shadow_camera);
        }

      if (gthree_render_target_get_width (shadow_map) != shadow_map_width ||
          gthree_render_target_get_height (shadow_map) != shadow_map_height)
        gthree_render_target_set_size (shadow_map, shadow_map_width, shadow_map_height);

      if (is_point_light && gthree_point_light_get_distance (GTHREE_POINT_LIGHT (light)) > 0)
        gthree_camera_set_far (shadow_camera,
                               gthree_point_light_get_distance (GTHREE_POINT_LIGHT (light)));
      gthree_camera_update (shadow_camera);

      if (GTHREE_IS_SPOT_LIGHT_SHADOW (shadow))
        gthree_spot_light_shadow_update (GTHREE_SPOT_LIGHT_SHADOW (shadow),
                                         GTHREE_SPOT_LIGHT (light));

      graphene_matrix_t *shadowMatrix = gthree_light_shadow_get_matrix (shadow);

      graphene_vec4_t _lightPositionWorld4;
      graphene_matrix_get_row (gthree_object_get_world_matrix (GTHREE_OBJECT (light)), 3,
                               &_lightPositionWorld4);
      graphene_vec3_t _lightPositionWorld;
      graphene_vec4_get_xyz (&_lightPositionWorld4, &_lightPositionWorld);

      gthree_object_set_position (GTHREE_OBJECT (shadow_camera), &_lightPositionWorld);

      if (GTHREE_IS_POINT_LIGHT (light))
        {
          faceCount = 6;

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
          faceCount = 1;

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

      // render shadow map for each cube face (if omni-directional) or
      // run a single pass if not
      for (int face = 0; face < faceCount; face++)
        {
          if (GTHREE_IS_POINT_LIGHT (light))
            {
              graphene_vec3_t _lookTarget;
              graphene_vec3_add (gthree_object_get_position (GTHREE_OBJECT (shadow_camera)),
                                 &shadows->cube_directions[face], &_lookTarget);

              gthree_object_set_up (GTHREE_OBJECT (shadow_camera), &shadows->cube_ups[face]);
              gthree_object_look_at (GTHREE_OBJECT (shadow_camera), &_lookTarget);

              gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
              gthree_camera_update_matrix (shadow_camera);
            }

          if (!gthree_renderer_set_render_target (renderer, shadow_map, is_point_light ? face : 0,
                                                  0, NULL))
            break;
          gthree_gl_state_set_depth_write (shadows->state, TRUE);
          gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);

          // update camera matrices and frustum
          graphene_matrix_t _projScreenMatrix;
          graphene_frustum_t frustum;

          gthree_camera_get_proj_screen_matrix (shadow_camera, &_projScreenMatrix);
          graphene_frustum_init_from_matrix (&frustum, &_projScreenMatrix);

          // set object matrices & frustum culling
          shadow_map_render_object (shadows, GTHREE_OBJECT (scene),
                                    gthree_object_get_layer_mask (GTHREE_OBJECT (camera)),
                                    &frustum, shadow_camera, &_lightPositionWorld, is_point_light);
        }

      gthree_debug_pop ();
    }

  shadows->needs_update = FALSE;

  gthree_renderer_set_render_target (renderer, current_render_target, current_active_cube_face,
                                     current_active_mipmap_level, NULL);

  gthree_debug_pop ();
}
