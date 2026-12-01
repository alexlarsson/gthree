#include "gthreepostprocessingprivate.h"
#include "gthree-resources.h"
#include "gthreerenderer.h"

GthreeShaderMaterial *
gthree_postprocessing_material (const char *name,
                                const char *fragment,
                                GthreeUniformsDefinition *definitions,
                                int n_definitions)
{
  gthree_register_resource ();
  g_autofree char *path = g_strdup_printf ("/org/gnome/gthree/shader_lib/%s", fragment);
  g_autoptr(GBytes) source = g_resources_lookup_data (path, 0, NULL);
  g_autoptr(GthreeUniforms) uniforms =
                gthree_uniforms_new_from_definitions (definitions, n_definitions);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, uniforms,
      "varying vec2 vUv; void main() { vUv = uv; gl_Position = vec4(position, 1.0); }",
      g_bytes_get_data (source, NULL));
  gthree_shader_set_name (shader, name);
  GthreeShaderMaterial *material = gthree_shader_material_new (shader);
  gthree_material_set_depth_test (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (material), FALSE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (material), GTHREE_BLEND_NO, 0, 0, 0);
  return material;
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
