#ifndef __GTHREE_MATERIAL_H__
#define __GTHREE_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreeobject.h>
#include <gthree/gthreetypes.h>
#include <gthree/gthreeshader.h>

G_BEGIN_DECLS

#ifndef __GI_SCANNER__
typedef struct _GthreeProgramParameters GthreeProgramParameters;
#endif

#define GTHREE_TYPE_MATERIAL (gthree_material_get_type ())
#define GTHREE_MATERIAL(inst)                                                                      \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_MATERIAL, GthreeMaterial))
#define GTHREE_MATERIAL_CLASS(klass)                                                               \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_MATERIAL, GthreeMaterialClass))
#define GTHREE_IS_MATERIAL(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_MATERIAL))
#define GTHREE_IS_MATERIAL_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((klass), GTHREE_TYPE_MATERIAL))
#define GTHREE_MATERIAL_GET_CLASS(obj)                                                             \
  (G_TYPE_INSTANCE_GET_CLASS ((obj), GTHREE_TYPE_MATERIAL, GthreeMaterialClass))

struct _GthreeMaterial {
  GObject parent;
};

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeMaterial, g_object_unref)

typedef struct {
  GObjectClass parent_class;

  /*< private >*/
#ifndef __GI_SCANNER__
  GthreeShader *(*get_shader) (GthreeMaterial *material);

  void (*set_params) (GthreeMaterial *material, GthreeProgramParameters *params);

  void (*set_uniforms) (GthreeMaterial *material,
                        GthreeUniforms *uniforms,
                        GthreeCamera *camera,
                        GthreeRenderer *renderer);

  void (*load_default_attribute) (GthreeMaterial *material,
                                  int attribute_location,
                                  GQuark attribute);

  gboolean (*needs_view_matrix) (GthreeMaterial *material);
  gboolean (*needs_camera_pos) (GthreeMaterial *material);
  gboolean (*needs_lights) (GthreeMaterial *material);

  gboolean apply_common_uniforms;

  void (*copy) (GthreeMaterial *material, GthreeMaterial *source);

  GthreeTexture *(*get_env_map) (GthreeMaterial *material);
  guint use_scene_environment : 1;
  guint prefilter_env_map : 1;

  gpointer padding[5];
#endif
} GthreeMaterialClass;

GTHREE_API
GType gthree_material_get_type (void) G_GNUC_CONST;

