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
  shadows->draw_item = draw_item;
  shadows->type = GTHREE_SHADOW_MAP_TYPE_PCF;
  shadows->enabled = FALSE;
  shadows->auto_update = TRUE;
  shadows->needs_update = FALSE;

  graphene_vec3_init (&shadows->cube_directions[0],  1,  0,  0);
  graphene_vec3_init (&shadows->cube_directions[1], -1,  0,  0);
  graphene_vec3_init (&shadows->cube_directions[2],  0,  0,  1);
  graphene_vec3_init (&shadows->cube_directions[3],  0,  0, -1);
  graphene_vec3_init (&shadows->cube_directions[4],  0,  1,  0);
  graphene_vec3_init (&shadows->cube_directions[5],  0, -1,  0);

  graphene_vec3_init (&shadows->cube_ups[0],  0,  1,  0);
  graphene_vec3_init (&shadows->cube_ups[1],  0,  1,  0);
  graphene_vec3_init (&shadows->cube_ups[2],  0,  1,  0);
  graphene_vec3_init (&shadows->cube_ups[3],  0,  1,  0);
  graphene_vec3_init (&shadows->cube_ups[4],  0,  0,  1);
  graphene_vec3_init (&shadows->cube_ups[5],  0,  0, -1);
}

void
gthree_shadow_map_clear (GthreeShadowMap *shadows)
{
  g_clear_pointer (&shadows->depth_materials, g_ptr_array_unref);
  g_clear_pointer (&shadows->distance_materials, g_ptr_array_unref);
}

#define SHADER_MAP_MORPHING_FLAG (1<<0)
#define SHADER_MAP_SKINNING_FLAG (1<<1)

static GthreeMaterial *
get_depth_material (GthreeShadowMap *shadows,
                  GthreeObject *object,
                  GthreeGeometry *geometry,
                  GthreeMaterial *material,
                  gboolean isPointLight,
                  const graphene_vec3_t *lightPositionWorld,
                  float shadowCameraNear,
                  float shadowCameraFar)
{
  GthreeMaterial *result = NULL;
  GthreeMaterial *customMaterial = NULL;
  GPtrArray *materialVariants = NULL;

  if (shadows->depth_materials == NULL)
    {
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

  materialVariants = shadows->depth_materials;
#ifdef TODO
  var customMaterial = object.customDepthMaterial;
#endif

  if (isPointLight)
    {
      materialVariants = shadows->distance_materials;
#ifdef TODO
      customMaterial = object.customDistanceMaterial;
#endif
    }

  if (!customMaterial)
    {
      gboolean useMorphing = FALSE;
      gboolean useSkinning = FALSE;
      int variantIndex = 0;

      if (GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_morph_targets (GTHREE_MESH_MATERIAL (material)))
        {
          GPtrArray *morphPosition = gthree_geometry_get_morph_attributes (geometry, "position");
          useMorphing = morphPosition != NULL && morphPosition->len > 0;
        }

      if (GTHREE_IS_SKINNED_MESH (object) &&
          GTHREE_IS_MESH_MATERIAL (material) && !gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material)))
          g_warning ("GThreeSkinnedMesh with material.skinning set to false: %p", object);

      useSkinning =
        GTHREE_IS_SKINNED_MESH (object) &&
        GTHREE_IS_MESH_MATERIAL (material) && gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material));

      if (useMorphing)
        variantIndex |= SHADER_MAP_MORPHING_FLAG;
      if (useSkinning)
        variantIndex |= SHADER_MAP_SKINNING_FLAG;

      result = g_ptr_array_index (materialVariants, variantIndex);
    }
  else
    {
      result = customMaterial;
    }

