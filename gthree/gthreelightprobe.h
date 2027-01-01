#ifndef __GTHREE_LIGHT_PROBE_H__
#define __GTHREE_LIGHT_PROBE_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelight.h>
#include <gthree/gthreerendertarget.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LIGHT_PROBE (gthree_light_probe_get_type ())
#define GTHREE_LIGHT_PROBE(inst)                                                                   \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LIGHT_PROBE, GthreeLightProbe))
#define GTHREE_IS_LIGHT_PROBE(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LIGHT_PROBE))

#define GTHREE_LIGHT_PROBE_N_COEFFICIENTS 9

struct _GthreeLightProbe {
  GthreeLight parent;
};

typedef struct {
  GthreeLightClass parent_class;
} GthreeLightProbeClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLightProbe, g_object_unref)

GTHREE_API
GType gthree_light_probe_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLightProbe *gthree_light_probe_new (void);
GTHREE_API
GthreeLightProbe *gthree_light_probe_new_from_cube_texture (GthreeCubeTexture *texture,
                                                            GError **error);
GTHREE_API
GthreeLightProbe *gthree_light_probe_new_from_render_target (GthreeRenderer *renderer,
                                                             GthreeRenderTarget *target,
                                                             GError **error);
GTHREE_API
GthreeLightProbe *gthree_light_probe_new_from_scene (GthreeRenderer *renderer,
                                                     GthreeScene *scene,
                                                     const graphene_vec3_t *position,
                                                     float near,
                                                     float far,
                                                     int size,
                                                     GError **error);
GTHREE_API
void gthree_light_probe_set_coefficients (GthreeLightProbe *probe,
                                          const graphene_vec3_t *coefficients);
GTHREE_API
void gthree_light_probe_set_coefficient (GthreeLightProbe *probe,
                                         int index,
                                         const graphene_vec3_t *coefficient);
GTHREE_API
void gthree_light_probe_get_coefficient (GthreeLightProbe *probe,
                                         int index,
                                         graphene_vec3_t *coefficient);

G_END_DECLS

#endif
