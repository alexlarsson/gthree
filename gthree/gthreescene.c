#include <math.h>
#include <graphene-gobject.h>
#include <epoxy/gl.h>

#include "gthreescene.h"
#include "gthreelight.h"

#include "gthreeobjectprivate.h"

/**
 * GthreeScene:
 *
 * Scene graph root for rendering. Set a background for the image seen behind objects, and an
 * environment to provide image-based lighting. These can use different textures.
 */

typedef struct {
  graphene_vec3_t bg_color;
  gboolean bg_color_is_set;
  float bg_alpha;
  GthreeTexture *bg_texture;
  GthreeTexture *environment;
  float environment_intensity;
  graphene_euler_t background_rotation;
  graphene_euler_t environment_rotation;
  GthreeMaterial *override_material;
  GthreeFog *fog;
} GthreeScenePrivate;

enum {
  PROP_0,
  PROP_BACKGROUND_ROTATION,
  PROP_ENVIRONMENT_ROTATION,
  N_PROPS
};
static GParamSpec *obj_props[N_PROPS];

G_DEFINE_TYPE_WITH_PRIVATE (GthreeScene, gthree_scene, GTHREE_TYPE_OBJECT);

GthreeScene *
gthree_scene_new (void)
{
  GthreeScene *scene;

  scene = g_object_new (gthree_scene_get_type (), NULL);

  return scene;
}

static void
gthree_scene_init (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  priv->bg_alpha = -1;
  priv->environment_intensity = 1.0f;
  graphene_euler_init_with_order (&priv->background_rotation, 0, 0, 0, GRAPHENE_EULER_ORDER_RXYZ);
  graphene_euler_init_with_order (&priv->environment_rotation, 0, 0, 0, GRAPHENE_EULER_ORDER_RXYZ);
  gthree_object_set_matrix_auto_update (GTHREE_OBJECT (scene), FALSE);
}

static void
gthree_scene_finalize (GObject *obj)
{
  GthreeScene *scene = GTHREE_SCENE (obj);
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  g_clear_object (&priv->bg_texture);
  g_clear_object (&priv->environment);
  g_clear_object (&priv->fog);

  g_clear_object (&priv->override_material);

  G_OBJECT_CLASS (gthree_scene_parent_class)->finalize (obj);
}

const graphene_vec3_t *
gthree_scene_get_background_color (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  if (priv->bg_color_is_set)
    return &priv->bg_color;
  return NULL;
}

void
gthree_scene_set_background_color (GthreeScene *scene, const graphene_vec3_t *color)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  if (color != NULL)
    {
      priv->bg_color_is_set = TRUE;
      priv->bg_color = *color;
    }
  else
    priv->bg_color_is_set = FALSE;
}

/* negative alpha means unset */
float
gthree_scene_get_background_alpha (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->bg_alpha;
}

/* negative alpha means unset */
void
gthree_scene_set_background_alpha (GthreeScene *scene, float alpha)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  priv->bg_alpha = alpha;
}

/**
 * gthree_scene_get_background_texture:
 *
 * Returns: (transfer none):
 */
GthreeTexture *
gthree_scene_get_background_texture (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->bg_texture;
}

/**
 * gthree_scene_set_background_texture:
 * @scene: a scene
 * @texture: (nullable): a background texture, or `NULL` to clear it
 *
 * Sets the texture displayed behind the scene and retains a reference to it. Setting this
 * texture affects the background only. To use it for lighting as well, call
 * gthree_scene_set_environment().
 */
void
gthree_scene_set_background_texture (GthreeScene *scene, GthreeTexture *texture)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  g_set_object (&priv->bg_texture, texture);
}

/**
 * gthree_scene_get_environment:
 *
 * Returns: (transfer none) (nullable): The scene environment texture
 */
GthreeTexture *
gthree_scene_get_environment (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->environment;
}

/**
 * gthree_scene_set_environment:
 * @scene: a scene
 * @texture: (nullable): an environment texture, or `NULL` to clear it
 *
 * Sets the default environment for physically based materials in the scene. The scene
 * retains a reference to @texture. A material can override it with its own environment map.
 */
void
gthree_scene_set_environment (GthreeScene *scene, GthreeTexture *texture)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  if (texture)
    g_object_ref (texture);
  g_clear_object (&priv->environment);
  priv->environment = texture;
}

float
gthree_scene_get_environment_intensity (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->environment_intensity;
}

/**
 * gthree_scene_set_environment_intensity:
 * @scene: a scene
 * @intensity: the environment lighting multiplier
 *
 * Scales image-based lighting from the scene environment. Materials with their own
 * environment use their material-specific settings.
 */
void
gthree_scene_set_environment_intensity (GthreeScene *scene, float intensity)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  priv->environment_intensity = intensity;
}

/**
 * gthree_scene_get_override_material:
 *
 * Returns: (transfer none):
 */
GthreeMaterial *
gthree_scene_get_override_material (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->override_material;
}

void
gthree_scene_set_override_material (GthreeScene *scene, GthreeMaterial *material)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  if (material)
    g_object_ref (material);
  g_clear_object (&priv->override_material);
  priv->override_material = material;
}

