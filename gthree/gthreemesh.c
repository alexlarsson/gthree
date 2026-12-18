#include <math.h>
#include <epoxy/gl.h>

#include "gthreemesh.h"
#include "gthreeskinnedmesh.h"
#include "gthreemeshmaterial.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"
#include "gthreeraycaster.h"

/**
 * GthreeMesh:
 *
 * A mesh places geometry in the scene graph and specifies the materials used to draw it.
 * Geometry and materials can be shared across meshes. To use different materials for parts
 * of the same mesh, define geometry groups with gthree_geometry_add_group().
 */

typedef struct {
  GthreeGeometry *geometry;
  GPtrArray *materials;
  GthreeDrawMode draw_mode;

  GArray *morph_target_influences; /* array of floats */
  GHashTable
      *morph_target_dictionary; /* Map from morph name to index in attributes for each name */
} GthreeMeshPrivate;

enum {
  PROP_0,

  PROP_GEOMETRY,
  PROP_MATERIALS,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeMesh, gthree_mesh, GTHREE_TYPE_OBJECT)

/**
 * gthree_mesh_new:
 * @geometry: (nullable): geometry to draw
 * @material: (nullable): the initial material
 *
 * Creates a mesh and retains the supplied geometry and material. A mesh can be assembled by
 * setting these later.
 *
 * Returns: (transfer full): a new #GthreeMesh
 */
GthreeMesh *
gthree_mesh_new (GthreeGeometry *geometry, GthreeMaterial *material)
{
  g_autoptr(GPtrArray) materials = g_ptr_array_new_with_free_func (g_object_unref);

  if (material)
    g_ptr_array_add (materials, g_object_ref (material));

  GthreeMesh *mesh =
      g_object_new (gthree_mesh_get_type (), "geometry", geometry, "materials", materials, NULL);

  gthree_mesh_update_morph_targets (mesh);

  return mesh;
}

static void
gthree_mesh_init (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  priv->materials = g_ptr_array_new_with_free_func (g_object_unref);
  priv->draw_mode = GTHREE_DRAW_MODE_TRIANGLES;
}

static void
gthree_mesh_finalize (GObject *obj)
{
  GthreeMesh *mesh = GTHREE_MESH (obj);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  g_clear_object (&priv->geometry);
  g_ptr_array_unref (priv->materials);

  if (priv->morph_target_influences)
    g_array_unref (priv->morph_target_influences);
  if (priv->morph_target_dictionary)
    g_hash_table_unref (priv->morph_target_dictionary);

  G_OBJECT_CLASS (gthree_mesh_parent_class)->finalize (obj);
}

static void
gthree_mesh_update (GthreeObject *object, GthreeRenderer *renderer)
{
  GthreeMesh *mesh = GTHREE_MESH (object);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  //geometryGroup, customAttributesDirty, material;

  gthree_geometry_update (priv->geometry, renderer);

  //material.attributes && clearCustomAttributes( material );
}

gboolean
gthree_mesh_has_morph_targets (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  return priv->morph_target_influences != NULL;
}

/**
 * gthree_mesh_get_morph_targets:
 * @mesh: a mesh
 *
 * Gets the weights for the current geometry's morph targets in target order.
 *
 * Returns: (transfer none) (element-type float) (nullable): the influence array, or `NULL` if
 *   unavailable
 */
GArray *
gthree_mesh_get_morph_targets (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  return priv->morph_target_influences;
}

/**
 * gthree_mesh_set_morph_targets:
 * @mesh: a mesh
 * @morph_targets: (element-type float): the new weights in morph target order
 *
 * Copies the supplied weights into the existing influence array, up to the number of morph
 * targets on the mesh. Call gthree_mesh_update_morph_targets() first if the influence array
 * needs to be initialized.
 */
void
gthree_mesh_set_morph_targets (GthreeMesh *mesh, GArray *morph_targets)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  int i;
  int len;

  if (priv->morph_target_influences == NULL || morph_targets == NULL)
    return;

  len = MIN (morph_targets->len, priv->morph_target_influences->len);
  for (i = 0; i < len; i++)
    {
      float v = g_array_index (morph_targets, float, i);
      g_array_index (priv->morph_target_influences, float, i) = v;
    }
}

