#ifndef __GTHREE_LINE_GEOMETRY_H__
#define __GTHREE_LINE_GEOMETRY_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreelinesegmentsgeometry.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_GEOMETRY (gthree_line_geometry_get_type ())
#define GTHREE_LINE_GEOMETRY(obj)                                                                  \
  (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_LINE_GEOMETRY, GthreeLineGeometry))
#define GTHREE_IS_LINE_GEOMETRY(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_LINE_GEOMETRY))

struct _GthreeLineGeometry {
  GthreeLineSegmentsGeometry parent;
};
typedef struct {
  GthreeLineSegmentsGeometryClass parent_class;
} GthreeLineGeometryClass;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineGeometry, g_object_unref)

GTHREE_API
GType gthree_line_geometry_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLineGeometry *gthree_line_geometry_new (void);
GTHREE_API
void
gthree_line_geometry_set_positions (GthreeLineGeometry *self, const float *positions, int n_floats);
GTHREE_API
void gthree_line_geometry_set_colors (GthreeLineGeometry *self, const float *colors, int n_floats);

G_END_DECLS

#endif
