#ifndef __GTHREE_MESH_NORMAL_MATERIAL_H__
#define __GTHREE_MESH_NORMAL_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemeshmaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_MESH_NORMAL_MATERIAL (gthree_mesh_normal_material_get_type ())
#define GTHREE_MESH_NORMAL_MATERIAL(inst)                                                          \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_MESH_NORMAL_MATERIAL, GthreeMeshNormalMaterial))
#define GTHREE_IS_MESH_NORMAL_MATERIAL(inst)                                                       \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_MESH_NORMAL_MATERIAL))

struct _GthreeMeshNormalMaterial {
  GthreeMeshMaterial parent;
};

typedef struct {
  GthreeMeshMaterialClass parent_class;

} GthreeMeshNormalMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeMeshNormalMaterial, g_object_unref)

GTHREE_API
GType gthree_mesh_normal_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeMeshNormalMaterial *gthree_mesh_normal_material_new (void);

GTHREE_API
GthreeShadingType gthree_mesh_normal_material_get_shading_type (GthreeMeshNormalMaterial *normal);
GTHREE_API
void gthree_mesh_normal_material_set_shading_type (GthreeMeshNormalMaterial *normal,
                                                   GthreeShadingType shading_type);

/**
 * gthree_mesh_normal_material_get_bump_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_normal_material_get_bump_map (GthreeMeshNormalMaterial *material);
/**
 * gthree_mesh_normal_material_set_bump_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_normal_material_set_bump_map (GthreeMeshNormalMaterial *material,
                                               GthreeTexture *value);

GTHREE_API
float gthree_mesh_normal_material_get_bump_scale (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_bump_scale (GthreeMeshNormalMaterial *material, float value);

/**
 * gthree_mesh_normal_material_get_normal_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_normal_material_get_normal_map (GthreeMeshNormalMaterial *material);
/**
 * gthree_mesh_normal_material_set_normal_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_normal_material_set_normal_map (GthreeMeshNormalMaterial *material,
                                                 GthreeTexture *value);

GTHREE_API
GthreeNormalMapType
gthree_mesh_normal_material_get_normal_map_type (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_normal_map_type (GthreeMeshNormalMaterial *material,
                                                      GthreeNormalMapType value);

GTHREE_API
const graphene_vec2_t *
gthree_mesh_normal_material_get_normal_scale (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_normal_scale (GthreeMeshNormalMaterial *material,
                                                   const graphene_vec2_t *value);

/**
 * gthree_mesh_normal_material_get_displacement_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *
gthree_mesh_normal_material_get_displacement_map (GthreeMeshNormalMaterial *material);
/**
 * gthree_mesh_normal_material_set_displacement_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_normal_material_set_displacement_map (GthreeMeshNormalMaterial *material,
                                                       GthreeTexture *value);

GTHREE_API
float gthree_mesh_normal_material_get_displacement_scale (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_displacement_scale (GthreeMeshNormalMaterial *material,
                                                         float value);

GTHREE_API
float gthree_mesh_normal_material_get_displacement_bias (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_displacement_bias (GthreeMeshNormalMaterial *material,
                                                        float value);

GTHREE_API
gboolean gthree_mesh_normal_material_get_flat_shading (GthreeMeshNormalMaterial *material);
GTHREE_API
void gthree_mesh_normal_material_set_flat_shading (GthreeMeshNormalMaterial *material,
                                                   gboolean value);

G_END_DECLS

#endif /* __GTHREE_NORMALMATERIAL_H__ */
