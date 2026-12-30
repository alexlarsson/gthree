#include <math.h>

#include "gthreestereocamera.h"
#include "gthreeobjectprivate.h"
#include "gthreeprivate.h"

struct _GthreeStereoCamera {
  GObject parent;
  GthreePerspectiveCamera *left;
  GthreePerspectiveCamera *right;
  float aspect;
  float eye_separation;
  float focus;
};

G_DEFINE_TYPE (GthreeStereoCamera, gthree_stereo_camera, G_TYPE_OBJECT)

static void
gthree_stereo_camera_dispose (GObject *object)
{
  GthreeStereoCamera *stereo = GTHREE_STEREO_CAMERA (object);

  g_clear_object (&stereo->left);
  g_clear_object (&stereo->right);
  G_OBJECT_CLASS (gthree_stereo_camera_parent_class)->dispose (object);
}

static void
gthree_stereo_camera_class_init (GthreeStereoCameraClass *klass)
{
  G_OBJECT_CLASS (klass)->dispose = gthree_stereo_camera_dispose;
}

static void
gthree_stereo_camera_init (GthreeStereoCamera *stereo)
{
  stereo->left = gthree_perspective_camera_new (50, 1, 0.1, 2000);
  stereo->right = gthree_perspective_camera_new (50, 1, 0.1, 2000);
  stereo->aspect = 1;
  stereo->eye_separation = 0.064;
  stereo->focus = 10;
  gthree_object_set_matrix_auto_update (GTHREE_OBJECT (stereo->left), FALSE);
  gthree_object_set_matrix_auto_update (GTHREE_OBJECT (stereo->right), FALSE);
}

/**
 * gthree_stereo_camera_new:
 *
 * Returns: (transfer full): a stereo camera rig
 */
GthreeStereoCamera *
gthree_stereo_camera_new (void)
{
  return g_object_new (GTHREE_TYPE_STEREO_CAMERA, NULL);
}

/**
 * gthree_stereo_camera_get_left:
 * @stereo: a stereo camera rig
 *
 * Returns: (transfer none): the left eye camera
 */
GthreePerspectiveCamera *
gthree_stereo_camera_get_left (GthreeStereoCamera *stereo)
{
  g_return_val_if_fail (GTHREE_IS_STEREO_CAMERA (stereo), NULL);
  return stereo->left;
}

/**
 * gthree_stereo_camera_get_right:
 * @stereo: a stereo camera rig
 *
 * Returns: (transfer none): the right eye camera
 */
GthreePerspectiveCamera *
gthree_stereo_camera_get_right (GthreeStereoCamera *stereo)
{
  g_return_val_if_fail (GTHREE_IS_STEREO_CAMERA (stereo), NULL);
  return stereo->right;
}

float
gthree_stereo_camera_get_aspect (GthreeStereoCamera *stereo)
{
  g_return_val_if_fail (GTHREE_IS_STEREO_CAMERA (stereo), 0);
  return stereo->aspect;
}

/**
 * gthree_stereo_camera_set_aspect:
 * @stereo: a stereo camera rig
 * @aspect: multiplier for the aspect ratio of the source camera
 *
 * For example, use 0.5 for side-by-side views covering half the source viewport.
 * The new value takes effect on the next gthree_stereo_camera_update().
 */
void
gthree_stereo_camera_set_aspect (GthreeStereoCamera *stereo, float aspect)
{
  g_return_if_fail (GTHREE_IS_STEREO_CAMERA (stereo));
  g_return_if_fail (isfinite (aspect) && aspect > 0);
  stereo->aspect = aspect;
}

float
gthree_stereo_camera_get_eye_separation (GthreeStereoCamera *stereo)
{
  g_return_val_if_fail (GTHREE_IS_STEREO_CAMERA (stereo), 0);
  return stereo->eye_separation;
}

void
gthree_stereo_camera_set_eye_separation (GthreeStereoCamera *stereo, float separation)
{
  g_return_if_fail (GTHREE_IS_STEREO_CAMERA (stereo));
  g_return_if_fail (isfinite (separation) && separation >= 0);
  stereo->eye_separation = separation;
}

float
gthree_stereo_camera_get_focus (GthreeStereoCamera *stereo)
{
  g_return_val_if_fail (GTHREE_IS_STEREO_CAMERA (stereo), 0);
  return stereo->focus;
}

/**
 * gthree_stereo_camera_set_focus:
 * @stereo: a stereo camera rig
 * @focus: distance from the camera to the zero-parallax plane
 *
 * The new distance takes effect on the next gthree_stereo_camera_update().
 */
void
gthree_stereo_camera_set_focus (GthreeStereoCamera *stereo, float focus)
{
  g_return_if_fail (GTHREE_IS_STEREO_CAMERA (stereo));
  g_return_if_fail (isfinite (focus) && focus > 0);
  stereo->focus = focus;
}

static void
update_eye (GthreePerspectiveCamera *eye,
            GthreePerspectiveCamera *source,
            const graphene_matrix_t *world,
            float aspect,
            float translation,
            float projection_offset)
{
  GthreeCamera *camera = GTHREE_CAMERA (eye);
  GthreeObject *object = GTHREE_OBJECT (eye);
  graphene_point3d_t offset = GRAPHENE_POINT3D_INIT (translation, 0, 0);
  graphene_matrix_t matrix;

  gthree_perspective_camera_set_fov (eye, gthree_perspective_camera_get_fov (source));
  gthree_perspective_camera_set_aspect (eye, aspect);
  gthree_camera_set_near (camera, gthree_camera_get_near (GTHREE_CAMERA (source)));
  gthree_camera_set_far (camera, gthree_camera_get_far (GTHREE_CAMERA (source)));
  gthree_camera_set_zoom (camera, gthree_camera_get_zoom (GTHREE_CAMERA (source)));
  gthree_perspective_camera_set_projection_offset (eye, projection_offset);

  graphene_matrix_init_translate (&matrix, &offset);
  graphene_matrix_multiply (&matrix, world, &matrix);
  gthree_object_set_matrix (object, &matrix);
  gthree_object_set_world_matrix (object, &matrix);
  gthree_camera_update_matrix (camera);
}

/**
 * gthree_stereo_camera_update:
 * @stereo: a stereo camera rig
 * @camera: the perspective camera at the center of the rig
 *
 * Derives both eye transforms and asymmetric projections from @camera.
 * Render with the two eye cameras, for example with #GthreeArrayCamera.
 */
void
gthree_stereo_camera_update (GthreeStereoCamera *stereo, GthreePerspectiveCamera *camera)
{
  g_return_if_fail (GTHREE_IS_STEREO_CAMERA (stereo));
  g_return_if_fail (GTHREE_IS_PERSPECTIVE_CAMERA (camera));
  g_return_if_fail (camera != stereo->left && camera != stereo->right);

  graphene_matrix_t world;
  gthree_object_get_updated_world_matrix (GTHREE_OBJECT (camera), &world);
  float half_eye = stereo->eye_separation * 0.5f;
  float aspect = stereo->aspect * gthree_perspective_camera_get_aspect (camera);
  float tan_half_fov = tanf (gthree_perspective_camera_get_fov (camera) * (G_PI / 360.0));
  float offset = half_eye / (stereo->focus * aspect * tan_half_fov);
  update_eye (stereo->left, camera, &world, aspect, -half_eye, offset);
  update_eye (stereo->right, camera, &world, aspect, half_eye, -offset);
}
