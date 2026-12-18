#include "gthreeraycaster.h"
#include "gthreemeshmaterial.h"
#include "gthreeperspectivecamera.h"
#include "gthreeorthographiccamera.h"
#include "gthreeprivate.h"

/**
 * GthreeRaycaster:
 *
 * The raycaster asks individual scene objects for intersections. To pick an object under a
 * pointer, create a ray from a camera and normalized device coordinates, then intersect a
 * scene subtree or a list of candidate objects. Results are ordered with the closest hit
 * first.
 */

typedef struct {
  graphene_ray_t ray;
  GthreeCamera *camera;
  float near;
  float far;
  float points_threshold;
  float line_threshold;
  guint32 layer_mask;
} GthreeRaycasterPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeRaycaster, gthree_raycaster, G_TYPE_OBJECT)

void
gthree_ray_intersection_free (GthreeRayIntersection *intersection)
{
  g_clear_object (&intersection->object);
  g_free (intersection);
}

GthreeRayIntersection *
gthree_ray_intersection_copy (GthreeRayIntersection *intersection)
{
  GthreeRayIntersection *copy = gthree_ray_intersection_new (NULL);
  *copy = *intersection;
  if (copy->object)
    g_object_ref (copy->object);

  return copy;
}

GthreeRayIntersection *
gthree_ray_intersection_new (GthreeObject *object)
{
  GthreeRayIntersection *intersection = g_new0 (GthreeRayIntersection, 1);

  intersection->face_index = -1;
  intersection->material_index = -1;
  intersection->instance_id = -1;
  if (object)
    intersection->object = g_object_ref (object);

  return intersection;
}

static gint
compare_intersection (gconstpointer a, gconstpointer b)
{
  const GthreeRayIntersection *aa = *(const GthreeRayIntersection **) a;
  const GthreeRayIntersection *bb = *(const GthreeRayIntersection **) b;

  if (aa->distance < bb->distance)
    return -1;
  else if (aa->distance > bb->distance)
    return 1;
  return 0;
}

G_DEFINE_BOXED_TYPE (GthreeRayIntersection,
                     gthree_ray_intersection,
                     gthree_ray_intersection_copy,
                     gthree_ray_intersection_free);

static void
gthree_raycaster_init (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  graphene_ray_init (&priv->ray, graphene_point3d_zero (), graphene_vec3_x_axis ());
  priv->near = 0;
  priv->far = INFINITY;
  priv->points_threshold = 1;
  priv->line_threshold = 1;
  priv->layer_mask = G_MAXUINT32;
}

static void
gthree_raycaster_finalize (GObject *obj)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (GTHREE_RAYCASTER (obj));
  g_clear_object (&priv->camera);
  G_OBJECT_CLASS (gthree_raycaster_parent_class)->finalize (obj);
}

static void
gthree_raycaster_class_init (GthreeRaycasterClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_raycaster_finalize;
}

/**
 * gthree_raycaster_new:
 *
 * Creates a raycaster with a default near distance of zero and an unlimited far distance.
 *
 * Returns: (transfer full): a new #GthreeRaycaster
 */
GthreeRaycaster *
gthree_raycaster_new (void)
{
  return g_object_new (gthree_raycaster_get_type (), NULL);
}

/**
 * gthree_raycaster_set_ray:
 * @raycaster: a raycaster
 * @ray: the world-space ray to copy
 *
 * Sets a ray directly. For objects that require a camera to determine their rendered shape,
 * set the ray from a camera before testing for intersections.
 */
void
gthree_raycaster_set_ray (GthreeRaycaster *raycaster, const graphene_ray_t *ray)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  priv->ray = *ray;
}

/**
 * gthree_raycaster_set_from_camera:
 * @raycaster: a raycaster
 * @camera: the perspective or orthographic camera used for picking
 * @x: the horizontal normalized device coordinate, from -1 at the left to 1 at the right
 * @y: the vertical normalized device coordinate, from -1 at the bottom to 1 at the top
 *
 * Builds a world-space ray through the selected point in the camera view and retains
 * @camera. Make sure the camera's world matrix is current before calling this function.
 */
