#include "gthreecubecamera.h"
#include "gthreeperspectivecamera.h"
#include "gthreeprivate.h"

typedef struct {
  GthreePerspectiveCamera *cameras[6];
  GthreeRenderTarget *render_target;
  int active_mipmap_level;
} GthreeCubeCameraPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeCubeCamera, gthree_cube_camera, GTHREE_TYPE_OBJECT)

static void
gthree_cube_camera_init (GthreeCubeCamera *cube_camera)
{
}

static void
gthree_cube_camera_finalize (GObject *obj)
{
  GthreeCubeCamera *cube_camera = GTHREE_CUBE_CAMERA (obj);
  GthreeCubeCameraPrivate *priv = gthree_cube_camera_get_instance_private (cube_camera);

  g_clear_object (&priv->render_target);
  for (int face = 0; face < 6; face++)
    g_clear_object (&priv->cameras[face]);

  G_OBJECT_CLASS (gthree_cube_camera_parent_class)->finalize (obj);
}

static void
gthree_cube_camera_class_init (GthreeCubeCameraClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_cube_camera_finalize;
}

GthreeCubeCamera *
gthree_cube_camera_new (float near, float far, GthreeRenderTarget *render_target)
{
  GthreeCubeCamera *cube_camera;
  GthreeCubeCameraPrivate *priv;
  graphene_vec3_t up, look_at;
  int i;

  cube_camera = g_object_new (GTHREE_TYPE_CUBE_CAMERA, NULL);
  priv = gthree_cube_camera_get_instance_private (cube_camera);

  priv->render_target = g_object_ref (render_target);

  for (i = 0; i < 6; i++)
    {
      priv->cameras[i] = gthree_perspective_camera_new (-90.0f, 1.0f, near, far);
      gthree_object_add_child (GTHREE_OBJECT (cube_camera), GTHREE_OBJECT (priv->cameras[i]));
    }

  /* WebGL coordinate system cube map face orientations matching
     GL_TEXTURE_CUBE_MAP_POSITIVE_X + i ordering */

  /* PX: +X */
  graphene_vec3_init (&up, 0, 1, 0);
  graphene_vec3_init (&look_at, 1, 0, 0);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[0]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[0]), &look_at);

  /* NX: -X */
  graphene_vec3_init (&up, 0, 1, 0);
  graphene_vec3_init (&look_at, -1, 0, 0);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[1]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[1]), &look_at);

  /* PY: +Y */
  graphene_vec3_init (&up, 0, 0, -1);
  graphene_vec3_init (&look_at, 0, 1, 0);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[2]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[2]), &look_at);

  /* NY: -Y */
  graphene_vec3_init (&up, 0, 0, 1);
  graphene_vec3_init (&look_at, 0, -1, 0);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[3]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[3]), &look_at);

  /* PZ: +Z */
  graphene_vec3_init (&up, 0, 1, 0);
  graphene_vec3_init (&look_at, 0, 0, 1);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[4]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[4]), &look_at);

  /* NZ: -Z */
  graphene_vec3_init (&up, 0, 1, 0);
  graphene_vec3_init (&look_at, 0, 0, -1);
  gthree_object_set_up (GTHREE_OBJECT (priv->cameras[5]), &up);
  gthree_object_look_at (GTHREE_OBJECT (priv->cameras[5]), &look_at);

  return cube_camera;
}

/**
 * gthree_cube_camera_get_active_mipmap_level:
 * @cube_camera: a cube camera
 *
 * Returns: the mip level selected for capture
 */
int
gthree_cube_camera_get_active_mipmap_level (GthreeCubeCamera *cube_camera)
{
  GthreeCubeCameraPrivate *priv = gthree_cube_camera_get_instance_private (cube_camera);
  return priv->active_mipmap_level;
}

/**
 * gthree_cube_camera_set_active_mipmap_level:
 * @cube_camera: a cube camera
 * @level: allocated mip level to capture, initially zero
 *
 * Captures all six faces at this level. Nonzero levels do not trigger automatic
 * mipmap generation. The target's viewport must match the selected mip size.
 */
void
gthree_cube_camera_set_active_mipmap_level (GthreeCubeCamera *cube_camera, int level)
{
  GthreeCubeCameraPrivate *priv = gthree_cube_camera_get_instance_private (cube_camera);
  g_return_if_fail (level >= 0 && level <= 30);
  priv->active_mipmap_level = level;
}

gboolean
gthree_cube_camera_update_checked (GthreeCubeCamera *cube_camera,
                                   GthreeRenderer *renderer,
                                   GthreeScene *scene,
                                   GError **error)
{
  GthreeCubeCameraPrivate *priv = gthree_cube_camera_get_instance_private (cube_camera);
  GthreeTexture *texture = gthree_render_target_get_texture (priv->render_target);
  g_autoptr(GthreeRenderTarget) saved_target = NULL;
  int saved_face = gthree_renderer_get_active_cube_face (renderer);
  int saved_level = gthree_renderer_get_active_mipmap_level (renderer);
  int level = priv->active_mipmap_level;
  gboolean mipmaps_auto_update;
  gboolean success = TRUE;

  if (gthree_renderer_get_render_target (renderer))
    saved_target = g_object_ref (gthree_renderer_get_render_target (renderer));

  gthree_object_update_matrix_world (GTHREE_OBJECT (cube_camera), FALSE);

  mipmaps_auto_update = gthree_texture_get_mipmaps_auto_update (texture);

  gthree_texture_begin_pmrem_update (texture, renderer);

  /* Defer automatic mipmap updates until the last face. */
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);

  for (int face = 0; face < 6; face++)
    {
      if (face == 5)
        gthree_texture_set_mipmaps_auto_update (texture, mipmaps_auto_update);

      if (!gthree_renderer_set_render_target (renderer, priv->render_target, face, level, error) ||
          !gthree_renderer_render (renderer, scene, GTHREE_CAMERA (priv->cameras[face]), error))
        {
          success = FALSE;
          break;
        }
    }

  if (!gthree_renderer_set_render_target (renderer, saved_target, saved_face, saved_level,
                                          success ? error : NULL))
    success = FALSE;
  gthree_texture_set_mipmaps_auto_update (texture, mipmaps_auto_update);

  if (success)
    gthree_texture_set_needs_pmrem_update (texture, renderer);
  return success;
}

void
gthree_cube_camera_update (GthreeCubeCamera *cube_camera,
                           GthreeRenderer *renderer,
                           GthreeScene *scene)
{
  gthree_cube_camera_update_checked (cube_camera, renderer, scene, NULL);
}

/**
 * gthree_cube_camera_get_render_target:
 * @cube_camera: a cube camera
 *
 * Returns: (transfer none): The cube render target
 */
GthreeRenderTarget *
gthree_cube_camera_get_render_target (GthreeCubeCamera *cube_camera)
{
  GthreeCubeCameraPrivate *priv = gthree_cube_camera_get_instance_private (cube_camera);
  return priv->render_target;
}
