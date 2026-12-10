#include <math.h>

#include "gthreecamera.h"

/**
 * GthreeCamera:
 *
 * Cameras use their world transform to determine the viewpoint and look along their local
 * negative Z axis. A projection maps camera-space coordinates into clip space. Use
 * #GthreePerspectiveCamera for distance-dependent perspective or #GthreeOrthographicCamera
 * for parallel projection.
 */

typedef struct {
  graphene_matrix_t projection_matrix;
  graphene_matrix_t projection_matrix_inverse;
  graphene_matrix_t world_matrix_inverse;

  float zoom;
  float near;
  float far;

} GthreeCameraPrivate;

enum {
  PROP_0,

  PROP_NEAR,
  PROP_FAR,
  PROP_ZOOM,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};

G_DEFINE_TYPE_WITH_PRIVATE (GthreeCamera, gthree_camera, GTHREE_TYPE_OBJECT)

static void
gthree_camera_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeCamera *camera = GTHREE_CAMERA (obj);

  switch (prop_id)
    {
    case PROP_ZOOM:
      gthree_camera_set_zoom (camera, g_value_get_float (value));
      break;
    case PROP_NEAR:
      gthree_camera_set_near (camera, g_value_get_float (value));
      break;

    case PROP_FAR:
      gthree_camera_set_far (camera, g_value_get_float (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_camera_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeCamera *camera = GTHREE_CAMERA (obj);
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  switch (prop_id)
    {
    case PROP_ZOOM:
      g_value_set_float (value, priv->zoom);
      break;
    case PROP_NEAR:
      g_value_set_float (value, priv->near);
      break;

    case PROP_FAR:
      g_value_set_float (value, priv->far);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_camera_class_init (GthreeCameraClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);

  gobject_class->set_property = gthree_camera_set_property;
  gobject_class->get_property = gthree_camera_get_property;

  obj_props[PROP_ZOOM] =
      g_param_spec_float ("zoom", "Zoom", "Camera magnification", G_MINFLOAT, G_MAXFLOAT, 1,
                          G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_NEAR] = g_param_spec_float ("near", "Near", "Near", -G_MAXFLOAT, G_MAXFLOAT, 30.f,
                                             G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);
  obj_props[PROP_FAR] = g_param_spec_float ("far", "Far", "Far", -G_MAXFLOAT, INFINITY, 2000.f,
                                            G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);
}

static void
gthree_camera_init (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  priv->zoom = 1;
  priv->near = 30;
  priv->far = 2000;

  graphene_matrix_init_identity (&priv->projection_matrix);
}

/**
 * gthree_camera_update_matrix:
 * @camera: a #GthreeCamera
 *
 * Recomputes the view matrix from the current world matrix. Update the camera's scene
 * hierarchy first if its transform has changed.
 */
void
gthree_camera_update_matrix (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  graphene_matrix_inverse (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)),
                           &priv->world_matrix_inverse);
}

/**
 * gthree_camera_unproject:
 * @camera: a #GthreeCamera
 * @screen_point: a point in normalized device coordinates
 * @res: (out caller-allocates): storage for the world-space result
 *
 * Uses the inverse projection and the current camera world matrix to map @screen_point into
 * world coordinates. Supply normalized coordinates, generally from -1 to 1 on each axis.
 *
 * Returns: (transfer none): @res
 */
graphene_vec3_t *
gthree_camera_unproject (GthreeCamera *camera,
                         const graphene_vec3_t *screen_point,
                         graphene_vec3_t *res)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);
  graphene_vec4_t v4;

  graphene_vec4_init_from_vec3 (&v4, screen_point, 1.0);

  graphene_matrix_transform_vec4 (&priv->projection_matrix_inverse, &v4, &v4);
  graphene_matrix_transform_vec4 (gthree_object_get_world_matrix (GTHREE_OBJECT (camera)), &v4,
                                  &v4);

  graphene_vec4_scale (&v4, 1.0f / graphene_vec4_get_w (&v4), &v4);

  graphene_vec4_get_xyz (&v4, res);
  return res;
}

/**
 * gthree_camera_get_proj_screen_matrix:
 * @camera: a #GthreeCamera
 * @res: (out caller-allocates): storage for the result
 *
 * Combines the current view and projection matrices to map world coordinates into clip
 * space.
 */
void
gthree_camera_get_proj_screen_matrix (GthreeCamera *camera, graphene_matrix_t *res)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  graphene_matrix_multiply (&priv->world_matrix_inverse, &priv->projection_matrix, res);
}

