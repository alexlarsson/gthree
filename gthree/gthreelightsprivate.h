#ifndef __GTHREE_LIGHTS_PRIVATE_H__
#define __GTHREE_LIGHTS_PRIVATE_H__

#include "gthreeprivate.h"

typedef struct {
  GthreeLightSetup setup;
  GPtrArray *uniforms[6];
  GPtrArray *shadow_textures;
} GthreeLights;

void gthree_lights_init (GthreeLights *lighting);
void gthree_lights_end (GthreeLights *lighting);
void gthree_lights_clear (GthreeLights *lighting);
void gthree_lights_setup (GthreeLights *lighting,
                          GList *collected,
                          GthreeCamera *camera,
                          GthreeRenderer *shadow_renderer,
                          GthreeShadowMapType shadow_map_type,
                          gboolean preparing);
void gthree_lights_apply_uniforms (GthreeLights *lighting,
                                   GthreeUniforms *uniforms,
                                   gboolean update_only);
void gthree_lights_mark_uniforms (GthreeUniforms *uniforms, gboolean needs_update);

#endif