#ifdef TODO
  if ( _renderer.localClippingEnabled &&
       material.clipShadows === true &&
       material.clippingPlanes.length !== 0 ) {
    // in this case we need a unique material instance reflecting the
    // appropriate state

    var keyA = result.uuid, keyB = material.uuid;
    var materialsForVariant = _materialCache[ keyA ];

    if ( materialsForVariant === undefined ) {
      materialsForVariant = {};
      _materialCache[ keyA ] = materialsForVariant;
    }

    var cachedMaterial = materialsForVariant[ keyB ];
    if ( cachedMaterial === undefined ) {
      cachedMaterial = result.clone();
      materialsForVariant[ keyB ] = cachedMaterial;
    }

    result = cachedMaterial;
  }
#endif

  gthree_material_set_is_visible (result, gthree_material_get_is_visible (material));
  if (GTHREE_MESH_MATERIAL (material))
    gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (result),
                                           gthree_mesh_material_get_is_wireframe (GTHREE_MESH_MATERIAL (material)));

#ifdef TODO
  result.side = ( material.shadowSide != null ) ? material.shadowSide : shadowSide[ material.side ];
#endif

#ifdef TODO
  result.clipShadows = material.clipShadows;
  result.clippingPlanes = material.clippingPlanes;
  result.clipIntersection = material.clipIntersection;
#endif

#ifdef TODO
  result.wireframeLinewidth = material.wireframeLinewidth;
  result.linewidth = material.linewidth;
#endif

  if (isPointLight && GTHREE_IS_MESH_DISTANCE_MATERIAL (result))
    {
      gthree_mesh_distance_material_set_reference_point (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                         lightPositionWorld);
      gthree_mesh_distance_material_set_near_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                       shadowCameraNear);
      gthree_mesh_distance_material_set_far_distance (GTHREE_MESH_DISTANCE_MATERIAL (result),
                                                      shadowCameraFar);
    }

  return result;
}