/**
 * gthree_mesh_update_morph_targets:
 * @mesh: a mesh
 *
 * Rebuilds the array of morph influences using the mesh's current geometry. Call this after
 * adding or removing morph targets on shared geometry, then set the influences for the new
 * target list.
 */
void
gthree_mesh_update_morph_targets (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  g_autoptr(GList) names = NULL;
  const char *first_name;
  GPtrArray *attributes;

  if (priv->geometry == NULL)
    return;

  names = gthree_geometry_get_morph_attributes_names (priv->geometry);
  if (names == NULL)
    return;
  first_name = names->data;

  attributes = gthree_geometry_get_morph_attributes (priv->geometry, first_name);
  if (attributes)
    {
      priv->morph_target_influences = g_array_new (FALSE, FALSE, sizeof (float));
      priv->morph_target_dictionary = g_hash_table_new (g_str_hash, g_str_equal);

      for (int m = 0; m < attributes->len; m++)
        {
          GthreeAttribute *attribute = g_ptr_array_index (attributes, m);
          const char *name = gthree_attribute_get_name (attribute);
          float zero = 0;
          g_array_append_val (priv->morph_target_influences, zero);
          g_hash_table_insert (priv->morph_target_dictionary, (char *) name, GINT_TO_POINTER (m));
        }
    }
}

static void
gthree_mesh_fill_render_list (GthreeObject *object, GthreeRenderList *list)
{
  GthreeMesh *mesh = GTHREE_MESH (object);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  gthree_geometry_fill_render_list (priv->geometry, list, NULL, priv->materials, object);
}

static gboolean
gthree_mesh_in_frustum (GthreeObject *object, const graphene_frustum_t *frustum)
{
  GthreeMesh *mesh = GTHREE_MESH (object);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  graphene_sphere_t sphere;

  if (!priv->geometry)
    return FALSE;

  const graphene_sphere_t *local =
      GTHREE_IS_INSTANCED_MESH (mesh)
          ? gthree_instanced_mesh_get_bounding_sphere (GTHREE_INSTANCED_MESH (mesh))
          : gthree_geometry_get_bounding_sphere (priv->geometry);
  if (!local)
    return FALSE;
  graphene_matrix_transform_sphere (gthree_object_get_world_matrix (object), local, &sphere);

  return graphene_frustum_intersects_sphere (frustum, &sphere);
}

static GthreeRayIntersection *
check_intersection (GthreeObject *object,
                    GthreeMaterial *material,
                    GthreeRaycaster *raycaster,
                    const graphene_ray_t *local_ray,
                    const graphene_triangle_t *triangle,
                    graphene_point3d_t *local_intersection_point)
{
  GthreeSide side = GTHREE_SIDE_FRONT;
  graphene_ray_intersection_kind_t kind;
  graphene_point3d_t world_intersection_point;
  float t, distance;
  graphene_point3d_t world_origin;
  GthreeRayIntersection *intersection;

  if (material)
    side = gthree_material_get_side (material);

  kind = graphene_ray_intersect_triangle (local_ray, triangle, &t);

  switch (side)
    {
    case GTHREE_SIDE_FRONT:
      if (kind != GRAPHENE_RAY_INTERSECTION_KIND_ENTER)
        return NULL;
      break;
    case GTHREE_SIDE_BACK:
      if (kind != GRAPHENE_RAY_INTERSECTION_KIND_LEAVE)
        return NULL;
      break;
    default: // double sided
      if (kind == GRAPHENE_RAY_INTERSECTION_KIND_NONE)
        return NULL;
      break;
    }

  graphene_ray_get_position_at (local_ray, t, local_intersection_point);

  graphene_matrix_transform_point3d (gthree_object_get_world_matrix (object),
                                     local_intersection_point, &world_intersection_point);

  graphene_ray_get_origin (gthree_raycaster_get_ray (raycaster), &world_origin);

  distance = graphene_point3d_distance (&world_intersection_point, &world_origin, NULL);

  if (distance < gthree_raycaster_get_near (raycaster) ||
      distance > gthree_raycaster_get_far (raycaster))
    return NULL;

  intersection = gthree_ray_intersection_new (object);

  intersection->distance = distance;
  intersection->point = world_intersection_point;

  return intersection;
}

