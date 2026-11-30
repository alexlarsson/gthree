#ifndef __GTHREE_RESOURCE_PRIVATE_H__
#define __GTHREE_RESOURCE_PRIVATE_H__

#include "gthreeresource.h"

typedef struct {
  GthreeRenderer *realized_for;
  gboolean dirty;
  guint64 allocation_id;
} GthreeResourceRealizeData;

void gthree_resource_set_realized_for (GthreeResource *resource, GthreeRenderer *renderer);
gpointer gthree_resource_get_data_for (GthreeResource *resource, GthreeRenderer *renderer);
gboolean gthree_resource_get_used (GthreeResource *resource);
void gthree_resource_set_used (GthreeResource *resource, gboolean used);

#endif
