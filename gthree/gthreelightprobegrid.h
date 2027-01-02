#ifndef __GTHREE_LIGHT_PROBE_GRID_H__
#define __GTHREE_LIGHT_PROBE_GRID_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelightprobe.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LIGHT_PROBE_GRID (gthree_light_probe_grid_get_type ())
#define GTHREE_LIGHT_PROBE_GRID(inst)                                                              \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LIGHT_PROBE_GRID, GthreeLightProbeGrid))
#define GTHREE_IS_LIGHT_PROBE_GRID(inst)                                                           \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LIGHT_PROBE_GRID))

struct _GthreeLightProbeGrid {
  GthreeLight parent;
};

typedef struct {
  GthreeLightClass parent_class;
} GthreeLightProbeGridClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLightProbeGrid, g_object_unref)

GTHREE_API
GType gthree_light_probe_grid_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLightProbeGrid *
gthree_light_probe_grid_new (const graphene_box_t *bounds, int nx, int ny, int nz, GError **error);
GTHREE_API
GthreeLightProbeGrid *gthree_light_probe_grid_new_full (const graphene_box_t *bounds,
                                                        int nx,
                                                        int ny,
                                                        int nz,
                                                        gboolean cell_centered,
                                                        float normal_bias,
                                                        GError **error);
GTHREE_API
void gthree_light_probe_grid_get_probe_position (GthreeLightProbeGrid *grid,
                                                 int x,
                                                 int y,
                                                 int z,
                                                 graphene_point3d_t *position);
GTHREE_API
void gthree_light_probe_grid_set_probe (GthreeLightProbeGrid *grid,
                                        int x,
                                        int y,
                                        int z,
                                        GthreeLightProbe *probe);
GTHREE_API
void gthree_light_probe_grid_set_probe_coefficients (GthreeLightProbeGrid *grid,
                                                     int x,
                                                     int y,
                                                     int z,
                                                     const graphene_vec3_t *coefficients);
GTHREE_API
void gthree_light_probe_grid_get_probe_coefficient (GthreeLightProbeGrid *grid,
                                                    int x,
                                                    int y,
                                                    int z,
                                                    int index,
                                                    graphene_vec3_t *coefficient);
GTHREE_API
void gthree_light_probe_grid_set_priority (GthreeLightProbeGrid *grid, float priority);
GTHREE_API
float gthree_light_probe_grid_get_priority (GthreeLightProbeGrid *grid);
GTHREE_API
gboolean gthree_light_probe_grid_bake (GthreeLightProbeGrid *grid,
                                       GthreeRenderer *renderer,
                                       GthreeScene *scene,
                                       float near,
                                       float far,
                                       int size,
                                       GError **error);

G_END_DECLS

#endif
