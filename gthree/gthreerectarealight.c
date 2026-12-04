#include "gthreerectarealight.h"
#include "gthreecamera.h"
#include "gthreeprivate.h"

/**
 * SECTION:gthreerectarealight
 * @short_description: A rectangular area light for PBR materials
 *
 * Emits uniformly from a rectangle in the local XY plane toward local negative Z.
 * Width and height specify its dimensions independently of object scale, matching
 * three.js. Position and rotation follow the scene graph. Intensity is luminance
 * in nits. Rectangular area lights illuminate #GthreeMeshStandardMaterial and
 * #GthreeMeshPhysicalMaterial and do not cast shadows. Lookup textures are
 * initialized automatically by the renderer.
 */

typedef struct {
  float width;
  float height;
  GthreeUniforms *uniforms;
} GthreeRectAreaLightPrivate;

enum {
  PROP_0,
  PROP_WIDTH,
  PROP_HEIGHT,
  N_PROPS
};

static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeRectAreaLight, gthree_rect_area_light, GTHREE_TYPE_LIGHT)

/**
 * gthree_rect_area_light_new:
 * @color: linear light color
 * @intensity: luminance in nits
 * @width: rectangle width
 * @height: rectangle height
 *
 * Returns: (transfer full): a rectangular area light
 */
GthreeRectAreaLight *
gthree_rect_area_light_new (const graphene_vec3_t *color,
                            float intensity,
                            float width,
                            float height)
{
  return g_object_new (GTHREE_TYPE_RECT_AREA_LIGHT, "color", color, "intensity", intensity, "width",
                       width, "height", height, NULL);
}

static void
gthree_rect_area_light_init (GthreeRectAreaLight *light)
{
  GthreeRectAreaLightPrivate *priv = gthree_rect_area_light_get_instance_private (light);
  GthreeUniformsDefinition definitions[] = {
    { "color", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "position", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "halfWidth", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
    { "halfHeight", GTHREE_UNIFORM_TYPE_VECTOR3, NULL },
  };

  priv->width = priv->height = 10;
  priv->uniforms = gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
}

static void
gthree_rect_area_light_finalize (GObject *object)
{
  GthreeRectAreaLightPrivate *priv =
      gthree_rect_area_light_get_instance_private (GTHREE_RECT_AREA_LIGHT (object));
  g_clear_object (&priv->uniforms);
  G_OBJECT_CLASS (gthree_rect_area_light_parent_class)->finalize (object);
}

static void
gthree_rect_area_light_real_setup (GthreeLight *light,
                                   GthreeCamera *camera,
                                   GthreeLightSetup *setup)
{
  GthreeRectAreaLightPrivate *priv =
      gthree_rect_area_light_get_instance_private (GTHREE_RECT_AREA_LIGHT (light));
  const graphene_matrix_t *world = gthree_object_get_world_matrix (GTHREE_OBJECT (light));
  const graphene_matrix_t *view = gthree_camera_get_world_inverse_matrix (camera);
  graphene_vec4_t vector;
  graphene_vec3_t color, position, half_width, half_height;

  if (priv->width == 0 || priv->height == 0)
    return;

  graphene_vec3_scale (gthree_light_get_color (light), gthree_light_get_intensity (light), &color);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (color), &color);
  graphene_matrix_get_row (world, 3, &vector);
  graphene_matrix_transform_vec4 (view, &vector, &vector);
  graphene_vec4_get_xyz (&vector, &position);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (position), &position);

  graphene_matrix_get_row (world, 0, &vector);
  graphene_matrix_transform_vec4 (view, &vector, &vector);
  graphene_vec4_get_xyz (&vector, &half_width);
  graphene_vec3_normalize (&half_width, &half_width);
  graphene_vec3_scale (&half_width, priv->width * 0.5f, &half_width);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (halfWidth), &half_width);

  graphene_matrix_get_row (world, 1, &vector);
  graphene_matrix_transform_vec4 (view, &vector, &vector);
  graphene_vec4_get_xyz (&vector, &half_height);
  graphene_vec3_normalize (&half_height, &half_height);
  graphene_vec3_scale (&half_height, priv->height * 0.5f, &half_height);
  gthree_uniforms_setq_vec3 (priv->uniforms, GTHREE_QUARK (halfHeight), &half_height);

  g_ptr_array_add (setup->rect_area, priv->uniforms);
}

float
gthree_rect_area_light_get_width (GthreeRectAreaLight *light)
{
  GthreeRectAreaLightPrivate *priv = gthree_rect_area_light_get_instance_private (light);
  return priv->width;
}

void
gthree_rect_area_light_set_width (GthreeRectAreaLight *light, float width)
{
  GthreeRectAreaLightPrivate *priv = gthree_rect_area_light_get_instance_private (light);
  g_return_if_fail (width >= 0 && width <= G_MAXFLOAT);
  if (priv->width == width)
    return;
  priv->width = width;
  g_object_notify_by_pspec (G_OBJECT (light), obj_props[PROP_WIDTH]);
}

float
gthree_rect_area_light_get_height (GthreeRectAreaLight *light)
{
  GthreeRectAreaLightPrivate *priv = gthree_rect_area_light_get_instance_private (light);
  return priv->height;
}

void
gthree_rect_area_light_set_height (GthreeRectAreaLight *light, float height)
{
  GthreeRectAreaLightPrivate *priv = gthree_rect_area_light_get_instance_private (light);
  g_return_if_fail (height >= 0 && height <= G_MAXFLOAT);
  if (priv->height == height)
    return;
  priv->height = height;
  g_object_notify_by_pspec (G_OBJECT (light), obj_props[PROP_HEIGHT]);
}

static void
gthree_rect_area_light_set_property (GObject *object,
                                     guint prop_id,
                                     const GValue *value,
                                     GParamSpec *pspec)
{
  GthreeRectAreaLight *light = GTHREE_RECT_AREA_LIGHT (object);
  switch (prop_id)
    {
    case PROP_WIDTH:
      gthree_rect_area_light_set_width (light, g_value_get_float (value));
      break;
    case PROP_HEIGHT:
      gthree_rect_area_light_set_height (light, g_value_get_float (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_rect_area_light_get_property (GObject *object,
                                     guint prop_id,
                                     GValue *value,
                                     GParamSpec *pspec)
{
  GthreeRectAreaLight *light = GTHREE_RECT_AREA_LIGHT (object);
  switch (prop_id)
    {
    case PROP_WIDTH:
      g_value_set_float (value, gthree_rect_area_light_get_width (light));
      break;
    case PROP_HEIGHT:
      g_value_set_float (value, gthree_rect_area_light_get_height (light));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_rect_area_light_class_init (GthreeRectAreaLightClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  object_class->finalize = gthree_rect_area_light_finalize;
  object_class->set_property = gthree_rect_area_light_set_property;
  object_class->get_property = gthree_rect_area_light_get_property;
  GTHREE_LIGHT_CLASS (klass)->setup = gthree_rect_area_light_real_setup;

  obj_props[PROP_WIDTH] = g_param_spec_float ("width", "Width", "Rectangle width", 0, G_MAXFLOAT,
                                              10, G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_HEIGHT] =
      g_param_spec_float ("height", "Height", "Rectangle height", 0, G_MAXFLOAT, 10,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object_class, N_PROPS, obj_props);
}
