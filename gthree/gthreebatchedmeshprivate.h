#ifndef __GTHREE_BATCHED_MESH_PRIVATE_H__
#define __GTHREE_BATCHED_MESH_PRIVATE_H__

#include "gthreebatchedmesh.h"
#include "gthreeglstateprivate.h"

const graphene_sphere_t *gthree_batched_mesh_get_bounding_sphere (GthreeBatchedMesh *mesh);
void gthree_batched_mesh_draw (GthreeBatchedMesh *mesh,
                               GthreeRenderer *renderer,
                               GthreeCamera *camera,
                               GthreeProgram *program,
                               GthreeGLState *state,
                               GthreeSide side,
                               gboolean mirrored,
                               gboolean wireframe,
                               gboolean transparent,
                               int max_texture_size);

#endif
