#include <math.h>
#include <epoxy/gl.h>

#include "gthreelightshadow.h"
#include "gthreecamera.h"
#include "gthreepointlight.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeCamera *camera;
  float bias;
  float normal_bias;
  float radius;
  float intensity;

  int map_width;
  int map_height;

  GthreeRenderTarget *map;

  graphene_matrix_t matrix;
} GthreeLightShadowPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLightShadow, gthree_light_shadow, G_TYPE_OBJECT);

void
gthree_light_setup_add_shadow (GthreeLight *light,
                               GthreeUniforms *light_uniforms,
                               GPtrArray *maps,
                               GArray *matrices,
                               GPtrArray *shadows)
{
  gboolean casts_shadow = gthree_object_get_cast_shadow (GTHREE_OBJECT (light));
  gthree_uniforms_setq_int (light_uniforms, GTHREE_QUARK (shadow), casts_shadow);
  if (!casts_shadow)
    return;

  GthreeLightShadow *shadow = gthree_light_get_shadow (light);
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);
  GthreeRenderTarget *map = priv->map;
  gboolean point = GTHREE_IS_POINT_LIGHT (light);
  float size[] = { priv->map_width, point ? priv->map_width : priv->map_height };
  if (point && map)
    {
      size[0] = gthree_render_target_get_width (map);
      size[1] = gthree_render_target_get_height (map);
    }

  GthreeUniformsDefinition fields[] = {
    { "shadowIntensity", GTHREE_UNIFORM_TYPE_FLOAT, &priv->intensity },
    { "shadowBias", GTHREE_UNIFORM_TYPE_FLOAT, &priv->bias },
    { "shadowNormalBias", GTHREE_UNIFORM_TYPE_FLOAT, &priv->normal_bias },
    { "shadowRadius", GTHREE_UNIFORM_TYPE_FLOAT, &priv->radius },
    { "shadowMapSize", GTHREE_UNIFORM_TYPE_VECTOR2, size },
  };
  GthreeUniforms *uniforms = gthree_uniforms_new_from_definitions (fields, G_N_ELEMENTS (fields));
  graphene_vec2_t map_size;
  gthree_uniforms_setq_vec2 (light_uniforms, GTHREE_QUARK (shadowMapSize),
                             graphene_vec2_init_from_float (&map_size, size));
  gthree_uniforms_setq_float (light_uniforms, GTHREE_QUARK (shadowBias), priv->bias);
  gthree_uniforms_setq_float (light_uniforms, GTHREE_QUARK (shadowRadius), priv->radius);
  if (point)
    {
      float near = gthree_camera_get_near (priv->camera);
      float far = gthree_camera_get_far (priv->camera);
      GthreeUniformsDefinition camera_fields[] = {
        { "shadowCameraNear", GTHREE_UNIFORM_TYPE_FLOAT, &near },
        { "shadowCameraFar", GTHREE_UNIFORM_TYPE_FLOAT, &far },
      };
      gthree_uniforms_add_definitions (uniforms, camera_fields, G_N_ELEMENTS (camera_fields));
      gthree_uniforms_setq_float (light_uniforms, GTHREE_QUARK (shadowCameraNear), near);
      gthree_uniforms_setq_float (light_uniforms, GTHREE_QUARK (shadowCameraFar), far);
    }

  GthreeTexture *texture = map ? gthree_render_target_get_depth_texture (map) : NULL;
  if (map && !texture)
    texture = gthree_render_target_get_texture (map);
  g_ptr_array_add (maps, texture);
  g_array_append_val (matrices, priv->matrix);
  g_ptr_array_add (shadows, uniforms);
}

static void
gthree_light_shadow_init (GthreeLightShadow *light_shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (light_shadow);

  priv->bias = 0;
  priv->normal_bias = 0;
  priv->radius = 1;
  priv->intensity = 1;

  priv->map_width = 512;
  priv->map_height = 512;

  graphene_matrix_init_identity (&priv->matrix);
}

static void
gthree_light_shadow_finalize (GObject *obj)
{
  GthreeLightShadow *light_shadow = GTHREE_LIGHT_SHADOW (obj);
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (light_shadow);

  g_clear_object (&priv->camera);
  g_clear_object (&priv->map);

  G_OBJECT_CLASS (gthree_light_shadow_parent_class)->finalize (obj);
}

static void
gthree_light_shadow_class_init (GthreeLightShadowClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_light_shadow_finalize;
}

GthreeLightShadow *
gthree_light_shadow_new (GthreeCamera *camera)
{
  GthreeLightShadow *light_shadow;
  GthreeLightShadowPrivate *priv;

  light_shadow = g_object_new (gthree_light_shadow_get_type (), NULL);

  priv = gthree_light_shadow_get_instance_private (light_shadow);
  priv->camera = g_object_ref (camera);

  return light_shadow;
}

/**
 * gthree_light_shadow_get_camera:
 *
 * Returns: (transfer none):
 */
GthreeCamera *
gthree_light_shadow_get_camera (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->camera;
}

void
gthree_light_shadow_set_camera (GthreeLightShadow *shadow, GthreeCamera *camera)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  g_set_object (&priv->camera, camera);
}

int
gthree_light_shadow_get_map_width (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->map_width;
}

int
gthree_light_shadow_get_map_height (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->map_height;
}

void
gthree_light_shadow_set_map_size (GthreeLightShadow *shadow, int width, int height)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  priv->map_width = width;
  priv->map_height = height;
}

GthreeRenderTarget *
gthree_light_shadow_get_map (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->map;
}

void
gthree_light_shadow_set_map (GthreeLightShadow *shadow, GthreeRenderTarget *map)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  g_set_object (&priv->map, map);
}

graphene_matrix_t *
gthree_light_shadow_get_matrix (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return &priv->matrix;
}

float
gthree_light_shadow_get_bias (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->bias;
}

void
gthree_light_shadow_set_bias (GthreeLightShadow *shadow, float bias)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  priv->bias = bias;
}

float
gthree_light_shadow_get_radius (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->radius;
}

void
gthree_light_shadow_set_radius (GthreeLightShadow *shadow, float radius)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  priv->radius = radius;
}

float
gthree_light_shadow_get_normal_bias (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->normal_bias;
}

void
gthree_light_shadow_set_normal_bias (GthreeLightShadow *shadow, float normal_bias)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  priv->normal_bias = normal_bias;
}

float
gthree_light_shadow_get_intensity (GthreeLightShadow *shadow)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  return priv->intensity;
}

void
gthree_light_shadow_set_intensity (GthreeLightShadow *shadow, float intensity)
{
  GthreeLightShadowPrivate *priv = gthree_light_shadow_get_instance_private (shadow);

  priv->intensity = intensity;
}
