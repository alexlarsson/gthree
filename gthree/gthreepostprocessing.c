#include "gthreepostprocessingprivate.h"
#include "gthree-resources.h"
#include "gthreerenderer.h"
#include "gthreescene.h"
#include "gthreemesh.h"
#include "gthreeline.h"
#include "gthreepoints.h"
#include "gthreesprite.h"
#include "gthreeprivate.h"

GthreeShader *
gthree_postprocessing_shader (const char *name,
                              const char *fragment,
                              GthreeUniformsDefinition *definitions,
                              int n_definitions)
{
  gthree_register_resource ();
  g_autofree char *path = g_strdup_printf ("/org/gnome/gthree/shader_lib/%s", fragment);
  g_autoptr(GBytes) source = g_resources_lookup_data (path, 0, NULL);
  g_autoptr(GthreeUniforms) uniforms =
                gthree_uniforms_new_from_definitions (definitions, n_definitions);
  GthreeShader *shader = gthree_shader_new (
      NULL, uniforms,
      "varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position, 1.0); }",
      g_bytes_get_data (source, NULL));
  gthree_shader_set_name (shader, name);
  return shader;
}

GthreeShaderMaterial *
gthree_postprocessing_material (const char *name,
                                const char *fragment,
                                GthreeUniformsDefinition *definitions,
                                int n_definitions)
{
  g_autoptr(GthreeShader) shader =
      gthree_postprocessing_shader (name, fragment, definitions, n_definitions);
  GthreeShaderMaterial *material = gthree_shader_material_new (shader);
  gthree_material_set_depth_test (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (material), GTHREE_BLEND_NO, 0, 0, 0);
  return material;
}

/**
 * gthree_fxaa_pass_new:
 *
 * Creates a fast approximate anti-aliasing pass. In an effect composer,
 * place it after the output pass to detect edges in the display colors.
 * The renderer's effects list can also apply it to the linear image.
 *
 * Returns: (transfer full): an FXAA pass
 */
GthreePass *
gthree_fxaa_pass_new (void)
{
  GthreeUniformsDefinition definitions[] = {
    { "tDiffuse", GTHREE_UNIFORM_TYPE_TEXTURE, NULL },
  };
  g_autoptr(GthreeShader) shader =
      gthree_postprocessing_shader ("fxaa", "fxaa_frag.glsl", definitions,
                                    G_N_ELEMENTS (definitions));
  return gthree_shader_pass_new (shader, NULL);
}

GthreeRenderTarget *
gthree_postprocessing_target (int width, int height)
{
  GthreeRenderTarget *target = gthree_render_target_new (MAX (1, width), MAX (1, height));
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (target, FALSE);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  return target;
}

gboolean
gthree_postprocessing_draw (GthreePass *quad,
                            GthreeShaderMaterial *material,
                            GthreeRenderer *renderer,
                            GthreeRenderTarget *target)
{
  if (!gthree_renderer_set_render_target (renderer, target, 0, 0, NULL))
    return FALSE;
  gthree_fullscreen_quad_pass_set_material (GTHREE_FULLSCREEN_QUAD_PASS (quad),
                                            GTHREE_MATERIAL (material));
  gthree_pass_render (quad, renderer, NULL, NULL, 0, FALSE, FALSE);
  return TRUE;
}

