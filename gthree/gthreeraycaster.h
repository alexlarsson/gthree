#ifndef __GTHREE_RAYCASTER_H__
#define __GTHREE_RAYCASTER_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreecamera.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RAYCASTER (gthree_raycaster_get_type ())
#define GTHREE_RAYCASTER(inst)                                                                     \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RAYCASTER, GthreeRaycaster))
#define GTHREE_RAYCASTER_CLASS(klass)                                                              \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_RAYCASTER, GthreeRaycasterClass))
#define GTHREE_IS_RAYCASTER(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RAYCASTER))
#define GTHREE_RAYCASTER_GET_CLASS(inst)                                                           \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_RAYCASTER, GthreeRaycasterClass))

/**
 * GthreeRayIntersection:
 * @object: the object hit by the ray
 * @distance: the distance from the ray origin in world units
 * @point: the hit in world coordinates, on the ray for points and on the segment for thin lines
 * @face_index: the triangle index for mesh faces, the vertex index for points, the first
 *   draw element index for thin lines, the segment index for wide lines, or -1 if unavailable
 * @material_index: the surface's material slot, or -1 if unavailable
 * @face: the hit triangle in object coordinates, for mesh face hits
 * @uv: the interpolated primary UV coordinates, when provided by the object
 * @uv2: storage for secondary UV coordinates
 * @instance_id: the instance ID for an instanced or batched mesh hit, or -1 otherwise
 *
 * A hit returned by the raycaster. The hit holds a reference to @object.
 */
typedef struct {
  GthreeObject *object;
  float distance;
  graphene_point3d_t point;
  int face_index;           // -1 means unset
  int material_index;       // -1 means unset
  graphene_triangle_t face; // In object coords, only if face_index set
  graphene_vec2_t uv;
  graphene_vec2_t uv2;
  int instance_id; // -1 means unset
} GthreeRayIntersection;

GTHREE_API
GType gthree_ray_intersection_get_type (void) G_GNUC_CONST;

GTHREE_API
void gthree_ray_intersection_free (GthreeRayIntersection *intersection);
GTHREE_API
GthreeRayIntersection *gthree_ray_intersection_copy (GthreeRayIntersection *intersection);
GTHREE_API
GthreeRayIntersection *gthree_ray_intersection_new (GthreeObject *object);

struct _GthreeRaycaster {
  GObject parent;
};

typedef struct {
  GObjectClass parent_class;
} GthreeRaycasterClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeRaycaster, g_object_unref)

GTHREE_API
GType gthree_raycaster_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeRaycaster *gthree_raycaster_new (void);
GTHREE_API
void gthree_raycaster_set_ray (GthreeRaycaster *raycaster, const graphene_ray_t *ray);
GTHREE_API
void gthree_raycaster_set_from_camera (GthreeRaycaster *raycaster,
                                       GthreeCamera *camera,
                                       float x,
                                       float y);
GTHREE_API
const graphene_ray_t *gthree_raycaster_get_ray (GthreeRaycaster *raycaster);
GTHREE_API
void gthree_raycaster_set_near (GthreeRaycaster *raycaster, float near);
GTHREE_API
float gthree_raycaster_get_near (GthreeRaycaster *raycaster);
GTHREE_API
void gthree_raycaster_set_far (GthreeRaycaster *raycaster, float far);
GTHREE_API
float gthree_raycaster_get_far (GthreeRaycaster *raycaster);
GTHREE_API
void gthree_raycaster_set_layer_mask (GthreeRaycaster *raycaster, guint32 layer_mask);
GTHREE_API
guint32 gthree_raycaster_get_layer_mask (GthreeRaycaster *raycaster);
GTHREE_API
void gthree_raycaster_set_points_threshold (GthreeRaycaster *raycaster, float threshold);
GTHREE_API
float gthree_raycaster_get_points_threshold (GthreeRaycaster *raycaster);
GTHREE_API
void gthree_raycaster_set_line_threshold (GthreeRaycaster *raycaster, float threshold);
GTHREE_API
float gthree_raycaster_get_line_threshold (GthreeRaycaster *raycaster);

GTHREE_API
GPtrArray *gthree_raycaster_intersect_object (GthreeRaycaster *raycaster,
                                              GthreeObject *object,
                                              gboolean recurse,
                                              GPtrArray *optional_target);
GTHREE_API
GPtrArray *gthree_raycaster_intersect_objects (GthreeRaycaster *raycaster,
                                               GthreeObject **objects,
                                               int n_objects,
                                               gboolean recurse,
                                               GPtrArray *optional_target);

GTHREE_API
GthreeCamera *gthree_raycaster_get_camera (GthreeRaycaster *raycaster);

G_END_DECLS

#endif /* __GTHREE_RAYCASTER_H__ */
