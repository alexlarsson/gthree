#ifndef __GTHREE_RENDER_LIST_PRIVATE_H__
#define __GTHREE_RENDER_LIST_PRIVATE_H__

#include "gthreegeometry.h"

typedef struct {
  GthreeObject *object;
  GthreeGeometry *geometry;
  GthreeMaterial *material;
  GthreeGeometryGroup *group;
  float z;
  int group_order;
  int render_order;
} GthreeRenderListItem;

struct _GthreeRenderList {
  float current_z;
  int current_group_order;
  gboolean use_background;
  GArray *items;
  GArray *opaque;
  GArray *transmissive;
  GArray *transparent;
  GArray *background;
};

#endif
