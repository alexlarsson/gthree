#ifndef __GTHREE_BACKGROUND_PRIVATE_H__
#define __GTHREE_BACKGROUND_PRIVATE_H__

#include "gthreebindingstatesprivate.h"

typedef struct _GthreeBackground GthreeBackground;

typedef struct {
  graphene_vec3_t color;
  float alpha;
  gboolean force_clear;
} GthreeBackgroundClear;

GthreeBackground *gthree_background_new (GthreeRenderer *renderer, GthreeBindingStates *bindings);
void gthree_background_free (GthreeBackground *background);
GthreeBackgroundClear gthree_background_get_clear (GthreeScene *scene, const graphene_vec3_t *color, float alpha);
void gthree_background_update (GthreeBackground *background, GthreeScene *scene, GthreeRenderList *list);

#endif