GTHREE_API
const char *gthree_material_get_name (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_name (GthreeMaterial *material, const char *name);
GTHREE_API
GthreeMaterial *gthree_material_clone (GthreeMaterial *material);

GTHREE_API
gboolean gthree_material_get_is_visible (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_is_visible (GthreeMaterial *material, gboolean is_visible);
GTHREE_API
gboolean gthree_material_get_is_transparent (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_is_transparent (GthreeMaterial *material, gboolean is_transparent);
GTHREE_API
float gthree_material_get_opacity (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_opacity (GthreeMaterial *material, float opacity);
/**
 * gthree_material_get_blend_mode:
 * @material: the material
 * @equation: (out) (optional): RGB blend equation
 * @src_factor: (out) (optional): source RGB blend factor
 * @dst_factor: (out) (optional): destination RGB blend factor
 */
GTHREE_API
GthreeBlendMode gthree_material_get_blend_mode (GthreeMaterial *material,
                                                guint *equation,
                                                guint *src_factor,
                                                guint *dst_factor);
GTHREE_API
void gthree_material_set_blend_mode (GthreeMaterial *material,
                                     GthreeBlendMode mode,
                                     guint equation,
                                     guint src_factor,
                                     guint dst_factor);
/**
 * gthree_material_get_polygon_offset:
 * @material: the material
 * @factor: (out) (optional): polygon offset factor
 * @units: (out) (optional): polygon offset units
 */
GTHREE_API
gboolean gthree_material_get_polygon_offset (GthreeMaterial *material, float *factor, float *units);
GTHREE_API
void gthree_material_set_polygon_offset (GthreeMaterial *material,
                                         gboolean polygon_offset,
                                         float factor,
                                         float units);
GTHREE_API
gboolean gthree_material_get_depth_test (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_depth_test (GthreeMaterial *material, gboolean depth_test);
GTHREE_API
gboolean gthree_material_get_depth_write (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_depth_write (GthreeMaterial *material, gboolean depth_write);
GTHREE_API
float gthree_material_get_alpha_test (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_alpha_test (GthreeMaterial *material, float alpha_test);
GTHREE_API
GthreeSide gthree_material_get_side (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_side (GthreeMaterial *material, GthreeSide side);
GTHREE_API
gboolean gthree_material_get_fog (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_fog (GthreeMaterial *material, gboolean fog);
GTHREE_API
void gthree_material_set_vertex_colors (GthreeMaterial *material, gboolean vertex_colors);
GTHREE_API
gboolean gthree_material_get_vertex_colors (GthreeMaterial *material);

GTHREE_API
gboolean gthree_material_get_tone_mapped (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_tone_mapped (GthreeMaterial *material, gboolean tone_mapped);

GTHREE_API
void gthree_material_set_needs_update (GthreeMaterial *material);

GTHREE_API
GArray *gthree_material_get_clipping_planes (GthreeMaterial *material);
GTHREE_API
int gthree_material_get_n_clipping_planes (GthreeMaterial *material);
GTHREE_API
const graphene_plane_t *gthree_material_get_clipping_plane (GthreeMaterial *material, int index);
GTHREE_API
int gthree_material_set_clipping_plane (GthreeMaterial *material,
                                        int index,
                                        const graphene_plane_t *plane);
GTHREE_API
gboolean gthree_material_get_clip_intersection (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_clip_intersection (GthreeMaterial *material, gboolean clip_intersection);
GTHREE_API
gboolean gthree_material_get_alpha_hash (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_alpha_hash (GthreeMaterial *material, gboolean alpha_hash);

GTHREE_API
gboolean gthree_material_get_alpha_to_coverage (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_alpha_to_coverage (GthreeMaterial *material, gboolean enabled);

GTHREE_API
gboolean gthree_material_get_dithering (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_dithering (GthreeMaterial *material, gboolean value);

GTHREE_API
GthreePrecision gthree_material_get_precision (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_precision (GthreeMaterial *material, GthreePrecision value);

GTHREE_API
gboolean gthree_material_get_premultiplied_alpha (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_premultiplied_alpha (GthreeMaterial *material, gboolean value);

GTHREE_API
gboolean gthree_material_get_color_write (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_color_write (GthreeMaterial *material, gboolean value);

GTHREE_API
GthreeCompareFunc gthree_material_get_depth_func (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_depth_func (GthreeMaterial *material, GthreeCompareFunc value);

GTHREE_API
gboolean gthree_material_get_stencil_write (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_write (GthreeMaterial *material, gboolean value);

GTHREE_API
guint gthree_material_get_stencil_write_mask (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_write_mask (GthreeMaterial *material, guint value);

GTHREE_API
GthreeCompareFunc gthree_material_get_stencil_func (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_func (GthreeMaterial *material, GthreeCompareFunc value);

GTHREE_API
int gthree_material_get_stencil_ref (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_ref (GthreeMaterial *material, int value);

GTHREE_API
guint gthree_material_get_stencil_func_mask (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_func_mask (GthreeMaterial *material, guint value);

GTHREE_API
GthreeStencilOp gthree_material_get_stencil_fail (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_fail (GthreeMaterial *material, GthreeStencilOp value);

GTHREE_API
GthreeStencilOp gthree_material_get_stencil_z_fail (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_z_fail (GthreeMaterial *material, GthreeStencilOp value);

GTHREE_API
GthreeStencilOp gthree_material_get_stencil_z_pass (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_stencil_z_pass (GthreeMaterial *material, GthreeStencilOp value);

GTHREE_API
GthreeBlendEquation gthree_material_get_blend_equation_alpha (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_blend_equation_alpha (GthreeMaterial *material, GthreeBlendEquation value);

GTHREE_API
GthreeBlendFactor gthree_material_get_blend_src_alpha (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_blend_src_alpha (GthreeMaterial *material, GthreeBlendFactor value);

GTHREE_API
GthreeBlendFactor gthree_material_get_blend_dst_alpha (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_blend_dst_alpha (GthreeMaterial *material, GthreeBlendFactor value);

GTHREE_API
const graphene_vec3_t *gthree_material_get_blend_color (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_blend_color (GthreeMaterial *material, const graphene_vec3_t *value);

GTHREE_API
float gthree_material_get_blend_alpha (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_blend_alpha (GthreeMaterial *material, float value);

GTHREE_API
gboolean gthree_material_get_force_single_pass (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_force_single_pass (GthreeMaterial *material, gboolean value);

GTHREE_API
gboolean gthree_material_get_allow_override (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_allow_override (GthreeMaterial *material, gboolean value);

GTHREE_API
GthreeShadowSide gthree_material_get_shadow_side (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_shadow_side (GthreeMaterial *material, GthreeShadowSide value);

GTHREE_API
gboolean gthree_material_get_clip_shadows (GthreeMaterial *material);
GTHREE_API
void gthree_material_set_clip_shadows (GthreeMaterial *material, gboolean value);

G_END_DECLS

#endif /* __GTHREE_MATERIAL_H__ */