static void
shadow_map_render_object (GthreeShadowMap *shadows,
                          GthreeObject *object,
                          GthreeCamera *camera,
                          graphene_frustum_t *frustum,
                          GthreeCamera *shadow_camera,
                          const graphene_vec3_t *_lightPositionWorld,
                          gboolean is_point_light)
{
  GthreeRenderer *renderer = shadows->renderer;
  GthreeObject *child;
  GthreeObjectIter iter;

  if (!gthree_object_get_visible (object))
    return;

  if (gthree_object_check_layer (object, gthree_object_get_layer_mask (GTHREE_OBJECT (camera))) &&
      (GTHREE_IS_MESH (object) || GTHREE_IS_LINE (object) || GTHREE_IS_POINTS (object)))
    {
      if (gthree_object_get_cast_shadow (object) &&
          (!gthree_object_get_is_frustum_culled (object) || gthree_object_is_in_frustum (object, frustum)))
        {
          GthreeGeometry *geometry = NULL;
          GthreeMaterial *material = NULL;
          gboolean uses_groups = FALSE;

          gthree_object_update_matrix_view (object, gthree_camera_get_world_inverse_matrix (shadow_camera));
          gthree_binding_states_reset (shadows->bindings);
          gthree_object_update (object, renderer);

          // TODO: Abstract this out into vfuncs
          if (GTHREE_IS_MESH (object))
            {
              // TODO: Handle multi material
              geometry = gthree_mesh_get_geometry (GTHREE_MESH (object));
              uses_groups = gthree_mesh_get_n_materials (GTHREE_MESH (object)) > 1;
              material = gthree_mesh_get_material (GTHREE_MESH (object), 0);
            }
          else
            {
              g_warning ("Unsupported object type for shadows: %s", g_type_name_from_instance ((gpointer)object));
            }

          if (uses_groups)
            {
#ifdef TODO
              var groups = geometry.groups;

              for ( var k = 0, kl = groups.length; k < kl; k ++ )
                {
                  var group = groups[ k ];
                  var groupMaterial = material[ group.materialIndex ];

                  if ( groupMaterial && groupMaterial.visible )
                    {
                      var depthMaterial = getDepthMaterial( object, groupMaterial, is_point_light, _lightPositionWorld, shadow_camera.near, shadow_camera.far );
                      _renderer.renderBufferDirect( shadow_camera, null, geometry, depthMaterial, object, group );
                    }
                }
#endif
            }
          else if (geometry && material && gthree_material_get_is_visible (material))
            {
              GthreeMaterial *depthMaterial = get_depth_material (shadows, object, geometry, material, is_point_light, _lightPositionWorld,
                                                                gthree_camera_get_near (shadow_camera), gthree_camera_get_far (shadow_camera));
              GthreeRenderListItem item = { object, geometry, depthMaterial, NULL, 0.0, 0 };
              shadows->draw_item (renderer, shadow_camera, NULL, depthMaterial, &item, FALSE);
            }
        }
    }

  gthree_object_iter_init (&iter, object);
  while (gthree_object_iter_next (&iter, &child))
    shadow_map_render_object (shadows, child, camera, frustum, shadow_camera, _lightPositionWorld, is_point_light);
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
  gthree_gl_state_set_blending (shadows->state, GTHREE_BLEND_NO, 0, 0, 0);
  gthree_gl_state_set_depth_test (shadows->state, TRUE);

  gthree_gl_state_set_clear_color (shadows->state, graphene_vec3_init (&c, 1, 1, 1), 1,
                                   gthree_renderer_get_output_color_space (renderer));

#ifdef TODO
  _state.setScissorTest( false );
#endif

  // render depth map
  for (l = shadow_lights; l != NULL; l = l->next)
    {
      GthreeLight *light = l->data;
      GthreeLightShadow *shadow = gthree_light_get_shadow (light);
      graphene_vec4_t cube2DViewPorts[6];

      if (shadow == NULL)
        {
          g_warning ("light has no shadow.");
          continue;
        }

      GthreeCamera *shadow_camera = gthree_light_shadow_get_camera (shadow);

      int shadow_map_width = MIN (gthree_light_shadow_get_map_width (shadow), shadows->max_texture_size);
      int shadow_map_height = MIN (gthree_light_shadow_get_map_height (shadow), shadows->max_texture_size);

      gthree_debug_push ("shadow maps light %p", light);

      if (GTHREE_IS_POINT_LIGHT (light))
        {
          int vpWidth = shadow_map_width;
          int vpHeight = shadow_map_height;

          // These viewports map a cube-map onto a 2D texture with the
          // following orientation:
          //
          //  xzXZ
          //   y Y
          //
          // X - Positive x direction
          // x - Negative x direction
          // Y - Positive y direction
          // y - Negative y direction
          // Z - Positive z direction
          // z - Negative z direction

          // positive X
          graphene_vec4_init (&cube2DViewPorts[0],
                              vpWidth * 2, vpHeight, vpWidth, vpHeight);
          // negative X
          graphene_vec4_init (&cube2DViewPorts[1],
                              0, vpHeight, vpWidth, vpHeight );
          // positive Z
          graphene_vec4_init (&cube2DViewPorts[2],
                              vpWidth * 3, vpHeight, vpWidth, vpHeight );
          // negative Z
          graphene_vec4_init (&cube2DViewPorts[3],
                              vpWidth, vpHeight, vpWidth, vpHeight );
          // positive Y
          graphene_vec4_init (&cube2DViewPorts[4],
                              vpWidth * 3, 0, vpWidth, vpHeight );
          // negative Y
          graphene_vec4_init (&cube2DViewPorts[5],
                              vpWidth, 0, vpWidth, vpHeight );

          shadow_map_width *= 4;
          shadow_map_height *= 2;
        }

      GthreeRenderTarget *shadow_map = gthree_light_shadow_get_map (shadow);

      if (shadow_map == NULL)
        {
          shadow_map = gthree_render_target_new (shadow_map_width, shadow_map_height);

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

      if (GTHREE_IS_SPOT_LIGHT_SHADOW (shadow))
        gthree_spot_light_shadow_update (GTHREE_SPOT_LIGHT_SHADOW (shadow), GTHREE_SPOT_LIGHT (light));

      graphene_matrix_t *shadowMatrix = gthree_light_shadow_get_matrix (shadow);

      graphene_vec4_t _lightPositionWorld4;
      graphene_matrix_get_row (gthree_object_get_world_matrix (GTHREE_OBJECT (light)),
                               3, &_lightPositionWorld4);
      graphene_vec3_t _lightPositionWorld;
      graphene_vec4_get_xyz (&_lightPositionWorld4, &_lightPositionWorld);

      gthree_object_set_position (GTHREE_OBJECT (shadow_camera), &_lightPositionWorld);

      if (GTHREE_IS_POINT_LIGHT (light))
        {
          faceCount = 6;

          // for point lights we set the shadow matrix to be a translation-only matrix
          // equal to inverse of the light's position
          graphene_point3d_t p;
          graphene_matrix_init_translate (shadowMatrix,
                                          graphene_point3d_init (&p,
                                                                 -graphene_vec3_get_x (&_lightPositionWorld),
                                                                 -graphene_vec3_get_y (&_lightPositionWorld),
                                                                 -graphene_vec3_get_z (&_lightPositionWorld)));
        }
      else
        {
          faceCount = 1;

          g_autoptr(GthreeObject) light_target = NULL;
          g_object_get (light, "target", &light_target, NULL);

          graphene_vec4_t _lookTarget;
          graphene_matrix_get_row (gthree_object_get_world_matrix (light_target),
                                   3, &_lookTarget);

          graphene_point3d_t p;
          gthree_object_look_at_xyz (GTHREE_OBJECT (shadow_camera),
                                     graphene_vec4_get_x (&_lookTarget),
                                     graphene_vec4_get_y (&_lookTarget),
                                     graphene_vec4_get_z (&_lookTarget));
          gthree_object_update_matrix_world (GTHREE_OBJECT (shadow_camera), FALSE);
          gthree_camera_update_matrix (shadow_camera);

          // compute shadow matrix
          graphene_matrix_init_scale (shadowMatrix, 0.5, 0.5, 0.5);
          graphene_matrix_translate (shadowMatrix, graphene_point3d_init (&p, 0.5, 0.5, 0.5));

          graphene_matrix_multiply (gthree_camera_get_projection_matrix (shadow_camera),
                                    shadowMatrix,
                                    shadowMatrix);
          graphene_matrix_multiply (gthree_camera_get_world_inverse_matrix (shadow_camera),
                                    shadowMatrix,
                                    shadowMatrix);
        }

      gthree_renderer_set_render_target (renderer, shadow_map, 0, 0);
      gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);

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

              graphene_vec4_t *vpDimensions = &cube2DViewPorts[face];

              graphene_rect_t viewport;
              graphene_rect_init (&viewport,
                                   graphene_vec4_get_x (vpDimensions),
                                   graphene_vec4_get_y (vpDimensions),
                                   graphene_vec4_get_z (vpDimensions),
                                   graphene_vec4_get_w (vpDimensions));
              gthree_gl_state_set_viewport (shadows->state, &viewport, 1);
            }

          // update camera matrices and frustum
          graphene_matrix_t _projScreenMatrix;
          graphene_frustum_t frustum;

          gthree_camera_get_proj_screen_matrix (shadow_camera, &_projScreenMatrix);
          graphene_frustum_init_from_matrix (&frustum, &_projScreenMatrix);

          // set object matrices & frustum culling
          shadow_map_render_object (shadows, GTHREE_OBJECT (scene), camera, &frustum, shadow_camera,
                                    &_lightPositionWorld,
                                    GTHREE_IS_POINT_LIGHT (light));
        }

      gthree_debug_pop ();
    }

  shadows->needs_update = FALSE;

  gthree_renderer_set_render_target (renderer, current_render_target,
                                     current_active_cube_face,
                                     current_active_mipmap_level);

  gthree_debug_pop ();
}
