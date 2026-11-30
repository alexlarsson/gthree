#ifndef __GTHREE_RESOURCE_GROUP_PRIVATE_H__
#define __GTHREE_RESOURCE_GROUP_PRIVATE_H__

#include <epoxy/gl.h>
#include "gthreeresourcegroup.h"

gboolean gthree_resource_group_is_realized (GthreeResourceGroup *group);
GLuint gthree_resource_group_get_shader (GthreeResourceGroup *group,
                                         GLenum type,
                                         const char *source,
                                         GError **error);

#endif
