#ifndef __GTHREE_RECT_AREA_LIGHT_H__
#define __GTHREE_RECT_AREA_LIGHT_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelight.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RECT_AREA_LIGHT (gthree_rect_area_light_get_type ())
#define GTHREE_RECT_AREA_LIGHT(inst)                                                               \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RECT_AREA_LIGHT, GthreeRectAreaLight))
#define GTHREE_IS_RECT_AREA_LIGHT(inst)                                                            \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RECT_AREA_LIGHT))

struct _GthreeRectAreaLight {
  GthreeLight parent;
};

typedef struct {
  GthreeLightClass parent_class;
} GthreeRectAreaLightClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeRectAreaLight, g_object_unref)

GTHREE_API
GType gthree_rect_area_light_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeRectAreaLight *gthree_rect_area_light_new (const graphene_vec3_t *color,
                                                 float intensity,
                                                 float width,
                                                 float height);
GTHREE_API
float gthree_rect_area_light_get_width (GthreeRectAreaLight *light);
GTHREE_API
void gthree_rect_area_light_set_width (GthreeRectAreaLight *light, float width);
GTHREE_API
float gthree_rect_area_light_get_height (GthreeRectAreaLight *light);
GTHREE_API
void gthree_rect_area_light_set_height (GthreeRectAreaLight *light, float height);

G_END_DECLS

#endif /* __GTHREE_RECT_AREA_LIGHT_H__ */