void
gthree_mesh_get_morphed_vertex (GthreeMesh *mesh,
                                GthreeAttribute *position,
                                GPtrArray *morphs,
                                int index,
                                graphene_vec3_t *vertex)
{
  gthree_attribute_get_vec3 (position, index, vertex);
  if (!morphs)
    return;

  GArray *influences = gthree_mesh_get_morph_targets (mesh);
  gboolean relative = gthree_geometry_get_morph_targets_relative (gthree_mesh_get_geometry (mesh));
  graphene_vec3_t base = *vertex;
  for (guint i = 0; influences && i < MIN (influences->len, morphs->len); i++)
    {
      float influence = g_array_index (influences, float, i);
      if (influence == 0)
        continue;

      graphene_vec3_t delta;
      gthree_attribute_get_vec3 (g_ptr_array_index (morphs, i), index, &delta);
      if (!relative)
        graphene_vec3_subtract (&delta, &base, &delta);
      graphene_vec3_scale (&delta, influence, &delta);
      graphene_vec3_add (vertex, &delta, vertex);
    }
}

static void
do_geometry_intersection (GthreeObject *object,
                          GthreeMaterial *material,
                          GthreeRaycaster *raycaster,
                          const graphene_ray_t *local_ray,
                          GthreeAttribute *position,
                          GPtrArray *morph_position,
                          GthreeAttribute *uv,
                          GPtrArray *intersections,
                          int a,
                          int b,
                          int c,
                          int face_index,
                          int material_index)
{
  GthreeMesh *mesh = GTHREE_MESH (object);
  graphene_vec2_t uvA, uvB, uvC;
  GthreeRayIntersection *intersection;
  graphene_triangle_t triangle;
  graphene_point3d_t local_intersection_point;
  graphene_vec3_t va, vb, vc;

  if (!GTHREE_IS_MESH_MATERIAL (material) ||
      !gthree_mesh_material_get_morph_targets (GTHREE_MESH_MATERIAL (material)))
    morph_position = NULL;
  gthree_mesh_get_morphed_vertex (mesh, position, morph_position, a, &va);
  gthree_mesh_get_morphed_vertex (mesh, position, morph_position, b, &vb);
  gthree_mesh_get_morphed_vertex (mesh, position, morph_position, c, &vc);
  if (GTHREE_IS_SKINNED_MESH (mesh) && GTHREE_IS_MESH_MATERIAL (material) &&
      gthree_mesh_material_get_skinning (GTHREE_MESH_MATERIAL (material)))
    {
      GthreeSkinnedMesh *skinned = GTHREE_SKINNED_MESH (mesh);
      gthree_skinned_mesh_transform_vertex (skinned, a, &va);
      gthree_skinned_mesh_transform_vertex (skinned, b, &vb);
      gthree_skinned_mesh_transform_vertex (skinned, c, &vc);
    }
  graphene_triangle_init_from_vec3 (&triangle, &va, &vb, &vc);

  intersection = check_intersection (object, material, raycaster, local_ray, &triangle,
                                     &local_intersection_point);
  if (intersection)
    {
      intersection->face_index = face_index;
      intersection->face = triangle; // NOTE: In object coords, like three.js
      intersection->material_index = material_index;

      if (uv)
        {
          gthree_attribute_get_vec2 (uv, a, &uvA);
          gthree_attribute_get_vec2 (uv, b, &uvB);
          gthree_attribute_get_vec2 (uv, c, &uvC);

          graphene_triangle_get_uv (&intersection->face, &local_intersection_point, &uvA, &uvB,
                                    &uvC, &intersection->uv);
        }

      g_ptr_array_add (intersections, intersection);
    }
}

