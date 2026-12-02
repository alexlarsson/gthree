#include <math.h>
#include "gthreelinesegments2.h"
#include "gthreeraycaster.h"
#include "gthreeattribute.h"
#include "gthreeprivate.h"

G_DEFINE_TYPE (GthreeLineSegments2, gthree_line_segments2, GTHREE_TYPE_MESH)

static float
closest_ray_segment (const graphene_ray_t *ray,
                     const graphene_point3d_t *a,
                     const graphene_point3d_t *b,
                     graphene_point3d_t *point)
{
  graphene_point3d_t origin;
  graphene_vec3_t direction, v, w;
  graphene_ray_get_origin (ray, &origin);
  graphene_ray_get_direction (ray, &direction);
  graphene_vec3_init (&v, b->x - a->x, b->y - a->y, b->z - a->z);
  graphene_vec3_init (&w, origin.x - a->x, origin.y - a->y, origin.z - a->z);
  float c = graphene_vec3_dot (&v, &v);
  float bv = graphene_vec3_dot (&direction, &v);
  float d = graphene_vec3_dot (&direction, &w);
  float e = graphene_vec3_dot (&v, &w);
  float denominator = c - bv * bv;
  float segment_t = denominator > 1e-12f ? CLAMP ((e - bv * d) / denominator, 0, 1) : 0;
  float ray_t = bv * segment_t - d;
  if (ray_t < 0)
    {
      ray_t = 0;
      segment_t = c > 0 ? CLAMP (e / c, 0, 1) : 0;
    }
  graphene_ray_get_position_at (ray, ray_t, point);
  graphene_point3d_t on_segment = { a->x + (b->x - a->x) * segment_t,
                                    a->y + (b->y - a->y) * segment_t,
                                    a->z + (b->z - a->z) * segment_t };
  return graphene_point3d_distance (point, &on_segment, NULL);
}

static void
project_point (GthreeCamera *camera, const graphene_point3d_t *point, graphene_vec3_t *result)
{
  graphene_vec4_t value;
  graphene_vec4_init (&value, point->x, point->y, point->z, 1);
  graphene_matrix_transform_vec4 (gthree_camera_get_projection_matrix (camera), &value, &value);
  graphene_vec4_scale (&value, 1.f / graphene_vec4_get_w (&value), &value);
  graphene_vec4_get_xyz (&value, result);
}

static gboolean
screen_hit (GthreeCamera *camera,
            const graphene_ray_t *ray,
            GthreeLineMaterial *material,
            const graphene_point3d_t *a,
            const graphene_point3d_t *b)
{
  const graphene_vec2_t *resolution = gthree_line_material_get_resolution (material);
  if (graphene_vec2_get_x (resolution) <= 0 || graphene_vec2_get_y (resolution) <= 0)
    return FALSE;
  const graphene_matrix_t *view = gthree_camera_get_world_inverse_matrix (camera);
  graphene_point3d_t start, end, origin;
  graphene_matrix_transform_point3d (view, a, &start);
  graphene_matrix_transform_point3d (view, b, &end);
  float near = -gthree_camera_get_near (camera);
  if (start.z > near && end.z > near)
    return FALSE;
  if (start.z > near)
    graphene_point3d_interpolate (&start, &end, (start.z - near) / (start.z - end.z), &start);
  else if (end.z > near)
    graphene_point3d_interpolate (&end, &start, (end.z - near) / (end.z - start.z), &end);
  graphene_ray_get_position_at (ray, 1, &origin);
  graphene_matrix_transform_point3d (view, &origin, &origin);
  graphene_vec3_t sa, sb, so;
  project_point (camera, &start, &sa);
  project_point (camera, &end, &sb);
  project_point (camera, &origin, &so);
  float sx = graphene_vec2_get_x (resolution) * 0.5f;
  float sy = graphene_vec2_get_y (resolution) * 0.5f;
  float ax = graphene_vec3_get_x (&sa) * sx, ay = graphene_vec3_get_y (&sa) * sy;
  float dx = (graphene_vec3_get_x (&sb) - graphene_vec3_get_x (&sa)) * sx;
  float dy = (graphene_vec3_get_y (&sb) - graphene_vec3_get_y (&sa)) * sy;
  float ox = graphene_vec3_get_x (&so) * sx - ax, oy = graphene_vec3_get_y (&so) * sy - ay;
  float length2 = dx * dx + dy * dy;
  float t = length2 > 0 ? CLAMP ((ox * dx + oy * dy) / length2, 0, 1) : 0;
  float z = graphene_vec3_get_z (&sa) + (graphene_vec3_get_z (&sb) - graphene_vec3_get_z (&sa)) * t;
  float width = gthree_line_material_get_line_width (material) * 0.5f;
  return z >= -1 && z <= 1 &&
         (ox - t * dx) * (ox - t * dx) + (oy - t * dy) * (oy - t * dy) <= width * width;
}

