#include <math.h>
#include <epoxy/gl.h>

#include "gthreesprite.h"
#include "gthreespritematerial.h"
#include "gthreeobjectprivate.h"
#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"
#include "gthreeraycaster.h"

typedef struct {
  GthreeGeometry *geometry;
  GthreeMaterial *material;
  graphene_vec2_t center;
} GthreeSpritePrivate;

enum {
  PROP_0,

  PROP_MATERIAL,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeSprite, gthree_sprite, GTHREE_TYPE_OBJECT)

GthreeSprite *
gthree_sprite_new (GthreeMaterial *material)
{
  GthreeSprite *sprite;
  gboolean free_material = FALSE;

  if (material == NULL)
    {
      material = GTHREE_MATERIAL (gthree_sprite_material_new ());
      free_material = TRUE;
    }

  sprite = g_object_new (gthree_sprite_get_type (), "material", material, NULL);

  if (free_material)
    g_object_unref (material);

  return sprite;
}

static void
gthree_sprite_init (GthreeSprite *sprite)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  float geometry_data[] = {
    -0.5, -0.5, 0, 0, 0, 0.5, -0.5, 0, 1, 0, 0.5, 0.5, 0, 1, 1, -0.5, 0.5, 0, 0, 1,
  };
  guint16 index_data[] = {
    0, 1, 2, 0, 2, 3,
  };
  g_autoptr(GthreeAttributeArray) array =
                gthree_attribute_array_new_from_float (geometry_data, 4, 5);
  g_autoptr(GthreeAttributeArray) index_array =
                gthree_attribute_array_new_from_uint16 (index_data, 6, 1);
  g_autoptr(GthreeAttribute) pos =
                gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 4);
  g_autoptr(GthreeAttribute) uvs =
                gthree_attribute_new_with_array_interleaved ("uv", array, FALSE, 2, 3, 4);
  g_autoptr(GthreeAttribute) index = gthree_attribute_new_with_array ("index", index_array, FALSE);

  priv->geometry = gthree_geometry_new ();
  gthree_geometry_add_attribute (priv->geometry, "position", pos);
  gthree_geometry_add_attribute (priv->geometry, "uv", uvs);

  gthree_geometry_set_index (priv->geometry, index);

  graphene_vec2_init (&priv->center, 0.5, 0.5);
}

static void
gthree_sprite_finalize (GObject *obj)
{
  GthreeSprite *sprite = GTHREE_SPRITE (obj);
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  g_clear_object (&priv->geometry);
  g_clear_object (&priv->material);

  G_OBJECT_CLASS (gthree_sprite_parent_class)->finalize (obj);
}

static void
gthree_sprite_update (GthreeObject *object, GthreeRenderer *renderer)
{
  GthreeSprite *sprite = GTHREE_SPRITE (object);
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  //geometryGroup, customAttributesDirty, material;

  gthree_geometry_update (priv->geometry, renderer);

  //material.attributes && clearCustomAttributes( material );
}

static void
gthree_sprite_set_direct_uniforms (GthreeObject *object,
                                   GthreeProgram *program,
                                   GthreeRenderer *renderer)
{
  GthreeSprite *sprite = GTHREE_SPRITE (object);
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);
  gint location = gthree_program_lookup_uniform_location (program, GTHREE_QUARK (center));
  glUniform2f (location, graphene_vec2_get_x (&priv->center), graphene_vec2_get_y (&priv->center));

  GTHREE_OBJECT_CLASS (gthree_sprite_parent_class)->set_direct_uniforms (object, program, renderer);
}

static void
gthree_sprite_fill_render_list (GthreeObject *object, GthreeRenderList *list)
{
  GthreeSprite *sprite = GTHREE_SPRITE (object);
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  gthree_geometry_fill_render_list (priv->geometry, list, priv->material, NULL, object);
}

static gboolean
gthree_sprite_in_frustum (GthreeObject *object, const graphene_frustum_t *frustum)
{
  graphene_sphere_t sphere;
  graphene_point3d_t center;

  graphene_sphere_init (&sphere, graphene_point3d_init (&center, 0, 0, 0), 0.7071067811865476);

  graphene_matrix_transform_sphere (gthree_object_get_world_matrix (object), &sphere, &sphere);

  return graphene_frustum_intersects_sphere (frustum, &sphere);
}