GthreeRenderTarget *
gthree_postprocessing_scene_target (int width, int height)
{
  GthreeRenderTarget *target = gthree_postprocessing_target (width, height);
  gthree_render_target_set_depth_buffer (target, TRUE);
  g_autoptr(GthreeTexture) depth =
                gthree_texture_new_empty (width, height, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_min_filter (depth, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (depth, GTHREE_FILTER_NEAREST);
  gthree_texture_set_depth_compare (depth, FALSE);
  gthree_render_target_set_depth_texture (target, depth);
  GthreeTexture *color = gthree_render_target_get_texture (target);
  gthree_texture_set_min_filter (color, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (color, GTHREE_FILTER_NEAREST);
  return target;
}

typedef struct {
  GthreeObject *object;
  guint32 mask;
} ObjectMask;

typedef struct {
  GArray *masks;
  GHashTable *selection;
  gboolean invert;
} SceneFilter;

static gboolean
filter_object (GthreeObject *object, gpointer data)
{
  SceneFilter *filter = data;
  gboolean hide = GTHREE_IS_LINE (object) || GTHREE_IS_POINTS (object) || GTHREE_IS_SPRITE (object);
  if (GTHREE_IS_MESH (object) && filter->selection)
    hide = g_hash_table_contains (filter->selection, object) == filter->invert;
  if (hide)
    {
      ObjectMask mask = { g_object_ref (object), gthree_object_get_layer_mask (object) };
      g_array_append_val (filter->masks, mask);
      gthree_object_set_layer (object, 0);
      gthree_object_disable_layer (object, 0);
    }
  return TRUE;
}

gboolean
gthree_postprocessing_render_scene (GthreeRenderer *renderer,
                                    GthreeScene *scene,
                                    GthreeCamera *camera,
                                    GthreeMaterial *material,
                                    GthreeRenderTarget *target,
                                    const graphene_vec3_t *clear_color,
                                    GHashTable *selection,
                                    gboolean invert_selection)
{
  g_autoptr(GthreeMaterial) old_override = NULL;
  g_autoptr(GthreeTexture) old_background = NULL;
  g_set_object (&old_override, gthree_scene_get_override_material (scene));
  g_set_object (&old_background, gthree_scene_get_background_texture (scene));
  const graphene_vec3_t *background = gthree_scene_get_background_color (scene);
  gboolean had_background = background != NULL;
  graphene_vec3_t background_color;
  if (background)
    background_color = *background;
  graphene_vec3_t old_clear = *gthree_renderer_get_clear_color (renderer);
  float old_alpha = gthree_renderer_get_clear_alpha (renderer);
  gboolean old_auto = gthree_renderer_get_autoclear (renderer);
  gboolean old_shadows = gthree_renderer_get_shadow_map_enabled (renderer);
  GthreeToneMapping old_tone = gthree_renderer_get_tone_mapping (renderer);
  g_autoptr(GArray) masks = g_array_new (FALSE, FALSE, sizeof (ObjectMask));
  SceneFilter filter = { masks, selection, invert_selection };
  gthree_object_traverse (GTHREE_OBJECT (scene), filter_object, &filter);
  gthree_scene_set_background_color (scene, NULL);
  gthree_scene_set_background_texture (scene, NULL);
  gthree_scene_set_override_material (scene, material);
  gthree_renderer_set_autoclear (renderer, FALSE);
  gthree_renderer_set_shadow_map_enabled (renderer, FALSE);
  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_NONE);
  gthree_renderer_set_clear_color (renderer, clear_color);
  gthree_renderer_set_clear_alpha (renderer, 1);
  gboolean result = gthree_renderer_set_render_target (renderer, target, 0, 0, NULL);
  if (result)
    {
      gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);
      result = gthree_renderer_render (renderer, scene, camera, NULL);
    }
  gthree_scene_set_override_material (scene, old_override);
  gthree_scene_set_background_color (scene, had_background ? &background_color : NULL);
  gthree_scene_set_background_texture (scene, old_background);
  gthree_renderer_set_clear_color (renderer, &old_clear);
  gthree_renderer_set_clear_alpha (renderer, old_alpha);
  gthree_renderer_set_autoclear (renderer, old_auto);
  gthree_renderer_set_shadow_map_enabled (renderer, old_shadows);
  gthree_renderer_set_tone_mapping (renderer, old_tone);
  for (guint i = 0; i < masks->len; i++)
    {
      ObjectMask *mask = &g_array_index (masks, ObjectMask, i);
      gthree_object_set_layer (mask->object, 0);
      gthree_object_disable_layer (mask->object, 0);
      for (guint bit = 0; bit < 32; bit++)
        if (mask->mask & (1u << bit))
          gthree_object_enable_layer (mask->object, bit);
      g_object_unref (mask->object);
    }
  return result;
}
