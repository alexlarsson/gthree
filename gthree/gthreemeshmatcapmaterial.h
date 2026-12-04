#ifndef __GTHREE_MESH_MATCAP_MATERIAL_H__
#define __GTHREE_MESH_MATCAP_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemeshmaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_MESH_MATCAP_MATERIAL (gthree_mesh_matcap_material_get_type ())
#define GTHREE_MESH_MATCAP_MATERIAL(inst)                                                          \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_MESH_MATCAP_MATERIAL, GthreeMeshMatcapMaterial))
#define GTHREE_IS_MESH_MATCAP_MATERIAL(inst)                                                       \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_MESH_MATCAP_MATERIAL))

struct _GthreeMeshMatcapMaterial {
  GthreeMeshMaterial parent;
};

typedef struct {
  GthreeMeshMaterialClass parent_class;

} GthreeMeshMatcapMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeMeshMatcapMaterial, g_object_unref)

GTHREE_API
GType gthree_mesh_matcap_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeMeshMatcapMaterial *gthree_mesh_matcap_material_new (void);

GTHREE_API
const graphene_vec3_t *gthree_mesh_matcap_material_get_color (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_color (GthreeMeshMatcapMaterial *material,
                                            const graphene_vec3_t *value);

/**
 * gthree_mesh_matcap_material_get_matcap:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_matcap_material_get_matcap (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_matcap:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_matcap (GthreeMeshMatcapMaterial *material,
                                             GthreeTexture *value);

/**
 * gthree_mesh_matcap_material_get_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_matcap_material_get_map (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_map (GthreeMeshMatcapMaterial *material, GthreeTexture *value);

/**
 * gthree_mesh_matcap_material_get_alpha_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_matcap_material_get_alpha_map (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_alpha_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_alpha_map (GthreeMeshMatcapMaterial *material,
                                                GthreeTexture *value);

/**
 * gthree_mesh_matcap_material_get_bump_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_matcap_material_get_bump_map (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_bump_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_bump_map (GthreeMeshMatcapMaterial *material,
                                               GthreeTexture *value);

GTHREE_API
float gthree_mesh_matcap_material_get_bump_scale (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_bump_scale (GthreeMeshMatcapMaterial *material, float value);

/**
 * gthree_mesh_matcap_material_get_normal_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_matcap_material_get_normal_map (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_normal_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_normal_map (GthreeMeshMatcapMaterial *material,
                                                 GthreeTexture *value);

GTHREE_API
GthreeNormalMapType
gthree_mesh_matcap_material_get_normal_map_type (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_normal_map_type (GthreeMeshMatcapMaterial *material,
                                                      GthreeNormalMapType value);

GTHREE_API
const graphene_vec2_t *
gthree_mesh_matcap_material_get_normal_scale (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_normal_scale (GthreeMeshMatcapMaterial *material,
                                                   const graphene_vec2_t *value);

/**
 * gthree_mesh_matcap_material_get_displacement_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *
gthree_mesh_matcap_material_get_displacement_map (GthreeMeshMatcapMaterial *material);
/**
 * gthree_mesh_matcap_material_set_displacement_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_matcap_material_set_displacement_map (GthreeMeshMatcapMaterial *material,
                                                       GthreeTexture *value);

GTHREE_API
float gthree_mesh_matcap_material_get_displacement_scale (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_displacement_scale (GthreeMeshMatcapMaterial *material,
                                                         float value);

GTHREE_API
float gthree_mesh_matcap_material_get_displacement_bias (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_displacement_bias (GthreeMeshMatcapMaterial *material,
                                                        float value);

GTHREE_API
gboolean gthree_mesh_matcap_material_get_flat_shading (GthreeMeshMatcapMaterial *material);
GTHREE_API
void gthree_mesh_matcap_material_set_flat_shading (GthreeMeshMatcapMaterial *material,
                                                   gboolean value);

G_END_DECLS

#endif
