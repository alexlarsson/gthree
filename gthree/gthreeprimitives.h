#ifndef __GTHREE_PRIMITIVES_H__
#define __GTHREE_PRIMITIVES_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreegeometry.h>
#include <gthree/gthreemesh.h>

G_BEGIN_DECLS

GTHREE_API
GthreeGeometry *gthree_geometry_new_box (float width,
                                         float height,
                                         float depth,
                                         int width_segments,
                                         int height_segments,
                                         int depth_segments);
GTHREE_API
GthreeGeometry *gthree_geometry_new_sphere (float radius, int widthSegments, int heightSegments);
GTHREE_API
GthreeGeometry *gthree_geometry_new_sphere_full (float radius,
                                                 int widthSegments,
                                                 int heightSegments,
                                                 float phiStart,
                                                 float phiLength,
                                                 float thetaStart,
                                                 float thetaLength);
GTHREE_API
GthreeGeometry *gthree_geometry_new_cylinder (float radius, float length);
GTHREE_API
GthreeGeometry *gthree_geometry_new_cylinder_full (float radiusTop,
                                                   float radiusBottom,
                                                   float height,
                                                   int radialSegments,
                                                   int heightSegments,
                                                   gboolean openEnded,
                                                   float thetaStart,
                                                   float thetaLength);
GTHREE_API
GthreeGeometry *gthree_geometry_new_cone (float radius, float height);
GTHREE_API
GthreeGeometry *gthree_geometry_new_cone_full (float radius,
                                               float height,
                                               int radial_segments,
                                               int height_segments,
                                               gboolean open_ended,
                                               float theta_start,
                                               float theta_length);
GTHREE_API
GthreeGeometry *gthree_geometry_new_torus (float radius, float tube);
GTHREE_API
GthreeGeometry *gthree_geometry_new_torus_full (float radius,
                                                float tube,
                                                int radialSegments,
                                                int tubularSegments,
                                                float arc);
GTHREE_API
GthreeGeometry *
gthree_geometry_new_plane (float width, float height, int width_segments, int height_segments);

GTHREE_API
GthreeGeometry *
gthree_geometry_new_circle_full (float radius, int segments, float thetaStart, float thetaLength);
GTHREE_API
GthreeGeometry *gthree_geometry_new_circle (float radius, int segments);

GTHREE_API
GthreeGeometry *
gthree_geometry_new_ring (float inner_radius, float outer_radius, int theta_segments);
GTHREE_API
GthreeGeometry *gthree_geometry_new_ring_full (float inner_radius,
                                               float outer_radius,
                                               int theta_segments,
                                               int phi_segments,
                                               float theta_start,
                                               float theta_length);
GTHREE_API
GthreeGeometry *
gthree_geometry_new_capsule (float radius, float height, int cap_segments, int radial_segments);
GTHREE_API
GthreeGeometry *gthree_geometry_new_capsule_full (float radius,
                                                  float height,
                                                  int cap_segments,
                                                  int radial_segments,
                                                  int height_segments);
GTHREE_API
GthreeGeometry *gthree_geometry_new_lathe (const graphene_point_t *points,
                                           int n_points,
                                           int segments,
                                           float phi_start,
                                           float phi_length);
GTHREE_API
GthreeGeometry *gthree_geometry_new_polyhedron (const float *vertices,
                                                int n_coordinates,
                                                const int *indices,
                                                int n_indices,
                                                float radius,
                                                int detail);

GTHREE_API
GthreeGeometry *gthree_geometry_new_dodecahedron (float radius, int detail);
GTHREE_API
GthreeGeometry *gthree_geometry_new_icosahedron (float radius, int detail);
GTHREE_API
GthreeGeometry *gthree_geometry_new_tetrahedron (float radius, int detail);
GTHREE_API
GthreeGeometry *gthree_geometry_new_octahedron (float radius, int detail);

GTHREE_API
GthreeGeometry *gthree_geometry_new_decal (GthreeGeometry *original_geometry,
                                           const graphene_matrix_t *matrix_world,
                                           const graphene_vec3_t *position,
                                           const graphene_quaternion_t *orientation,
                                           const graphene_vec3_t *size);
GTHREE_API
GthreeGeometry *gthree_geometry_new_decal_from_mesh (GthreeMesh *mesh,
                                                     const graphene_vec3_t *position,
                                                     const graphene_quaternion_t *orientation,
                                                     const graphene_vec3_t *size);

GTHREE_API
GthreeGeometry *gthree_geometry_new_torus_knot (float radius,
                                                float tube_radius,
                                                int tube_segments,
                                                int radial_segments,
                                                int p,
                                                int q);

typedef struct _GthreeShape GthreeShape;

#define GTHREE_TYPE_SHAPE (gthree_shape_get_type ())

GTHREE_API
GType gthree_shape_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeShape *gthree_shape_new (const graphene_point_t *points, int n_points);
GTHREE_API
GthreeShape *gthree_shape_copy (const GthreeShape *shape);
GTHREE_API
void gthree_shape_free (GthreeShape *shape);
G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeShape, gthree_shape_free)

GTHREE_API
gboolean gthree_shape_add_hole (GthreeShape *shape, const graphene_point_t *points, int n_points);

typedef struct {
  float depth;
  int steps;
  int bevel_segments;
  float bevel_thickness;
  float bevel_size;
  float bevel_offset;
} GthreeExtrudeOptions;

GTHREE_API
void gthree_extrude_options_init (GthreeExtrudeOptions *options);

GTHREE_API
GthreeGeometry *gthree_geometry_new_shape (GthreeShape *shape);
GTHREE_API
GthreeGeometry *gthree_geometry_new_shape_full (GthreeShape *const *shapes, int n_shapes);
GTHREE_API
GthreeGeometry *gthree_geometry_new_extrude (GthreeShape *shape,
                                             const GthreeExtrudeOptions *options);
GTHREE_API
GthreeGeometry *gthree_geometry_new_extrude_full (GthreeShape *const *shapes,
                                                  int n_shapes,
                                                  const GthreeExtrudeOptions *options);
GTHREE_API
GthreeGeometry *gthree_geometry_new_extrude_path (GthreeShape *shape,
                                                  const graphene_point3d_t *points,
                                                  int n_points);
GTHREE_API
GthreeGeometry *gthree_geometry_new_tube (const graphene_point3d_t *points,
                                          int n_points,
                                          float radius,
                                          int radial_segments,
                                          gboolean closed);

GTHREE_API
GthreeGeometry *gthree_geometry_new_edges (GthreeGeometry *source, float threshold_angle);
GTHREE_API
GthreeGeometry *gthree_geometry_new_wireframe (GthreeGeometry *source);

G_END_DECLS

#endif /* __GTHREE_PRIMITIVES_H__ */
