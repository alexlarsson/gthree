#include "gthreerawshadermaterial.h"
#include "gthreeprivate.h"

G_DEFINE_TYPE (GthreeRawShaderMaterial, gthree_raw_shader_material, GTHREE_TYPE_SHADER_MATERIAL)

static void
gthree_raw_shader_material_init (GthreeRawShaderMaterial *material)
{
}

static void
set_params (GthreeMaterial *material, GthreeProgramParameters *params)
{
  GTHREE_MATERIAL_CLASS (gthree_raw_shader_material_parent_class)->set_params (material, params);
  params->raw_shader = TRUE;
}

static void
gthree_raw_shader_material_class_init (GthreeRawShaderMaterialClass *klass)
{
  GTHREE_MATERIAL_CLASS (klass)->set_params = set_params;
}

/**
 * gthree_raw_shader_material_new:
 * @shader: GLSL sources, defines and application uniforms
 *
 * Sources declare their own attributes, uniforms and precision. A leading
 * GLSL version directive is preserved when the shader defines are inserted.
 *
 * Returns: (transfer full): a new raw shader material
 */
GthreeRawShaderMaterial *
gthree_raw_shader_material_new (GthreeShader *shader)
{
  g_return_val_if_fail (GTHREE_IS_SHADER (shader), NULL);
  return g_object_new (GTHREE_TYPE_RAW_SHADER_MATERIAL, "shader", shader, NULL);
}