static void
gthree_mesh_raycast (GthreeObject *object, GthreeRaycaster *raycaster, GPtrArray *intersections)
{
  GthreeMesh *mesh = GTHREE_MESH (object);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  graphene_sphere_t world_sphere;
  const graphene_ray_t *world_ray;
  graphene_ray_t local_ray;
  graphene_matrix_t inverse_matrix;
  GthreeAttribute *index, *position, *uv;
  GPtrArray *morph_position;

  if (!priv->geometry || priv->materials->len == 0)
    return;

  if (priv->draw_mode >= GTHREE_DRAW_MODE_POINTS)
    {
      int n_groups = priv->materials->len > 1 ? gthree_geometry_get_n_groups (priv->geometry) : 0;
      const GthreeGeometryGroup *groups = gthree_geometry_peek_groups (priv->geometry);
      for (int i = 0; i < MAX (1, n_groups); i++)
        {
          const GthreeGeometryGroup *group = n_groups ? &groups[i] : NULL;
          GthreeMaterial *material =
              gthree_mesh_get_material (mesh, group ? group->material_index : 0);
          if (material)
            gthree_raycaster_intersect_primitives (raycaster, object, priv->geometry, material,
                                                   priv->draw_mode, group, intersections);
        }
      return;
    }

  world_ray = gthree_raycaster_get_ray (raycaster);

  gboolean skinned = GTHREE_IS_SKINNED_MESH (object);
  if (!skinned)
    {
      graphene_matrix_transform_sphere (gthree_object_get_world_matrix (object),
                                        gthree_geometry_get_bounding_sphere (priv->geometry),
                                        &world_sphere);
      if (!graphene_ray_intersects_sphere (world_ray, &world_sphere))
        return;
    }

  if (!gthree_matrix_inverse_transform (gthree_object_get_world_matrix (object), &inverse_matrix))
    return;
  graphene_matrix_transform_ray (&inverse_matrix, world_ray, &local_ray);

  // Check boundingBox before continuing
  if (!skinned &&
      !graphene_ray_intersects_box (&local_ray, gthree_geometry_get_bounding_box (priv->geometry)))
    return;

  index = gthree_geometry_get_index (priv->geometry);

  position = gthree_geometry_get_position (priv->geometry);
  if (position == NULL)
    return;

  uv = gthree_geometry_get_attribute (priv->geometry, "uv");
  morph_position = gthree_geometry_get_morph_attributes (priv->geometry, "position");

  int vertex_count = gthree_geometry_get_vertex_count (priv->geometry);
  int draw_start = gthree_geometry_get_draw_range_start (priv->geometry);
  int draw_count = gthree_geometry_get_draw_range_count (priv->geometry);
  gint64 draw_end = draw_count < 0 ? vertex_count : (gint64) draw_start + draw_count;

  const GthreeGeometryGroup whole_mesh = { 0, vertex_count, 0 };
  const GthreeGeometryGroup *groups = &whole_mesh;
  int n_groups = 1;
  if (priv->materials->len > 1)
    {
      groups = gthree_geometry_peek_groups (priv->geometry);
      n_groups = gthree_geometry_get_n_groups (priv->geometry);
    }

  for (int i = 0; i < n_groups; i++)
    {
      const GthreeGeometryGroup *group = &groups[i];
      GthreeMaterial *material = gthree_mesh_get_material (mesh, group->material_index);
      if (!material)
        continue;

      int start = MAX (0, MAX (draw_start, group->start));
      gint64 end = MIN (draw_end, (gint64) group->start + group->count);
      for (int j = start; j < end && j <= vertex_count - 3; j += 3)
        {
          int a = j, b = j + 1, c = j + 2;
          if (index)
            {
              a = gthree_attribute_get_uint (index, j);
              b = gthree_attribute_get_uint (index, j + 1);
              c = gthree_attribute_get_uint (index, j + 2);
            }
          do_geometry_intersection (object, material, raycaster, &local_ray, position,
                                    morph_position, uv, intersections, a, b, c, j / 3,
                                    group->material_index);
        }
    }
}

