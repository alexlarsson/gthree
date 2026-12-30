#include <math.h>
#include <epoxy/gl.h>

#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"

/**
 * GthreePerspectiveCamera:
 *
 * A perspective projection makes distant objects appear smaller. Field of view measures the
 * vertical angle, while the aspect ratio sets the horizontal framing for a given viewport.
 */

typedef struct {
  float fov;
  float aspect;
  float projection_offset;
} GthreePerspectiveCameraPrivate;

enum {
  PROP_0,

  PROP_FOV,
  PROP_ASPECT,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreePerspectiveCamera, gthree_perspective_camera, GTHREE_TYPE_CAMERA)

static void
gthree_perspective_camera_update (GthreeCamera *camera)
{
  GthreePerspectiveCamera *perspective = GTHREE_PERSPECTIVE_CAMERA (camera);
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);
  graphene_matrix_t *m =
      gthree_camera_get_projection_matrix_for_write (GTHREE_CAMERA (perspective));

  float near = gthree_camera_get_near (camera);
  float far = gthree_camera_get_far (camera);
  if (far == INFINITY)
    {
      float scale = 1.f / tanf (priv->fov * (G_PI / 360.0));
      const float matrix[] = {
        scale / priv->aspect, 0, 0, 0,
        0, scale, 0, 0,
        0, 0, -1, -1,
        0, 0, -2 * near, 0,
      };
      graphene_matrix_init_from_float (m, matrix);
    }
  else
    graphene_matrix_init_perspective (m, priv->fov, priv->aspect, near, far);

  if (priv->projection_offset != 0)
    {
      float elements[16];
      graphene_matrix_to_float (m, elements);
      elements[8] = priv->projection_offset;
      graphene_matrix_init_from_float (m, elements);
    }
}

static void
gthree_perspective_camera_set_property (GObject *obj,
                                        guint prop_id,
                                        const GValue *value,
                                        GParamSpec *pspec)
{
  GthreePerspectiveCamera *camera = GTHREE_PERSPECTIVE_CAMERA (obj);

  switch (prop_id)
    {
    case PROP_FOV:
      gthree_perspective_camera_set_fov (camera, g_value_get_float (value));
      break;

    case PROP_ASPECT:
      gthree_perspective_camera_set_aspect (camera, g_value_get_float (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_perspective_camera_get_property (GObject *obj,
                                        guint prop_id,
                                        GValue *value,
                                        GParamSpec *pspec)
{
  GthreePerspectiveCamera *camera = GTHREE_PERSPECTIVE_CAMERA (obj);
  GthreePerspectiveCameraPrivate *priv = gthree_perspective_camera_get_instance_private (camera);

  switch (prop_id)
    {
    case PROP_FOV:
      g_value_set_float (value, priv->fov);
      break;

    case PROP_ASPECT:
      g_value_set_float (value, priv->aspect);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_perspective_camera_class_init (GthreePerspectiveCameraClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_perspective_camera_set_property;
  gobject_class->get_property = gthree_perspective_camera_get_property;

  GTHREE_CAMERA_CLASS (klass)->update = gthree_perspective_camera_update;

  obj_props[PROP_FOV] =
      g_param_spec_float ("fov", "Field of View", "Field of View", -G_MAXFLOAT, G_MAXFLOAT, 50,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_ASPECT] =
      g_param_spec_float ("aspect", "Aspect", "Aspect", -G_MAXFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_perspective_camera_init (GthreePerspectiveCamera *perspective)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);

  priv->fov = 50;
  priv->aspect = 1;
}

/**
 * gthree_perspective_camera_new:
 * @fov: the vertical field of view in degrees
 * @aspect: the viewport width divided by its height
 * @near: a positive near clipping distance
 * @far: a far clipping distance greater than @near, or `INFINITY`
 *
 * Creates a camera with perspective projection.
 *
 * Returns: (transfer full): a new #GthreePerspectiveCamera
 */
GthreePerspectiveCamera *
gthree_perspective_camera_new (float fov, float aspect, float near, float far)
{
  return g_object_new (gthree_perspective_camera_get_type (), "fov", fov, "aspect", aspect, "near",
                       near, "far", far, NULL);
}

/**
 * gthree_perspective_camera_set_fov:
 * @perspective: a perspective camera
 * @aspect: the vertical field of view in degrees
 *
 * Updates the field of view and immediately recalculates the projection. Larger fields of
 * view show more of the scene.
 */
void
gthree_perspective_camera_set_fov (GthreePerspectiveCamera *perspective, float fov)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);

  priv->fov = fov;

  gthree_camera_update (GTHREE_CAMERA (perspective));

  g_object_notify_by_pspec (G_OBJECT (perspective), obj_props[PROP_FOV]);
}

/**
 * gthree_perspective_camera_get_fov:
 * @perspective: a perspective camera
 *
 * Returns: the vertical field of view in degrees
 */
float
gthree_perspective_camera_get_fov (GthreePerspectiveCamera *perspective)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);

  return priv->fov;
}

/**
 * gthree_perspective_camera_set_aspect:
 * @perspective: a perspective camera
 * @aspect: the viewport width divided by its height
 *
 * Updates the aspect ratio and immediately recalculates the projection. Call this after
 * resizing the viewport.
 */
void
gthree_perspective_camera_set_aspect (GthreePerspectiveCamera *perspective, float aspect)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);

  priv->aspect = aspect;

  gthree_camera_update (GTHREE_CAMERA (perspective));

  g_object_notify_by_pspec (G_OBJECT (perspective), obj_props[PROP_ASPECT]);
}

/**
 * gthree_perspective_camera_get_aspect:
 * @perspective: a perspective camera
 *
 * Returns: the width-to-height aspect ratio
 */
float
gthree_perspective_camera_get_aspect (GthreePerspectiveCamera *perspective)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);

  return priv->aspect;
}

void
gthree_perspective_camera_set_projection_offset (GthreePerspectiveCamera *perspective, float offset)
{
  GthreePerspectiveCameraPrivate *priv =
      gthree_perspective_camera_get_instance_private (perspective);
  priv->projection_offset = offset;
  gthree_camera_update (GTHREE_CAMERA (perspective));
}
