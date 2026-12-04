#ifndef __GTHREE_LINE_DASHED_MATERIAL_H__
#define __GTHREE_LINE_DASHED_MATERIAL_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelinebasicmaterial.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_DASHED_MATERIAL (gthree_line_dashed_material_get_type ())
#define GTHREE_LINE_DASHED_MATERIAL(inst)                                                          \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LINE_DASHED_MATERIAL, GthreeLineDashedMaterial))
#define GTHREE_IS_LINE_DASHED_MATERIAL(inst)                                                       \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LINE_DASHED_MATERIAL))

struct _GthreeLineDashedMaterial {
  GthreeLineBasicMaterial parent;
};

typedef struct {
  GthreeLineBasicMaterialClass parent_class;

} GthreeLineDashedMaterialClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineDashedMaterial, g_object_unref)

GTHREE_API
GType gthree_line_dashed_material_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeLineDashedMaterial *gthree_line_dashed_material_new (void);

GTHREE_API
float gthree_line_dashed_material_get_scale (GthreeLineDashedMaterial *material);
GTHREE_API
void gthree_line_dashed_material_set_scale (GthreeLineDashedMaterial *material, float value);

GTHREE_API
float gthree_line_dashed_material_get_dash_size (GthreeLineDashedMaterial *material);
GTHREE_API
void gthree_line_dashed_material_set_dash_size (GthreeLineDashedMaterial *material, float value);

GTHREE_API
float gthree_line_dashed_material_get_gap_size (GthreeLineDashedMaterial *material);
GTHREE_API
void gthree_line_dashed_material_set_gap_size (GthreeLineDashedMaterial *material, float value);

G_END_DECLS

#endif