void
gthree_raycaster_set_from_camera (GthreeRaycaster *raycaster,
                                  GthreeCamera *camera,
                                  float x,
                                  float y)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  graphene_vec3_t origin, direction;
  g_set_object (&priv->camera, camera);

  if (GTHREE_IS_PERSPECTIVE_CAMERA (camera))
    {
      graphene_vec4_t origin4;
      graphene_matrix_get_row (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)), 3,
                               &origin4);

      graphene_vec4_get_xyz (&origin4, &origin);

      gthree_camera_unproject (camera, graphene_vec3_init (&direction, x, y, 0.5), &direction);
      graphene_vec3_subtract (&direction, &origin, &direction);
      graphene_vec3_normalize (&direction, &direction);
    }
  else if (GTHREE_IS_ORTHOGRAPHIC_CAMERA (camera))
    {
      // set origin in plane of camera
      graphene_vec3_init (&origin, x, y,
                          (gthree_camera_get_near (camera) + gthree_camera_get_far (camera)) /
                              (gthree_camera_get_near (camera) - gthree_camera_get_far (camera)));
      gthree_camera_unproject (camera, &origin, &origin);

      graphene_matrix_transform_vec3 (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)),
                                      graphene_vec3_init (&direction, 0, 0, -1), &direction);
    }
  else
    g_assert_not_reached ();

  graphene_ray_init_from_vec3 (&priv->ray, &origin, &direction);
}

/**
 * gthree_raycaster_get_ray:
 * @raycaster: a raycaster
 *
 * Returns: (transfer none): the current ray in world coordinates
 */
const graphene_ray_t *
gthree_raycaster_get_ray (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  return &priv->ray;
}

/**
 * gthree_raycaster_set_near:
 * @raycaster: a raycaster
 * @near: the minimum distance from the ray origin
 *
 * Sets the near distance used by intersection tests that support distance filtering, such as
 * mesh picking.
 */
void
gthree_raycaster_set_near (GthreeRaycaster *raycaster, float near)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  priv->near = near;
}

float
gthree_raycaster_get_near (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  return priv->near;
}

/**
 * gthree_raycaster_set_far:
 * @raycaster: a raycaster
 * @far: the maximum distance from the ray origin
 *
 * Sets the far distance used by intersection tests that support distance filtering. Use
 * `INFINITY` to have no distance cutoff.
 */
void
gthree_raycaster_set_far (GthreeRaycaster *raycaster, float far)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  priv->far = far;
}

float
gthree_raycaster_get_far (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);

  return priv->far;
}

/**
 * gthree_raycaster_set_layer_mask:
 * @raycaster: a raycaster
 * @layer_mask: the layers eligible for picking
 *
 * Tests objects that share at least one layer with @layer_mask. By default all
 * layers are enabled. Children are filtered independently of their parents.
 */
void
gthree_raycaster_set_layer_mask (GthreeRaycaster *raycaster, guint32 layer_mask)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  priv->layer_mask = layer_mask;
}

guint32
gthree_raycaster_get_layer_mask (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  return priv->layer_mask;
}

/**
 * gthree_raycaster_set_points_threshold:
 * @raycaster: a raycaster
 * @threshold: maximum distance from the ray to a point, in world units
 *
 * Sets the picking tolerance for point primitives. The default is 1.
 */
void
gthree_raycaster_set_points_threshold (GthreeRaycaster *raycaster, float threshold)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  g_return_if_fail (isfinite (threshold) && threshold >= 0);
  priv->points_threshold = threshold;
}

float
gthree_raycaster_get_points_threshold (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  return priv->points_threshold;
}

/**
 * gthree_raycaster_set_line_threshold:
 * @raycaster: a raycaster
 * @threshold: maximum distance from the ray to a thin line, in world units
 *
 * Sets the picking tolerance for thin line primitives. The default is 1.
 */
void
gthree_raycaster_set_line_threshold (GthreeRaycaster *raycaster, float threshold)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  g_return_if_fail (isfinite (threshold) && threshold >= 0);
  priv->line_threshold = threshold;
}

float
gthree_raycaster_get_line_threshold (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  return priv->line_threshold;
}

float
gthree_ray_get_segment_distance (const graphene_ray_t *ray,
                                 const graphene_point3d_t *a,
                                 const graphene_point3d_t *b,
                                 graphene_point3d_t *ray_point,
                                 graphene_point3d_t *segment_point)
{
  graphene_point3d_t origin, point;
  graphene_vec3_t direction, segment, offset, normal, offset_normal;
  graphene_ray_get_origin (ray, &origin);
  graphene_ray_get_direction (ray, &direction);
  graphene_vec3_init (&segment, b->x - a->x, b->y - a->y, b->z - a->z);
  graphene_vec3_init (&offset, a->x - origin.x, a->y - origin.y, a->z - origin.z);
  graphene_vec3_cross (&direction, &segment, &normal);
  graphene_vec3_cross (&direction, &offset, &offset_normal);

  float denominator = graphene_vec3_dot (&normal, &normal);
  float segment_t = denominator > 0
                        ? CLAMP (-graphene_vec3_dot (&offset_normal, &normal) / denominator, 0, 1)
                        : 0;
  float start_t = graphene_vec3_dot (&direction, &offset);
  float step_t = graphene_vec3_dot (&direction, &segment);
  float ray_t = start_t + segment_t * step_t;
  if (ray_t < 0)
    {
      float length_squared = graphene_vec3_dot (&segment, &segment);
      if (length_squared > 0)
        segment_t = CLAMP (-graphene_vec3_dot (&segment, &offset) / length_squared, 0, 1);
      ray_t = 0;
    }

  graphene_ray_get_position_at (ray, ray_t, ray_point);
  graphene_point3d_interpolate (a, b, segment_t, &point);
  if (segment_point)
    *segment_point = point;
  return graphene_point3d_distance (ray_point, &point, NULL);
}