/**
 * gthree_scene_get_fog:
 *
 * Returns: (transfer none):
 */
GthreeFog *
gthree_scene_get_fog (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  return priv->fog;
}

void
gthree_scene_set_fog (GthreeScene *scene, GthreeFog *fog)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);

  g_set_object (&priv->fog, fog);
}

static void
gthree_scene_set_property (GObject *object, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_BACKGROUND_ROTATION:
      gthree_scene_set_background_rotation (GTHREE_SCENE (object), g_value_get_boxed (value));
      break;
    case PROP_ENVIRONMENT_ROTATION:
      gthree_scene_set_environment_rotation (GTHREE_SCENE (object), g_value_get_boxed (value));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_scene_get_property (GObject *object, guint prop_id, GValue *value, GParamSpec *pspec)
{
  switch (prop_id)
    {
    case PROP_BACKGROUND_ROTATION:
      g_value_set_boxed (value, gthree_scene_get_background_rotation (GTHREE_SCENE (object)));
      break;
    case PROP_ENVIRONMENT_ROTATION:
      g_value_set_boxed (value, gthree_scene_get_environment_rotation (GTHREE_SCENE (object)));
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, prop_id, pspec);
    }
}

static void
gthree_scene_class_init (GthreeSceneClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  object_class->finalize = gthree_scene_finalize;
  object_class->set_property = gthree_scene_set_property;
  object_class->get_property = gthree_scene_get_property;
  obj_props[PROP_BACKGROUND_ROTATION] = g_param_spec_boxed (
      "background-rotation", "Background rotation", "Cubemap background rotation",
      GRAPHENE_TYPE_EULER, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ENVIRONMENT_ROTATION] = g_param_spec_boxed (
      "environment-rotation", "Environment rotation", "Scene environment rotation",
      GRAPHENE_TYPE_EULER, G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  g_object_class_install_properties (object_class, N_PROPS, obj_props);
}

/**
 * gthree_scene_get_background_rotation:
 * @scene: a scene
 *
 * Returns: (transfer none): the cubemap background rotation; do not modify it directly
 */
const graphene_euler_t *
gthree_scene_get_background_rotation (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  return &priv->background_rotation;
}

/**
 * gthree_scene_set_background_rotation:
 * @scene: a scene
 * @rotation: rotation with angles in degrees and the specified Euler order
 *
 * Flat 2D backgrounds and background colors are unaffected.
 * This changes sampling directions without regenerating the environment map.
 */
void
gthree_scene_set_background_rotation (GthreeScene *scene, const graphene_euler_t *rotation)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  g_return_if_fail (rotation != NULL);
  if (graphene_euler_equal (&priv->background_rotation, rotation))
    return;
  priv->background_rotation = *rotation;
  g_object_notify_by_pspec (G_OBJECT (scene), obj_props[PROP_BACKGROUND_ROTATION]);
}

/**
 * gthree_scene_set_background_rotation_xyz:
 * @scene: a scene
 * @x: X angle in degrees
 * @y: Y angle in degrees
 * @z: Z angle in degrees
 *
 * Uses intrinsic XYZ order, matching the default Euler order in three.js.
 */
void
gthree_scene_set_background_rotation_xyz (GthreeScene *scene, float x, float y, float z)
{
  graphene_euler_t rotation;
  graphene_euler_init_with_order (&rotation, x, y, z, GRAPHENE_EULER_ORDER_RXYZ);
  gthree_scene_set_background_rotation (scene, &rotation);
}

/**
 * gthree_scene_get_environment_rotation:
 * @scene: a scene
 *
 * Returns: (transfer none): the scene environment rotation; do not modify it directly
 */
const graphene_euler_t *
gthree_scene_get_environment_rotation (GthreeScene *scene)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  return &priv->environment_rotation;
}

/**
 * gthree_scene_set_environment_rotation:
 * @scene: a scene
 * @rotation: rotation with angles in degrees and the specified Euler order
 *
 * Only materials using the scene environment inherit this rotation. Explicit
 * material envmaps use their own rotation.
 * This changes sampling directions without regenerating the environment map.
 */
void
gthree_scene_set_environment_rotation (GthreeScene *scene, const graphene_euler_t *rotation)
{
  GthreeScenePrivate *priv = gthree_scene_get_instance_private (scene);
  g_return_if_fail (rotation != NULL);
  if (graphene_euler_equal (&priv->environment_rotation, rotation))
    return;
  priv->environment_rotation = *rotation;
  g_object_notify_by_pspec (G_OBJECT (scene), obj_props[PROP_ENVIRONMENT_ROTATION]);
}

/**
 * gthree_scene_set_environment_rotation_xyz:
 * @scene: a scene
 * @x: X angle in degrees
 * @y: Y angle in degrees
 * @z: Z angle in degrees
 *
 * Uses intrinsic XYZ order, matching the default Euler order in three.js.
 */
void
gthree_scene_set_environment_rotation_xyz (GthreeScene *scene, float x, float y, float z)
{
  graphene_euler_t rotation;
  graphene_euler_init_with_order (&rotation, x, y, z, GRAPHENE_EULER_ORDER_RXYZ);
  gthree_scene_set_environment_rotation (scene, &rotation);
}
