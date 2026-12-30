#ifndef __GTHREE_RENDER_STATE_PRIVATE_H__
#define __GTHREE_RENDER_STATE_PRIVATE_H__

#include "gthreeprivate.h"
#include "gthreeclippingprivate.h"
#include "gthreelightsprivate.h"
#include "gthreebackgroundprivate.h"
#include "gthreeoutputprivate.h"

typedef struct {
  graphene_frustum_t frustum;
  GthreeClipping clipping;
  graphene_matrix_t proj_screen_matrix;
  guint used_texture_units;
  GthreeLights lighting;
  GList *lights;
  GList *shadows;
  GthreeRenderList *render_list;
  GthreeBackground *background;
  GthreeTexture *scene_environment;
  GthreeTexture *scene_environment_pmrem;
  float scene_environment_intensity;
  graphene_euler_t scene_environment_rotation;
  GthreeRenderTarget *transmission_render_target;
  GthreeOutput *output;
  GError *error;
  GthreeSide material_side;
  gboolean preparing;
  GthreeShadowMapType shadow_map_type;
} GthreeRenderState;

GthreeRenderState *gthree_render_state_new (GthreeRenderer *renderer,
                                            GthreeBindingStates *bindings);
void gthree_render_state_free (GthreeRenderState *state);
void gthree_render_state_begin (GthreeRenderState *state, GthreeScene *scene);
void gthree_render_state_end (GthreeRenderState *state);

#endif