static void
get_world_vertex (GthreeMesh *mesh,
                  GthreeSkinnedMesh *skinned,
                  GthreeAttribute *position,
                  GPtrArray *morphs,
                  guint index,
                  const graphene_matrix_t *matrix,
                  graphene_point3d_t *point)
{
  graphene_vec3_t vertex;
  gthree_mesh_get_morphed_vertex (mesh, position, morphs, index, &vertex);
  if (skinned)
    gthree_skinned_mesh_transform_vertex (skinned, index, &vertex);
  graphene_point3d_init_from_vec3 (point, &vertex);
  graphene_matrix_transform_point3d (matrix, point, point);
}

void
gthree_raycaster_intersect_primitives (GthreeRaycaster *raycaster,
                                       GthreeObject *object,
                                       GthreeGeometry *geometry,
                                       GthreeMaterial *material,
                                       GthreeDrawMode mode,
                                       const GthreeGeometryGroup *group,
                                       GPtrArray *intersections)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  GthreeAttribute *position = gthree_geometry_get_position (geometry);
  if (!position)
    return;

  GthreeAttribute *index = gthree_geometry_get_index (geometry);
  int vertex_count = gthree_attribute_get_count (position);
  if (vertex_count == 0)
    return;
  int element_count = index ? gthree_attribute_get_count (index) : vertex_count;
  int draw_start = gthree_geometry_get_draw_range_start (geometry);
  int draw_count = gthree_geometry_get_draw_range_count (geometry);
  int start = MAX (0, draw_start);
  int end =
      MIN (element_count, (gint64) draw_start + (draw_count < 0 ? element_count : draw_count));
  if (group)
    {
      start = MAX (start, group->start);
      int count = group->count < 0 ? element_count : group->count;
      end = MIN (end, (gint64) group->start + count);
    }

  gboolean points = mode == GTHREE_DRAW_MODE_POINTS;
  if (end - (gint64) start < (points ? 1 : 2))
    return;

  GthreeMesh *mesh = GTHREE_IS_MESH (object) ? GTHREE_MESH (object) : NULL;
  GthreeSkinnedMesh *skinned = NULL;
  GPtrArray *morphs = NULL;
  if (mesh && GTHREE_IS_MESH_MATERIAL (material))
    {
      GthreeMeshMaterial *mesh_material = GTHREE_MESH_MATERIAL (material);
      if (gthree_mesh_material_get_morph_targets (mesh_material))
        morphs = gthree_geometry_get_morph_attributes (geometry, "position");
      if (GTHREE_IS_SKINNED_MESH (mesh) && gthree_mesh_material_get_skinning (mesh_material))
        skinned = GTHREE_SKINNED_MESH (mesh);
    }

  const graphene_matrix_t *matrix = gthree_object_get_world_matrix (object);
  float threshold = points ? priv->points_threshold : priv->line_threshold;
  if (!morphs && !skinned)
    {
      graphene_box_t bounds;
      graphene_matrix_transform_box (matrix, gthree_geometry_get_bounding_box (geometry), &bounds);
      graphene_box_expand_scalar (&bounds, threshold, &bounds);
      if (!graphene_ray_intersects_box (&priv->ray, &bounds))
        return;
    }

  graphene_point3d_t origin;
  graphene_ray_get_origin (&priv->ray, &origin);
  int step = mode == GTHREE_DRAW_MODE_LINES ? 2 : 1;
  int limit = points || mode == GTHREE_DRAW_MODE_LINE_LOOP ? end : end - 1;
  for (int i = start; i < limit; i += step)
    {
      guint a = index ? gthree_attribute_get_uint (index, i) : i;
      if (a >= (guint) vertex_count)
        continue;

      graphene_point3d_t vertex, point, ray_point;
      get_world_vertex (mesh, skinned, position, morphs, a, matrix, &vertex);
      float margin;
      if (points)
        {
          graphene_ray_get_closest_point_to_point (&priv->ray, &vertex, &ray_point);
          margin = graphene_point3d_distance (&vertex, &ray_point, NULL);
          point = ray_point;
        }
      else
        {
          int next = i + 1 == end ? start : i + 1;
          guint b = index ? gthree_attribute_get_uint (index, next) : next;
          if (b >= (guint) vertex_count)
            continue;
          graphene_point3d_t other;
          get_world_vertex (mesh, skinned, position, morphs, b, matrix, &other);
          margin =
              gthree_ray_get_segment_distance (&priv->ray, &vertex, &other, &ray_point, &point);
        }

      if (!(margin <= threshold))
        continue;
      float distance = graphene_point3d_distance (&origin, &ray_point, NULL);
      if (!(distance >= priv->near && distance <= priv->far))
        continue;

      GthreeRayIntersection *hit = gthree_ray_intersection_new (object);
      hit->distance = distance;
      hit->point = point;
      hit->face_index = points ? (int) a : i;
      if (mesh)
        hit->material_index = group ? group->material_index : 0;
      g_ptr_array_add (intersections, hit);
    }
}

