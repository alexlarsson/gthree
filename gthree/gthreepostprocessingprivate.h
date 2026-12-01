#ifndef __GTHREE_POSTPROCESSING_PRIVATE_H__
#define __GTHREE_POSTPROCESSING_PRIVATE_H__

#include "gthreepass.h"
#include "gthreeshadermaterial.h"

static inline GthreeUniforms *
gthree_postprocessing_uniforms (GthreeShaderMaterial *material)
{
  return gthree_shader_get_uniforms (gthree_shader_material_get_shader (material));
}

GthreeShaderMaterial *gthree_postprocessing_material (const char *name,
                                                      const char *fragment,
                                                      GthreeUniformsDefinition *definitions,
                                                      int n_definitions);
GthreeRenderTarget *gthree_postprocessing_target (int width, int height);
gboolean gthree_postprocessing_draw (GthreePass *quad,
                                     GthreeShaderMaterial *material,
                                     GthreeRenderer *renderer,
                                     GthreeRenderTarget *target);

#endif
