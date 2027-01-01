#ifndef __GTHREE_ENVIRONMENT_PRIVATE_H__
#define __GTHREE_ENVIRONMENT_PRIVATE_H__

#include "gthreeglstateprivate.h"
#include "gthreetexture.h"

typedef struct _GthreeEnvironment GthreeEnvironment;

void gthree_environment_rotation_matrix (const graphene_euler_t *rotation,
                                         GthreeTexture *texture,
                                         graphene_matrix_t *matrix);

GthreeEnvironment *gthree_environment_new (GthreeRenderer *renderer, GthreeGLState *state);
void gthree_environment_free (GthreeEnvironment *environment);
void gthree_environment_forget_texture (GthreeEnvironment *environment, GthreeTexture *texture);
GthreeTexture *gthree_environment_get_pmrem (GthreeEnvironment *environment,
                                             GthreeTexture *texture);
GthreeTexture *gthree_environment_prepare_pmrem (GthreeEnvironment *environment,
                                                 GthreeTexture *texture,
                                                 GError **error);
GthreeTexture *gthree_environment_get_dfg_lut (GthreeEnvironment *environment);
GthreeTexture *gthree_environment_get_ltc (GthreeEnvironment *environment, guint index);

#endif
