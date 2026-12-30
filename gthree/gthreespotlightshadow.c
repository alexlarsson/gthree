#include <math.h>

#include "gthreeperspectivecamera.h"
#include "gthreespotlight.h"
#include "gthreespotlightshadow.h"
#include "gthreeprivate.h"

typedef struct {
  float focus;
  float aspect;
} GthreeSpotLightShadowPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeSpotLightShadow,
                            gthree_spot_light_shadow,
                            GTHREE_TYPE_LIGHT_SHADOW)

GthreeSpotLightShadow *
gthree_spot_light_shadow_new (void)
{
  return g_object_new (gthree_spot_light_shadow_get_type (), NULL);
}

static void
gthree_spot_light_shadow_init (GthreeSpotLightShadow *spot)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (spot);
  g_autoptr(GthreePerspectiveCamera) camera = gthree_perspective_camera_new (50, 1, 0.5, 500);

  priv->focus = 1;
  priv->aspect = 1;
  gthree_light_shadow_set_camera (GTHREE_LIGHT_SHADOW (spot), GTHREE_CAMERA (camera));
}

static void
gthree_spot_light_shadow_class_init (GthreeSpotLightShadowClass *klass)
{
}

float
gthree_spot_light_shadow_get_focus (GthreeSpotLightShadow *shadow)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (shadow);

  return priv->focus;
}

/**
 * gthree_spot_light_shadow_set_focus:
 * @shadow: a spotlight shadow
 * @focus: the fraction of the spotlight cone covered by the shadow camera, from 0 to 1
 *
 * A smaller focus concentrates the map on the center of the light's cone.
 */
void
gthree_spot_light_shadow_set_focus (GthreeSpotLightShadow *shadow, float focus)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (shadow);
  g_return_if_fail (focus >= 0 && focus <= 1);

  priv->focus = focus;
}

float
gthree_spot_light_shadow_get_aspect (GthreeSpotLightShadow *shadow)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (shadow);

  return priv->aspect;
}

/**
 * gthree_spot_light_shadow_set_aspect:
 * @shadow: a spotlight shadow
 * @aspect: a positive multiplier for the shadow map's width-to-height ratio
 */
void
gthree_spot_light_shadow_set_aspect (GthreeSpotLightShadow *shadow, float aspect)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (shadow);
  g_return_if_fail (isfinite (aspect) && aspect > 0);

  priv->aspect = aspect;
}

void
gthree_spot_light_shadow_update (GthreeSpotLightShadow *shadow,
                                 GthreeSpotLight *light,
                                 int width,
                                 int height)
{
  GthreeSpotLightShadowPrivate *priv = gthree_spot_light_shadow_get_instance_private (shadow);
  GthreeCamera *camera = gthree_light_shadow_get_camera (GTHREE_LIGHT_SHADOW (shadow));
  GthreePerspectiveCamera *perspective = GTHREE_PERSPECTIVE_CAMERA (camera);
  float angle = gthree_spot_light_get_angle (light);
  float fov = CLAMP (360 / G_PI * angle * priv->focus, 0.01, 179.99);
  float aspect = (float) width / height * priv->aspect;
  float far = gthree_spot_light_get_distance (light);

  if (gthree_perspective_camera_get_fov (perspective) != fov)
    gthree_perspective_camera_set_fov (perspective, fov);
  if (gthree_perspective_camera_get_aspect (perspective) != aspect)
    gthree_perspective_camera_set_aspect (perspective, aspect);
  if (far > 0 && gthree_camera_get_far (camera) != far)
    gthree_camera_set_far (camera, far);
}
