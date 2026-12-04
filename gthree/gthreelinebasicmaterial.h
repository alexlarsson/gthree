#ifndef __GTHREE_LINE_BASIC_MATERIAL_H__
#define __GTHREE_LINE_BASIC_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreematerial.h>
#include <gthree/gthreetexture.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_BASIC_MATERIAL (gthree_line_basic_material_get_type ())
#define GTHREE_LINE_BASIC_MATERIAL(inst)                                                           \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LINE_BASIC_MATERIAL, GthreeLineBasicMaterial))
#define GTHREE_IS_LINE_BASIC_MATERIAL(inst)                                                        \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LINE_BASIC_MATERIAL))

typedef struct _GthreeLineBasicMaterial {
  GthreeMaterial parent;
} GthreeLineBasicMaterial;

typedef struct {
  GthreeMaterialClass parent_class;

} GthreeLineBasicMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineBasicMaterial, g_object_unref)

GTHREE_API
GType gthree_line_basic_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeLineBasicMaterial *gthree_line_basic_material_new (void);

GTHREE_API
const graphene_vec3_t *gthree_line_basic_material_get_color (GthreeLineBasicMaterial *line_basic);
GTHREE_API
void gthree_line_basic_material_set_color (GthreeLineBasicMaterial *line_basic,
                                           const graphene_vec3_t *color);
GTHREE_API
float gthree_line_basic_material_get_line_width (GthreeLineBasicMaterial *line_basic);
GTHREE_API
void gthree_line_basic_material_set_line_width (GthreeLineBasicMaterial *line_basic,
                                                float line_width);

/**
 * gthree_line_basic_material_get_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_line_basic_material_get_map (GthreeLineBasicMaterial *material);
/**
 * gthree_line_basic_material_set_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_line_basic_material_set_map (GthreeLineBasicMaterial *material, GthreeTexture *value);

G_END_DECLS

#endif /* __GTHREE_LINE_BASICMATERIAL_H__ */
