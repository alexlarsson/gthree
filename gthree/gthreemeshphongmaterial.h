#ifndef __GTHREE_MESH_PHONG_MATERIAL_H__
#define __GTHREE_MESH_PHONG_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemeshbasicmaterial.h>
#include <gthree/gthreetexture.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_MESH_PHONG_MATERIAL (gthree_mesh_phong_material_get_type ())
#define GTHREE_MESH_PHONG_MATERIAL(inst)                                                           \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_MESH_PHONG_MATERIAL, GthreeMeshPhongMaterial))
#define GTHREE_IS_MESH_PHONG_MATERIAL(inst)                                                        \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_MESH_PHONG_MATERIAL))

struct _GthreeMeshPhongMaterial {
  GthreeMeshMaterial parent;
};

typedef struct {
  GthreeMeshMaterialClass parent_class;

} GthreeMeshPhongMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeMeshPhongMaterial, g_object_unref)

GTHREE_API
GthreeMeshPhongMaterial *gthree_mesh_phong_material_new (void);
GTHREE_API
GType gthree_mesh_phong_material_get_type (void) G_GNUC_CONST;

GTHREE_API
const graphene_vec3_t *gthree_mesh_phong_material_get_color (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_color (GthreeMeshPhongMaterial *phong,
                                           const graphene_vec3_t *color);
GTHREE_API
const graphene_vec3_t *
gthree_mesh_phong_material_get_emissive_color (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_emissive_color (GthreeMeshPhongMaterial *phong,
                                                    const graphene_vec3_t *color);
GTHREE_API
const graphene_vec3_t *
gthree_mesh_phong_material_get_specular_color (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_specular_color (GthreeMeshPhongMaterial *phong,
                                                    const graphene_vec3_t *color);
GTHREE_API
float gthree_mesh_phong_material_get_shininess (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_shininess (GthreeMeshPhongMaterial *phong, float shininess);
GTHREE_API
void gthree_mesh_phong_material_set_map (GthreeMeshPhongMaterial *phong, GthreeTexture *texture);
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_map (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_env_map (GthreeMeshPhongMaterial *phong,
                                             GthreeTexture *texture);
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_specular_map (GthreeMeshPhongMaterial *phong);
GTHREE_API
GTHREE_API
void gthree_mesh_phong_material_set_specular_map (GthreeMeshPhongMaterial *phong,
                                                  GthreeTexture *texture);
GthreeTexture *gthree_mesh_phong_material_get_normal_map (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_normal_map (GthreeMeshPhongMaterial *phong,
                                                GthreeTexture *texture);
GTHREE_API
GthreeNormalMapType gthree_mesh_phong_material_get_normal_map_type (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_normal_map_type (GthreeMeshPhongMaterial *phong,
                                                     GthreeNormalMapType type);
GTHREE_API
const graphene_vec2_t *
gthree_mesh_phong_material_get_normal_map_scale (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_normal_map_scale (GthreeMeshPhongMaterial *phong,
                                                      graphene_vec2_t *scale);
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_env_map (GthreeMeshPhongMaterial *phong);
GTHREE_API
float gthree_mesh_phong_material_get_refraction_ratio (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_refraction_ratio (GthreeMeshPhongMaterial *phong, float ratio);
GTHREE_API
float gthree_mesh_phong_material_get_reflectivity (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_reflectivity (GthreeMeshPhongMaterial *phong,
                                                  float reflectivity);
GTHREE_API
void gthree_mesh_phong_material_set_combine (GthreeMeshPhongMaterial *phong,
                                             GthreeOperation combine);
GTHREE_API
GthreeOperation gthree_mesh_phong_material_get_combine (GthreeMeshPhongMaterial *phong);
GTHREE_API
gboolean gthree_mesh_phong_material_get_flat_shading (GthreeMeshPhongMaterial *phong);
GTHREE_API
void gthree_mesh_phong_material_set_flat_shading (GthreeMeshPhongMaterial *phong,
                                                  gboolean flat_shading);

/**
 * gthree_mesh_phong_material_get_light_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_light_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_light_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_light_map (GthreeMeshPhongMaterial *material,
                                               GthreeTexture *value);

GTHREE_API
float gthree_mesh_phong_material_get_light_map_intensity (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_light_map_intensity (GthreeMeshPhongMaterial *material,
                                                         float value);

/**
 * gthree_mesh_phong_material_get_ao_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_ao_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_ao_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_ao_map (GthreeMeshPhongMaterial *material,
                                            GthreeTexture *value);

GTHREE_API
float gthree_mesh_phong_material_get_ao_map_intensity (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_ao_map_intensity (GthreeMeshPhongMaterial *material,
                                                      float value);

GTHREE_API
float gthree_mesh_phong_material_get_emissive_intensity (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_emissive_intensity (GthreeMeshPhongMaterial *material,
                                                        float value);

/**
 * gthree_mesh_phong_material_get_emissive_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_emissive_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_emissive_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_emissive_map (GthreeMeshPhongMaterial *material,
                                                  GthreeTexture *value);

/**
 * gthree_mesh_phong_material_get_bump_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_bump_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_bump_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_bump_map (GthreeMeshPhongMaterial *material,
                                              GthreeTexture *value);

GTHREE_API
float gthree_mesh_phong_material_get_bump_scale (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_bump_scale (GthreeMeshPhongMaterial *material, float value);

/**
 * gthree_mesh_phong_material_get_displacement_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_displacement_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_displacement_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_displacement_map (GthreeMeshPhongMaterial *material,
                                                      GthreeTexture *value);

GTHREE_API
float gthree_mesh_phong_material_get_displacement_scale (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_displacement_scale (GthreeMeshPhongMaterial *material,
                                                        float value);

GTHREE_API
float gthree_mesh_phong_material_get_displacement_bias (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_displacement_bias (GthreeMeshPhongMaterial *material,
                                                       float value);

/**
 * gthree_mesh_phong_material_get_alpha_map:
 * @material: the material
 *
 * Returns: (transfer none) (nullable): the texture
 */
GTHREE_API
GthreeTexture *gthree_mesh_phong_material_get_alpha_map (GthreeMeshPhongMaterial *material);
/**
 * gthree_mesh_phong_material_set_alpha_map:
 * @material: the material
 * @value: (nullable): the texture, or %NULL to clear it
 */
GTHREE_API
void gthree_mesh_phong_material_set_alpha_map (GthreeMeshPhongMaterial *material,
                                               GthreeTexture *value);

GTHREE_API
float gthree_mesh_phong_material_get_env_map_intensity (GthreeMeshPhongMaterial *material);
GTHREE_API
void gthree_mesh_phong_material_set_env_map_intensity (GthreeMeshPhongMaterial *material,
                                                       float value);

G_END_DECLS

#endif /* __GTHREE_MESH_PHONG_MATERIAL_H__ */
