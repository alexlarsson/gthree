#ifndef __GTHREE_LINE_SEGMENTS2_H__
#define __GTHREE_LINE_SEGMENTS2_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreemesh.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LINE_SEGMENTS2 (gthree_line_segments2_get_type ())
#define GTHREE_LINE_SEGMENTS2(obj)                                                                 \
  (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_LINE_SEGMENTS2, GthreeLineSegments2))
#define GTHREE_IS_LINE_SEGMENTS2(obj)                                                              \
  (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_LINE_SEGMENTS2))

struct _GthreeLineSegments2 {
  GthreeMesh parent;
};
typedef struct {
  GthreeMeshClass parent_class;
} GthreeLineSegments2Class;
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLineSegments2, g_object_unref)

GTHREE_API
GType gthree_line_segments2_get_type (void) G_GNUC_CONST;
#include <gthree/gthreelinematerial.h>
#include <gthree/gthreelinegeometry.h>
GTHREE_API
GthreeLineSegments2 *gthree_line_segments2_new (GthreeLineSegmentsGeometry *geometry,
                                                GthreeLineMaterial *material);
GTHREE_API
void gthree_line_segments2_compute_line_distances (GthreeLineSegments2 *line);

G_END_DECLS

#endif
