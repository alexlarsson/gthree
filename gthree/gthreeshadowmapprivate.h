#ifndef __GTHREE_SHADOW_MAP_PRIVATE_H__
#define __GTHREE_SHADOW_MAP_PRIVATE_H__

#include "gthreebindingstatesprivate.h"
#include "gthreerenderlistprivate.h"
#include "gthreerendertarget.h"
#include "gthreepass.h"

typedef void (*GthreeShadowDrawFunc) (GthreeRenderer *renderer,
                                      GthreeCamera *camera,
                                      GthreeFog *fog,
                                      GthreeMaterial *material,
                                      GthreeRenderListItem *item);

typedef struct {
  GthreeRenderer *renderer;
  GthreeGLState *state;
  GthreeBindingStates *bindings;
  GthreeShadowDrawFunc draw_item;
  int max_texture_size;
  int max_cube_map_size;
  gboolean enabled;
  gboolean auto_update;
  gboolean needs_update;
  GthreeShadowMapType type;
  GPtrArray *depth_materials;
  GPtrArray *distance_materials;
  GthreePass *vsm_quad;
  GthreeShaderMaterial *vsm_material;
  GthreeRenderTarget *vsm_target;
  graphene_vec3_t cube_directions[6];
  graphene_vec3_t cube_ups[6];
} GthreeShadowMap;

void gthree_shadow_map_init (GthreeShadowMap *shadows,
                             GthreeRenderer *renderer,
                             GthreeGLState *state,
                             GthreeBindingStates *bindings,
                             int max_texture_size,
                             GthreeShadowDrawFunc draw_item);
void gthree_shadow_map_clear (GthreeShadowMap *shadows);
void gthree_shadow_map_render (GthreeShadowMap *shadows,
                               GthreeScene *scene,
                               GthreeCamera *camera,
                               GList *shadow_lights,
                               GthreeShadowMapType type,
                               GthreeRenderTarget *saved_target,
                               int current_active_cube_face,
                               int current_active_mipmap_level);

#endif
