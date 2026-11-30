#ifndef __GTHREE_CLIPPING_PRIVATE_H__
#define __GTHREE_CLIPPING_PRIVATE_H__

#include "gthreecamera.h"
#include "gthreematerial.h"

typedef struct {
  gboolean enabled;
  guint num_global_planes;
  GArray *state;
  gboolean is_global;
  GArray *global_state;
  guint num_planes;
  guint num_intersections;
  guint local_enabled;
  gboolean rendering_shadows;
} GthreeClipping;

void gthree_clipping_init (GthreeClipping *clipping);
void gthree_clipping_clear (GthreeClipping *clipping);
void gthree_clipping_begin (GthreeClipping *clipping,
                            GArray *planes,
                            gboolean local_enabled,
                            GthreeCamera *camera);
void gthree_clipping_set_shadows (GthreeClipping *clipping, gboolean shadows);
void gthree_clipping_set_material (GthreeClipping *clipping,
                                   GthreeCamera *camera,
                                   GthreeMaterial *material);

#endif
