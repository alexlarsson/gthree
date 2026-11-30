#ifndef __GTHREE_GTK_RESOURCE_GROUP_PRIVATE_H__
#define __GTHREE_GTK_RESOURCE_GROUP_PRIVATE_H__

#include <gtk/gtk.h>
#include "gthreeresourcegroup.h"

GthreeResourceGroup *gthree_gtk_resource_group_for_context (GdkGLContext *context,
                                                            GthreeResourceGroup *requested,
                                                            GError **error);

#endif
