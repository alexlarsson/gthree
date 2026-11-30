#ifndef __GTHREE_RESOURCE_GROUP_H__
#define __GTHREE_RESOURCE_GROUP_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <glib-object.h>
#include <gthree/gthreetypes.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RESOURCE_GROUP (gthree_resource_group_get_type ())
#define GTHREE_RESOURCE_GROUP(obj)                                                                 \
  (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_RESOURCE_GROUP, GthreeResourceGroup))
#define GTHREE_IS_RESOURCE_GROUP(obj)                                                              \
  (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_RESOURCE_GROUP))

struct _GthreeResourceGroup {
  GObject parent;
};

typedef struct {
  GObjectClass parent_class;
} GthreeResourceGroupClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeResourceGroup, g_object_unref)

GTHREE_API
GType gthree_resource_group_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeResourceGroup *gthree_resource_group_new (void);
GTHREE_API
void gthree_resource_group_ref_realized (GthreeResourceGroup *group);
GTHREE_API
void gthree_resource_group_unref_realized (GthreeResourceGroup *group);

G_END_DECLS

#endif