static void
gthree_sprite_raycast (GthreeObject *object, GthreeRaycaster *raycaster, GPtrArray *intersections)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (GTHREE_SPRITE (object));
  GthreeCamera *camera = gthree_raycaster_get_camera (raycaster);
  if (!camera || !GTHREE_IS_SPRITE_MATERIAL (priv->material))
    return;

  GthreeSpriteMaterial *material = GTHREE_SPRITE_MATERIAL (priv->material);
  const graphene_matrix_t *matrix = gthree_object_get_world_matrix (object);
  graphene_matrix_t view;
  if (!gthree_matrix_inverse_transform (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)),
                                        &view))
    return;

  graphene_point3d_t center = { graphene_matrix_get_x_translation (matrix),
                                graphene_matrix_get_y_translation (matrix),
                                graphene_matrix_get_z_translation (matrix) };
  graphene_matrix_transform_point3d (&view, &center, &center);

  const graphene_ray_t *ray = gthree_raycaster_get_ray (raycaster);
  graphene_point3d_t origin;
  graphene_vec3_t direction;
  graphene_ray_get_origin (ray, &origin);
  graphene_ray_get_direction (ray, &direction);
  graphene_matrix_transform_point3d (&view, &origin, &origin);
  graphene_matrix_transform_vec3 (&view, &direction, &direction);
  float z = graphene_vec3_get_z (&direction);
  if (z == 0)
    return;
  float distance = (center.z - origin.z) / z;
  if (!isfinite (distance) || distance < 0 || distance < gthree_raycaster_get_near (raycaster) ||
      distance > gthree_raycaster_get_far (raycaster))
    return;

  graphene_vec3_t axis;
  graphene_matrix_transform_vec3 (matrix, graphene_vec3_x_axis (), &axis);
  float width = graphene_vec3_length (&axis);
  graphene_matrix_transform_vec3 (matrix, graphene_vec3_y_axis (), &axis);
  float height = graphene_vec3_length (&axis);
  if (GTHREE_IS_PERSPECTIVE_CAMERA (camera) &&
      !gthree_sprite_material_get_size_attenuation (material))
    {
      width *= -center.z;
      height *= -center.z;
    }
  if (width <= 0 || height <= 0)
    return;

  float rotation = gthree_sprite_material_get_rotation (material);
  float c = cosf (rotation), s = sinf (rotation);
  float x = origin.x + distance * graphene_vec3_get_x (&direction) - center.x;
  float y = origin.y + distance * graphene_vec3_get_y (&direction) - center.y;
  float u = (c * x + s * y) / width + graphene_vec2_get_x (&priv->center);
  float v = (-s * x + c * y) / height + graphene_vec2_get_y (&priv->center);
  if (!(u >= 0 && u <= 1 && v >= 0 && v <= 1))
    return;

  GthreeRayIntersection *hit = gthree_ray_intersection_new (object);
  hit->distance = distance;
  graphene_ray_get_position_at (ray, distance, &hit->point);
  graphene_vec2_init (&hit->uv, u, v);
  g_ptr_array_add (intersections, hit);
}

static void
gthree_sprite_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeSprite *sprite = GTHREE_SPRITE (obj);

  switch (prop_id)
    {
    case PROP_MATERIAL:
      gthree_sprite_set_material (sprite, g_value_get_object (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_sprite_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeSprite *sprite = GTHREE_SPRITE (obj);
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  switch (prop_id)
    {
    case PROP_MATERIAL:
      g_value_set_object (value, priv->material);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

/**
 * gthree_sprite_get_material:
 *
 * Returns: (transfer none):
 */
GthreeMaterial *
gthree_sprite_get_material (GthreeSprite *sprite)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  return priv->material;
}

void
gthree_sprite_set_material (GthreeSprite *sprite, GthreeMaterial *material)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  g_set_object (&priv->material, material);
}

const graphene_vec2_t *
gthree_sprite_get_center (GthreeSprite *sprite)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  return &priv->center;
}

void
gthree_sprite_set_center (GthreeSprite *sprite, const graphene_vec2_t *center)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  priv->center = *center;
}

GthreeGeometry *
gthree_sprite_get_geometry (GthreeSprite *sprite)
{
  GthreeSpritePrivate *priv = gthree_sprite_get_instance_private (sprite);

  return priv->geometry;
}

static void
gthree_sprite_class_init (GthreeSpriteClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GthreeObjectClass *object_class = GTHREE_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_sprite_set_property;
  gobject_class->get_property = gthree_sprite_get_property;
  gobject_class->finalize = gthree_sprite_finalize;

  object_class->in_frustum = gthree_sprite_in_frustum;
  object_class->raycast = gthree_sprite_raycast;
  object_class->update = gthree_sprite_update;
  object_class->fill_render_list = gthree_sprite_fill_render_list;
  object_class->set_direct_uniforms = gthree_sprite_set_direct_uniforms;

  obj_props[PROP_MATERIAL] =
      g_param_spec_object ("material", "Material", "Material", GTHREE_TYPE_MATERIAL,
                           G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}
