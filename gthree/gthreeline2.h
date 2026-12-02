#ifndef __GTHREE_LINE2_H__
#define __GTHREE_LINE2_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelinesegments2.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE2 (gthree_line2_get_type ())
#define GTHREE_LINE2(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_LINE2, GthreeLine2))
#define GTHREE_IS_LINE2(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_LINE2))

struct _GthreeLine2 {
  GthreeLineSegments2 parent;
};
typedef struct {
  GthreeLineSegments2Class parent_class;
} GthreeLine2Class;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLine2, g_object_unref)

GTHREE_API
GType gthree_line2_get_type (void) G_GNUC_CONST;
#include <gthree/gthreelinematerial.h>
#include <gthree/gthreelinegeometry.h>
GTHREE_API
GthreeLine2 *gthree_line2_new (GthreeLineGeometry *geometry, GthreeLineMaterial *material);

G_END_DECLS

#endif
