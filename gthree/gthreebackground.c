#include "gthreebackgroundprivate.h"
#include "gthreerenderlistprivate.h"
#include "gthreeprivate.h"
#include "gthreeobjectprivate.h"
#include "gthreescene.h"
#include "gthreeshadermaterial.h"
#include "gthreeprimitives.h"
#include "gthreeenvironmentprivate.h"

struct _GthreeBackground {
  GthreeRenderer *renderer;
  GthreeBindingStates *bindings;
  GthreeMesh *box;
  GthreeMesh *plane;
  GthreeTexture *texture;
};

GthreeBackground *
gthree_background_new (GthreeRenderer *renderer, GthreeBindingStates *bindings)
{
  GthreeBackground *background = g_new0 (GthreeBackground, 1);
  background->renderer = renderer;
  background->bindings = bindings;
  return background;
}

void
gthree_background_free (GthreeBackground *background)
{
  g_clear_object (&background->box);
  g_clear_object (&background->plane);
  g_clear_object (&background->texture);
  g_free (background);
}

GthreeBackgroundClear
gthree_background_get_clear (GthreeScene *scene, const graphene_vec3_t *color, float alpha)
{
  const graphene_vec3_t *scene_color = gthree_scene_get_background_color (scene);
  float scene_alpha = gthree_scene_get_background_alpha (scene);
  return (GthreeBackgroundClear){ .color = scene_color ? *scene_color : *color,
                                  .alpha = scene_alpha >= 0 ? scene_alpha : alpha,
                                  .force_clear = scene_color != NULL };
}

static void
before_render_bg_cube (GthreeObject *object,
                       GthreeRenderer *renderer,
                       GthreeScene *scene,
                       GthreeCamera *camera,
                       gpointer user_data)
{
  const graphene_matrix_t *camera_world_matrix;
  graphene_matrix_t m;
  graphene_point3d_t camera_offset;

  camera_world_matrix = gthree_object_get_world_matrix (GTHREE_OBJECT (camera));

  camera_offset.x = graphene_matrix_get_x_translation (camera_world_matrix);
  camera_offset.y = graphene_matrix_get_y_translation (camera_world_matrix);
  camera_offset.z = graphene_matrix_get_z_translation (camera_world_matrix);

  graphene_matrix_init_translate (&m, &camera_offset);

  gthree_object_set_world_matrix (object, &m);
}

void
gthree_background_update (GthreeBackground *background, GthreeScene *scene, GthreeRenderList *list)
{
  GthreeRenderer *renderer = background->renderer;
  GthreeTexture *bg_texture = gthree_scene_get_background_texture (scene);
  GthreeMesh *bg_mesh = NULL;

  if (bg_texture && gthree_texture_is_cube_mapping (bg_texture))
    {
      if (background->box == NULL)
        {
          g_autoptr(GthreeGeometry) geometry = NULL;
          g_autoptr(GthreeShaderMaterial) shader_material = NULL;
          g_autoptr(GthreeShader) shader = NULL;
          GthreeMesh *box_mesh;

          shader = gthree_clone_shader_from_library ("cube");
          g_assert (shader != NULL);

          shader_material = gthree_shader_material_new (shader);
          gthree_material_set_allow_override (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_test (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_write (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_side (GTHREE_MATERIAL (shader_material), GTHREE_SIDE_BACK);
          gthree_material_set_fog (GTHREE_MATERIAL (shader_material), FALSE);

          geometry = gthree_geometry_new_box (10, 10, 10, 1, 1, 1);

          box_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (shader_material));

          gthree_object_set_matrix_auto_update (GTHREE_OBJECT (box_mesh), FALSE);
          gthree_object_set_before_render_callback (GTHREE_OBJECT (box_mesh), before_render_bg_cube,
                                                    NULL, NULL);

          background->box = box_mesh;
        }

      if (background->texture != bg_texture)
        {
          GthreeMaterial *material = gthree_mesh_get_material (background->box, 0);
          GthreeShader *shader = gthree_material_get_shader (material);
          GthreeUniforms *uniforms = gthree_shader_get_uniforms (shader);
          GthreeUniform *uni = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (tCube));
          g_assert (uni != NULL);

          gthree_uniform_set_texture (uni, bg_texture);
          g_clear_object (&background->texture);
          background->texture = g_object_ref (bg_texture);

          gthree_material_set_needs_update (material);
        }

      GthreeMaterial *material = gthree_mesh_get_material (background->box, 0);
      GthreeUniforms *uniforms = gthree_shader_get_uniforms (gthree_material_get_shader (material));
      graphene_matrix_t rotation;
      gthree_environment_rotation_matrix (gthree_scene_get_background_rotation (scene), bg_texture,
                                          &rotation);
      gthree_uniforms_setq_matrix3 (uniforms, GTHREE_QUARK (backgroundRotation), &rotation);
      bg_mesh = background->box;
    }
  else if (bg_texture && GTHREE_IS_TEXTURE (bg_texture))
    {
      if (background->plane == NULL)
        {
          g_autoptr(GthreeGeometry) geometry = NULL;
          g_autoptr(GthreeShaderMaterial) shader_material = NULL;
          g_autoptr(GthreeShader) shader = NULL;
          GthreeMesh *plane_mesh;

          shader = gthree_clone_shader_from_library ("background");
          g_assert (shader != NULL);

          shader_material = gthree_shader_material_new (shader);
          gthree_material_set_allow_override (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_test (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_depth_write (GTHREE_MATERIAL (shader_material), FALSE);
          gthree_material_set_side (GTHREE_MATERIAL (shader_material), GTHREE_SIDE_FRONT);
          gthree_material_set_fog (GTHREE_MATERIAL (shader_material), FALSE);

          geometry = NULL;
          geometry = gthree_geometry_new_plane (2, 2, 1, 1);

          plane_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (shader_material));

          background->plane = plane_mesh;
        }

      if (background->texture != bg_texture)
        {
          GthreeMaterial *material = gthree_mesh_get_material (background->plane, 0);
          GthreeShader *shader = gthree_material_get_shader (material);
          GthreeUniforms *uniforms = gthree_shader_get_uniforms (shader);
          GthreeUniform *uni = gthree_uniforms_lookup (uniforms, GTHREE_QUARK (t2D));
          g_assert (uni != NULL);

          gthree_uniform_set_texture (uni, bg_texture);
          g_clear_object (&background->texture);
          background->texture = g_object_ref (bg_texture);

          /* TODO: Handle uvTransform for texture */

          gthree_material_set_needs_update (material);
        }

      bg_mesh = background->plane;
    }

  if (bg_mesh != NULL)
    {
      gthree_material_set_tone_mapped (gthree_mesh_get_material (bg_mesh, 0),
                                       gthree_texture_get_encoding (bg_texture) !=
                                           GTHREE_ENCODING_FORMAT_SRGB);
      gthree_binding_states_reset (background->bindings);
      gthree_object_update (GTHREE_OBJECT (bg_mesh), renderer);

      list->use_background = TRUE;
      list->current_z = 0;
      gthree_object_fill_render_list (GTHREE_OBJECT (bg_mesh), list);
      list->use_background = FALSE;
    }
}