/**
 * gthree_camera_get_projection_matrix:
 * @camera: a #GthreeCamera
 *
 * Gets the matrix that maps camera-space coordinates into clip space. The standard camera
 * setters refresh it automatically.
 *
 * Returns: (type Graphene.Matrix) (transfer none): the camera's projection matrix
 */
const graphene_matrix_t *
gthree_camera_get_projection_matrix (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  return &priv->projection_matrix;
}

graphene_matrix_t *
gthree_camera_get_projection_matrix_for_write (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  return &priv->projection_matrix;
}

/**
 * gthree_camera_get_world_inverse_matrix:
 * @camera: a #GthreeCamera
 *
 * Gets the cached view matrix, which maps world coordinates into camera coordinates.
 * Rendering updates it after updating the camera's world transform.
 *
 * Returns: (transfer none): the inverse of the camera's world matrix
 */
const graphene_matrix_t *
gthree_camera_get_world_inverse_matrix (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  return &priv->world_matrix_inverse;
}

float
gthree_camera_get_zoom (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);
  return priv->zoom;
}

/**
 * gthree_camera_set_zoom:
 * @camera: a #GthreeCamera
 * @zoom: a finite magnification greater than zero
 *
 * Changes the magnification and updates the projection. A value of 1 gives the original
 * framing. Increasing zoom makes the same objects appear larger without moving the camera.
 */
void
gthree_camera_set_zoom (GthreeCamera *camera, float zoom)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);
  g_return_if_fail (isfinite (zoom) && zoom > 0);
  if (priv->zoom == zoom)
    return;
  priv->zoom = zoom;
  gthree_camera_update (camera);
  g_object_notify_by_pspec (G_OBJECT (camera), obj_props[PROP_ZOOM]);
}

float
gthree_camera_get_near (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  return priv->near;
}

/**
 * gthree_camera_set_near:
 * @camera: a #GthreeCamera
 * @near: the near clipping plane distance in scene units
 *
 * Sets the near clipping plane and updates the projection. For a perspective camera, @near
 * must be positive and smaller than the far distance. An orthographic camera can use zero.
 */
void
gthree_camera_set_near (GthreeCamera *camera, float near)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  priv->near = near;

  gthree_camera_update (camera);
}

float
gthree_camera_get_far (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  return priv->far;
}

/**
 * gthree_camera_set_far:
 * @camera: a #GthreeCamera
 * @far: the far clipping plane distance in scene units
 *
 * Sets the far clipping plane and updates the projection. Use a value greater than the near
 * distance. A #GthreePerspectiveCamera also accepts `INFINITY` to omit the far clipping
 * plane.
 */
void
gthree_camera_set_far (GthreeCamera *camera, float far)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);

  priv->far = far;

  gthree_camera_update (camera);
}

/**
 * gthree_camera_update:
 * @camera: a #GthreeCamera
 *
 * Rebuilds the camera's projection and its inverse from the current settings. The projection
 * setters call this automatically.
 */
void
gthree_camera_update (GthreeCamera *camera)
{
  GthreeCameraPrivate *priv = gthree_camera_get_instance_private (camera);
  GthreeCameraClass *class = GTHREE_CAMERA_GET_CLASS (camera);

  if (class->update)
    class->update (camera);
  else
    graphene_matrix_init_identity (&priv->projection_matrix);
  if (priv->zoom != 1)
    graphene_matrix_scale (&priv->projection_matrix, priv->zoom, priv->zoom, 1);

  graphene_matrix_inverse (&priv->projection_matrix, &priv->projection_matrix_inverse);
}

/**
 * gthree_camera_unproject_point3d:
 * @camera: a #GthreeCamera
 * @screen_point: (type Graphene.Point3D): a point in normalized device coordinates
 * @res: (out caller-allocates) (type Graphene.Point3D): storage for the world-space result
 *
 * Like gthree_camera_unproject(), with a Graphene point as input and output.
 *
 * Returns: (type Graphene.Point3D) (transfer none): @res
 */
graphene_point3d_t *
gthree_camera_unproject_point3d (GthreeCamera *camera,
                                 const graphene_point3d_t *screen_point,
                                 graphene_point3d_t *res)
{
  graphene_vec3_t v3;

  graphene_point3d_to_vec3 (screen_point, &v3);
  gthree_camera_unproject (camera, &v3, &v3);
  return graphene_point3d_init_from_vec3 (res, &v3);
}
