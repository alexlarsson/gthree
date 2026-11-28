#ifndef __GTHREE_RENDER_STATE_PRIVATE_H__
#define __GTHREE_RENDER_STATE_PRIVATE_H__

#include "gthreeprivate.h"

typedef struct {
  graphene_frustum_t frustum;
  graphene_matrix_t proj_screen_matrix;
  gboolean clipping_enabled;
  guint used_texture_units;
  GthreeLightSetup light_setup;
  GList *lights;
  GList *shadows;
  guint num_global_clipping_planes;
  GArray *clipping_state;
  gboolean clipping_state_is_global;
  GArray *global_clipping_state;
  guint num_clipping_planes;
  guint num_clipping_intersections;
  guint local_clipping_enabled;
  gboolean rendering_shadows;
  GthreeRenderList *render_list;
  GthreeTexture *scene_environment;
  GthreeTexture *scene_environment_pmrem;
  float scene_environment_intensity;
  GthreeRenderTarget *transmission_render_target;
  GPtrArray *light_uniforms[4];
  GPtrArray *shadow_textures;
} GthreeRenderState;

GthreeRenderState *gthree_render_state_new (void);
void gthree_render_state_free (GthreeRenderState *state);
void gthree_render_state_begin (GthreeRenderState *state, GthreeScene *scene);
void gthree_render_state_end (GthreeRenderState *state);
void gthree_render_state_snapshot_lights (GthreeRenderState *state);

#endif