static void
gthree_mesh_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeMesh *mesh = GTHREE_MESH (obj);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  switch (prop_id)
    {
    case PROP_GEOMETRY:
      g_set_object (&priv->geometry, g_value_get_object (value));
      break;

    case PROP_MATERIALS:
      gthree_mesh_set_materials (mesh, g_value_get_boxed (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_mesh_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeMesh *mesh = GTHREE_MESH (obj);
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  switch (prop_id)
    {
    case PROP_GEOMETRY:
      g_value_set_object (value, priv->geometry);
      break;

    case PROP_MATERIALS:
      g_value_set_boxed (value, priv->materials);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

/**
 * gthree_mesh_get_material:
 * @mesh: a mesh
 * @index: the zero-based material slot
 *
 * Gets one material from the mesh's material list.
 *
 * Returns: (transfer none) (nullable): the material at @index, or `NULL` if the slot is
 *   absent
 */
GthreeMaterial *
gthree_mesh_get_material (GthreeMesh *mesh, int index)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  if (index >= priv->materials->len)
    return NULL;

  return g_ptr_array_index (priv->materials, index);
}

int
gthree_mesh_get_n_materials (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  return priv->materials->len;
}

/**
 * gthree_mesh_set_materials:
 * @mesh: a mesh
 * @materials: (element-type GthreeMaterial): the new list of materials
 *
 * Replaces the mesh's material list and takes a reference to each material. Geometry groups
 * select materials by their indices in this list.
 */
void
gthree_mesh_set_materials (GthreeMesh *mesh, GPtrArray *materials)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  int i;

  // Clear all
  g_ptr_array_set_size (priv->materials, 0);

  g_ptr_array_set_size (priv->materials, materials->len);
  for (i = 0; i < materials->len; i++)
    {
      GthreeMaterial *src = g_ptr_array_index (materials, i);
      if (src)
        g_ptr_array_index (priv->materials, i) = g_object_ref (src);
    }
}

void
gthree_mesh_add_material (GthreeMesh *mesh, GthreeMaterial *material)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  g_ptr_array_add (priv->materials, g_object_ref (material));
}

void
gthree_mesh_set_material (GthreeMesh *mesh, int index, GthreeMaterial *material)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);
  g_autoptr(GthreeMaterial) old_material = NULL;

  if (priv->materials->len < index + 1)
    g_ptr_array_set_size (priv->materials, index + 1);

  old_material = g_ptr_array_index (priv->materials, index);
  g_ptr_array_index (priv->materials, index) = g_object_ref (material);
}

/**
 * gthree_mesh_get_geometry:
 * @mesh: a mesh
 *
 * Returns: (transfer none) (nullable): the mesh's geometry, or `NULL` if none is set
 */
GthreeGeometry *
gthree_mesh_get_geometry (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  return priv->geometry;
}

/**
 * gthree_mesh_set_geometry:
 * @mesh: a mesh
 * @geometry: (nullable): the geometry to retain, or `NULL` to clear it
 *
 * Replaces the mesh's geometry and retains a reference to it. After replacing geometry with
 * morph targets, initialize the mesh's influences with gthree_mesh_update_morph_targets().
 */
void
gthree_mesh_set_geometry (GthreeMesh *mesh, GthreeGeometry *geometry)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  g_set_object (&priv->geometry, geometry);
}

static void
gthree_mesh_class_init (GthreeMeshClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeObjectClass *object_class = GTHREE_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_mesh_set_property;
  gobject_class->get_property = gthree_mesh_get_property;
  gobject_class->finalize = gthree_mesh_finalize;

  object_class->in_frustum = gthree_mesh_in_frustum;
  object_class->update = gthree_mesh_update;
  object_class->fill_render_list = gthree_mesh_fill_render_list;
  object_class->raycast = gthree_mesh_raycast;

  obj_props[PROP_GEOMETRY] =
      g_param_spec_object ("geometry", "Geometry", "Geometry", GTHREE_TYPE_GEOMETRY,
                           G_PARAM_READWRITE | G_PARAM_CONSTRUCT_ONLY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_MATERIALS] =
      g_param_spec_boxed ("materials", "Materials", "Materials", G_TYPE_PTR_ARRAY,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

GthreeDrawMode
gthree_mesh_get_draw_mode (GthreeMesh *mesh)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  return priv->draw_mode;
}

void
gthree_mesh_set_draw_mode (GthreeMesh *mesh, GthreeDrawMode mode)
{
  GthreeMeshPrivate *priv = gthree_mesh_get_instance_private (mesh);

  priv->draw_mode = mode;
}
