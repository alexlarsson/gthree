#ifndef __GTHREE_SWEEP_PRIVATE_H__
#define __GTHREE_SWEEP_PRIVATE_H__

#include <graphene.h>

typedef struct {
  graphene_vec3_t center;
  graphene_vec3_t tangent;
  graphene_vec3_t normal;
  graphene_vec3_t binormal;
  double distance;
} GthreeSweepFrame;

GArray *gthree_sweep_frames_new (const graphene_point3d_t *points, int n_points, gboolean closed);
void gthree_sweep_frame_transform (const GthreeSweepFrame *frame,
                                   float x,
                                   float y,
                                   graphene_vec3_t *result);

#endif
