#ifndef __GTHREE_RAW_SHADER_MATERIAL_H__
#define __GTHREE_RAW_SHADER_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreeshadermaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RAW_SHADER_MATERIAL (gthree_raw_shader_material_get_type ())
#define GTHREE_RAW_SHADER_MATERIAL(inst)                                                           \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RAW_SHADER_MATERIAL, GthreeRawShaderMaterial))
#define GTHREE_IS_RAW_SHADER_MATERIAL(inst)                                                        \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RAW_SHADER_MATERIAL))

struct _GthreeRawShaderMaterial {
  GthreeShaderMaterial parent;
};

typedef struct {
  GthreeShaderMaterialClass parent_class;

} GthreeRawShaderMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeRawShaderMaterial, g_object_unref)

GTHREE_API
GType gthree_raw_shader_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeRawShaderMaterial *gthree_raw_shader_material_new (GthreeShader *shader);

G_END_DECLS

#endif