static void
raycast (GthreeObject *object, GthreeRaycaster *raycaster, GPtrArray *intersections)
{
  GthreeMaterial *base = gthree_mesh_get_material (GTHREE_MESH (object), 0);
  if (!GTHREE_IS_LINE_MATERIAL (base))
    return;
  GthreeLineMaterial *material = GTHREE_LINE_MATERIAL (base);
  if (gthree_line_material_get_line_width (material) <= 0)
    return;
  gboolean world = gthree_line_material_get_world_units (material);
  GthreeCamera *camera = gthree_raycaster_get_camera (raycaster);
  if (!world && !camera)
    return;
  GthreeGeometry *geometry = gthree_mesh_get_geometry (GTHREE_MESH (object));
  GthreeAttribute *start = gthree_geometry_get_attribute (geometry, "instanceStart");
  GthreeAttribute *end = gthree_geometry_get_attribute (geometry, "instanceEnd");
  if (!start || !end)
    return;
  int count = MIN (gthree_geometry_get_instance_count (geometry),
                   gthree_geometry_get_max_instance_count (geometry));
  const graphene_ray_t *ray = gthree_raycaster_get_ray (raycaster);
  const graphene_matrix_t *matrix = gthree_object_get_world_matrix (object);
  graphene_point3d_t origin;
  graphene_ray_get_origin (ray, &origin);
  for (int i = 0; i < count; i++)
    {
      graphene_point3d_t a, b, point;
      gthree_attribute_get_point3d (start, i, &a);
      gthree_attribute_get_point3d (end, i, &b);
      if (graphene_point3d_distance (&a, &b, NULL) < 1e-8f)
        continue;
      graphene_matrix_transform_point3d (matrix, &a, &a);
      graphene_matrix_transform_point3d (matrix, &b, &b);
      float margin = closest_ray_segment (ray, &a, &b, &point);
      gboolean hit = world ? margin <= gthree_line_material_get_line_width (material) * 0.5f
                           : screen_hit (camera, ray, material, &a, &b);
      if (!hit)
        continue;
      float distance = graphene_point3d_distance (&origin, &point, NULL);
      if (distance < gthree_raycaster_get_near (raycaster) ||
          distance > gthree_raycaster_get_far (raycaster))
        continue;
      GthreeRayIntersection *intersection = gthree_ray_intersection_new (object);
      intersection->distance = distance;
      intersection->point = point;
      intersection->face_index = i;
      g_ptr_array_add (intersections, intersection);
    }
}

static void
gthree_line_segments2_class_init (GthreeLineSegments2Class *klass)
{
  GTHREE_OBJECT_CLASS (klass)->raycast = raycast;
}

static void
gthree_line_segments2_init (GthreeLineSegments2 *self)
{
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (self), FALSE);
}

/**
 * gthree_line_segments2_new:
 * @geometry: wide segment geometry
 * @material: wide-line material
 *
 * Returns: (transfer full): wide segments drawn with instanced triangles
 */
GthreeLineSegments2 *
gthree_line_segments2_new (GthreeLineSegmentsGeometry *geometry, GthreeLineMaterial *material)
{
  GthreeLineSegments2 *line = g_object_new (GTHREE_TYPE_LINE_SEGMENTS2, "geometry", geometry, NULL);
  gthree_mesh_set_material (GTHREE_MESH (line), 0, GTHREE_MATERIAL (material));
  return line;
}

void
gthree_line_segments2_compute_line_distances (GthreeLineSegments2 *self)
{
  GthreeGeometry *geometry = gthree_mesh_get_geometry (GTHREE_MESH (self));
  g_return_if_fail (GTHREE_IS_LINE_SEGMENTS_GEOMETRY (geometry));
  gthree_line_segments_geometry_compute_line_distances (GTHREE_LINE_SEGMENTS_GEOMETRY (geometry));
}
