#ifndef __GTHREE_LINE_SEGMENTS_GEOMETRY_H__
#define __GTHREE_LINE_SEGMENTS_GEOMETRY_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreegeometry.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_SEGMENTS_GEOMETRY (gthree_line_segments_geometry_get_type ())
#define GTHREE_LINE_SEGMENTS_GEOMETRY(obj)                                                         \
  (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_LINE_SEGMENTS_GEOMETRY,                          \
                               GthreeLineSegmentsGeometry))
#define GTHREE_IS_LINE_SEGMENTS_GEOMETRY(obj)                                                      \
  (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_LINE_SEGMENTS_GEOMETRY))

struct _GthreeLineSegmentsGeometry {
  GthreeGeometry parent;
};
typedef struct {
  GthreeGeometryClass parent_class;
} GthreeLineSegmentsGeometryClass;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineSegmentsGeometry, g_object_unref)

GTHREE_API
GType gthree_line_segments_geometry_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLineSegmentsGeometry *gthree_line_segments_geometry_new (void);
GTHREE_API
void gthree_line_segments_geometry_set_positions (GthreeLineSegmentsGeometry *self,
                                                  const float *positions,
                                                  int n_floats);
GTHREE_API
void gthree_line_segments_geometry_set_colors (GthreeLineSegmentsGeometry *self,
                                               const float *colors,
                                               int n_floats);
GTHREE_API
void gthree_line_segments_geometry_compute_line_distances (GthreeLineSegmentsGeometry *geometry);

G_END_DECLS

#endif