static void
intersect_object (GthreeRaycaster *raycaster,
                  GthreeObject *object,
                  gboolean recurse,
                  GPtrArray *intersections)
{
  if (!gthree_object_get_visible (object))
    return;

  gthree_object_raycast (object, raycaster, intersections);

  if (recurse)
    {
      GthreeObjectIter iter;
      GthreeObject *child;

      gthree_object_iter_init (&iter, object);
      while (gthree_object_iter_next (&iter, &child))
        intersect_object (raycaster, child, TRUE, intersections);
    }
}

/**
 * gthree_raycaster_intersect_objects:
 * @raycaster: a raycaster
 * @objects: (array length=n_objects): the objects to test
 * @n_objects: how many objects are in @objects
 * @recurse: whether to test descendants
 * @optional_target: (nullable) (element-type GthreeRayIntersection): array to append to, or
 *   `NULL` to allocate one
 *
 * Tests for intersections and sorts the entire result array by distance from the ray origin,
 * closest first. Invisible nodes and their subtrees are skipped. The caller must update
 * world transforms before testing and clear a reused array if only new hits are wanted.
 *
 * Returns: (transfer container) (element-type GthreeRayIntersection): a new reference to the
 *   result array. An array allocated here frees its hits when released
 */
GPtrArray *
gthree_raycaster_intersect_objects (GthreeRaycaster *raycaster,
                                    GthreeObject **objects,
                                    int n_objects,
                                    gboolean recurse,
                                    GPtrArray *optional_target)
{
  GPtrArray *target = NULL;
  int i;

  if (optional_target != NULL)
    target = g_ptr_array_ref (optional_target);
  else
    target = g_ptr_array_new_with_free_func ((GDestroyNotify) gthree_ray_intersection_free);

  for (i = 0; i < n_objects; i++)
    intersect_object (raycaster, objects[i], recurse, target);

  g_ptr_array_sort (target, compare_intersection);

  return target;
}

/**
 * gthree_raycaster_intersect_object:
 * @raycaster: a raycaster
 * @object: the object to test
 * @recurse: whether to test descendants
 * @optional_target: (nullable) (element-type GthreeRayIntersection): array to append to, or
 *   `NULL` to allocate one
 *
 * Tests for intersections and sorts the entire result array by distance from the ray origin,
 * closest first. Invisible nodes and their subtrees are skipped. The caller must update
 * world transforms before testing and clear a reused array if only new hits are wanted.
 *
 * Returns: (transfer container) (element-type GthreeRayIntersection): a new reference to the
 *   result array. An array allocated here frees its hits when released
 */
GPtrArray *
gthree_raycaster_intersect_object (GthreeRaycaster *raycaster,
                                   GthreeObject *object,
                                   gboolean recurse,
                                   GPtrArray *optional_target)
{
  return gthree_raycaster_intersect_objects (raycaster, &object, 1, recurse, optional_target);
}

/**
 * gthree_raycaster_get_camera:
 * @raycaster: a raycaster
 *
 * Returns: (nullable) (transfer none): camera last supplied to gthree_raycaster_set_from_camera()
 */
GthreeCamera *
gthree_raycaster_get_camera (GthreeRaycaster *raycaster)
{
  GthreeRaycasterPrivate *priv = gthree_raycaster_get_instance_private (raycaster);
  return priv->camera;
}
