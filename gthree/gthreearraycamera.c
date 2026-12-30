#include <math.h>

#include "gthreearraycamera.h"

typedef struct {
  GthreePerspectiveCamera *camera;
  graphene_rect_t viewport;
} CameraView;

struct _GthreeArrayCamera {
  GthreePerspectiveCamera parent;
  GArray *views;
};

G_DEFINE_TYPE (GthreeArrayCamera, gthree_array_camera, GTHREE_TYPE_PERSPECTIVE_CAMERA)

static void
camera_view_clear (gpointer data)
{
  CameraView *view = data;
  g_object_unref (view->camera);
}

static void
gthree_array_camera_finalize (GObject *object)
{
  GthreeArrayCamera *array_camera = GTHREE_ARRAY_CAMERA (object);
  g_array_unref (array_camera->views);

  G_OBJECT_CLASS (gthree_array_camera_parent_class)->finalize (object);
}

static void
gthree_array_camera_class_init (GthreeArrayCameraClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_array_camera_finalize;
}

static void
gthree_array_camera_init (GthreeArrayCamera *array_camera)
{
  array_camera->views = g_array_new (FALSE, FALSE, sizeof (CameraView));
  g_array_set_clear_func (array_camera->views, camera_view_clear);
}

/**
 * gthree_array_camera_new:
 *
 * Creates a camera that renders a scene once per registered view.
 *
 * Returns: (transfer full): an empty array camera
 */
GthreeArrayCamera *
gthree_array_camera_new (void)
{
  return g_object_new (GTHREE_TYPE_ARRAY_CAMERA, "near", 0.1, NULL);
}

guint
gthree_array_camera_get_n_cameras (GthreeArrayCamera *array_camera)
{
  g_return_val_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera), 0);
  return array_camera->views->len;
}

/**
 * gthree_array_camera_get_camera:
 * @array_camera: an array camera
 * @index: index of the view
 *
 * Returns: (transfer none): the camera used for this view
 */
GthreePerspectiveCamera *
gthree_array_camera_get_camera (GthreeArrayCamera *array_camera, guint index)
{
  g_return_val_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera), NULL);
  g_return_val_if_fail (index < array_camera->views->len, NULL);
  return g_array_index (array_camera->views, CameraView, index).camera;
}

/**
 * gthree_array_camera_get_viewport:
 * @array_camera: an array camera
 * @index: index of the view
 *
 * Returns: (transfer none): viewport valid until the array is modified
 */
const graphene_rect_t *
gthree_array_camera_get_viewport (GthreeArrayCamera *array_camera, guint index)
{
  g_return_val_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera), NULL);
  g_return_val_if_fail (index < array_camera->views->len, NULL);
  return &g_array_index (array_camera->views, CameraView, index).viewport;
}

static gboolean
valid_viewport (const graphene_rect_t *viewport)
{
  return viewport && isfinite (viewport->origin.x) && isfinite (viewport->origin.y) &&
         isfinite (viewport->size.width) && isfinite (viewport->size.height) &&
         viewport->size.width > 0 && viewport->size.height > 0;
}

/**
 * gthree_array_camera_add_camera:
 * @array_camera: an array camera
 * @camera: the perspective camera for the new view
 * @viewport: the view rectangle with a bottom-left origin
 *
 * Adds a view at the end of the render order. The viewport uses logical pixels
 * in a window and physical pixels on a render target. The array holds a
 * reference to @camera. Set the camera's aspect to match the viewport.
 */
void
gthree_array_camera_add_camera (GthreeArrayCamera *array_camera,
                                GthreePerspectiveCamera *camera,
                                const graphene_rect_t *viewport)
{
  g_return_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera));
  g_return_if_fail (GTHREE_IS_PERSPECTIVE_CAMERA (camera) && !GTHREE_IS_ARRAY_CAMERA (camera));
  g_return_if_fail (valid_viewport (viewport));

  CameraView view = { g_object_ref (camera), *viewport };
  g_array_append_val (array_camera->views, view);
}

void
gthree_array_camera_set_viewport (GthreeArrayCamera *array_camera,
                                  guint index,
                                  const graphene_rect_t *viewport)
{
  g_return_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera));
  g_return_if_fail (index < array_camera->views->len);
  g_return_if_fail (valid_viewport (viewport));

  g_array_index (array_camera->views, CameraView, index).viewport = *viewport;
}

void
gthree_array_camera_remove_camera (GthreeArrayCamera *array_camera, guint index)
{
  g_return_if_fail (GTHREE_IS_ARRAY_CAMERA (array_camera));
  g_return_if_fail (index < array_camera->views->len);
  g_array_remove_index (array_camera->views, index);
}
