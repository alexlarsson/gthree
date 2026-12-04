#ifndef __GTHREE_SHADOW_MATERIAL_H__
#define __GTHREE_SHADOW_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemeshmaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_SHADOW_MATERIAL (gthree_shadow_material_get_type ())
#define GTHREE_SHADOW_MATERIAL(inst)                                                               \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_SHADOW_MATERIAL, GthreeShadowMaterial))
#define GTHREE_IS_SHADOW_MATERIAL(inst)                                                            \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_SHADOW_MATERIAL))

struct _GthreeShadowMaterial {
  GthreeMeshMaterial parent;
};

typedef struct {
  GthreeMeshMaterialClass parent_class;

} GthreeShadowMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeShadowMaterial, g_object_unref)

GTHREE_API
GType gthree_shadow_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeShadowMaterial *gthree_shadow_material_new (void);

GTHREE_API
const graphene_vec3_t *gthree_shadow_material_get_color (GthreeShadowMaterial *material);
GTHREE_API
void gthree_shadow_material_set_color (GthreeShadowMaterial *material,
                                       const graphene_vec3_t *value);

G_END_DECLS

#endif
