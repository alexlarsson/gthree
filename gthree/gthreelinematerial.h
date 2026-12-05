#ifndef __GTHREE_LINE_MATERIAL_H__
#define __GTHREE_LINE_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemeshmaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_MATERIAL (gthree_line_material_get_type ())
#define GTHREE_LINE_MATERIAL(obj)                                                                  \
  (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_LINE_MATERIAL, GthreeLineMaterial))
#define GTHREE_IS_LINE_MATERIAL(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_LINE_MATERIAL))

struct _GthreeLineMaterial {
  GthreeMeshMaterial parent;
};
typedef struct {
  GthreeMeshMaterialClass parent_class;
} GthreeLineMaterialClass;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineMaterial, g_object_unref)

GTHREE_API
GType gthree_line_material_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLineMaterial *gthree_line_material_new (void);
GTHREE_API
const graphene_vec3_t *gthree_line_material_get_color (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_color (GthreeLineMaterial *material, const graphene_vec3_t *color);
GTHREE_API
float gthree_line_material_get_line_width (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_line_width (GthreeLineMaterial *material, float value);
GTHREE_API
gboolean gthree_line_material_get_world_units (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_world_units (GthreeLineMaterial *material, gboolean value);
GTHREE_API
gboolean gthree_line_material_get_dashed (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_dashed (GthreeLineMaterial *material, gboolean value);
GTHREE_API
float gthree_line_material_get_dash_scale (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_dash_scale (GthreeLineMaterial *material, float value);
GTHREE_API
float gthree_line_material_get_dash_size (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_dash_size (GthreeLineMaterial *material, float value);
GTHREE_API
float gthree_line_material_get_gap_size (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_gap_size (GthreeLineMaterial *material, float value);
GTHREE_API
float gthree_line_material_get_dash_offset (GthreeLineMaterial *material);
GTHREE_API
void gthree_line_material_set_dash_offset (GthreeLineMaterial *material, float value);
GTHREE_API
const graphene_vec2_t *gthree_line_material_get_resolution (GthreeLineMaterial *self);

GTHREE_API
void gthree_line_material_set_resolution (GthreeLineMaterial *self,
                                          const graphene_vec2_t *resolution);

G_END_DECLS

#endif
