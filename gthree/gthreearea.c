#include <math.h>

#include "gthreearea.h"
#include "gthreerenderer.h"
#include "gthreemarshalers.h"
#include "gthreeprivate.h"
#include "gthreegtkresourcegroupprivate.h"
#include "gthreecapabilitiesprivate.h"

typedef struct {
  GthreeRenderer *renderer;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreeResourceGroup *resource_group;
  GError *render_error;
} GthreeAreaPrivate;

enum {
  PROP_0,

  PROP_SCENE,
  PROP_CAMERA,
  PROP_RENDERER,
  PROP_RESOURCE_GROUP,

  N_PROPS
};

static GParamSpec *obj_props[N_PROPS] = {
  NULL,
};
static guint render_error_signal;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeArea, gthree_area, GTK_TYPE_GL_AREA)

static gboolean gthree_area_render (GtkGLArea *area, GdkGLContext *context);
static void gthree_area_realize (GtkWidget *widget);
static void gthree_area_unrealize (GtkWidget *widget);

static void
gthree_area_dispose (GObject *obj)
{
  GthreeArea *area = GTHREE_AREA (obj);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  g_clear_object (&priv->scene);
  g_clear_object (&priv->camera);
  g_clear_object (&priv->resource_group);
  g_clear_error (&priv->render_error);

  G_OBJECT_CLASS (gthree_area_parent_class)->dispose (obj);
}

static void
gthree_area_set_property (GObject *obj, guint prop_id, const GValue *value, GParamSpec *pspec)
{
  GthreeArea *area = GTHREE_AREA (obj);

  switch (prop_id)
    {
    case PROP_SCENE:
      gthree_area_set_scene (area, g_value_get_object (value));
      break;

    case PROP_CAMERA:
      gthree_area_set_camera (area, g_value_get_object (value));
      break;

    case PROP_RESOURCE_GROUP:
      gthree_area_set_resource_group (area, g_value_get_object (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

static void
gthree_area_get_property (GObject *obj, guint prop_id, GValue *value, GParamSpec *pspec)
{
  GthreeArea *area = GTHREE_AREA (obj);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  switch (prop_id)
    {
    case PROP_SCENE:
      g_value_set_object (value, priv->scene);
      break;

    case PROP_CAMERA:
      g_value_set_object (value, priv->camera);
      break;

    case PROP_RENDERER:
      g_value_set_object (value, priv->renderer);
      break;

    case PROP_RESOURCE_GROUP:
      g_value_set_object (value, gthree_area_get_resource_group (area));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (obj, prop_id, pspec);
    }
}

/* new window size or realize */
static void
gthree_area_real_resize (GtkGLArea *gl_area, int width, int height)
{
  GthreeArea *area = GTHREE_AREA (gl_area);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);
  int scale;

  if (priv->renderer == NULL)
    return;

  GTK_GL_AREA_CLASS (gthree_area_parent_class)->resize (gl_area, width, height);

  scale = gtk_widget_get_scale_factor (GTK_WIDGET (gl_area));
  gthree_renderer_set_size (priv->renderer, width / scale, height / scale);
  gthree_renderer_set_pixel_ratio (priv->renderer, scale);
  gthree_renderer_update_window_framebuffer (priv->renderer);
}

static gboolean
render_error_default (GthreeArea *area, GError *error)
{
  g_warning ("Rendering failed: %s", error->message);
  return FALSE;
}

static void
gthree_area_class_init (GthreeAreaClass *klass)
{
  GObjectClass *gobject_class = G_OBJECT_CLASS (klass);
  GtkGLAreaClass *glarea_class = GTK_GL_AREA_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  gobject_class->set_property = gthree_area_set_property;
  gobject_class->get_property = gthree_area_get_property;
  gobject_class->dispose = gthree_area_dispose;

  widget_class->realize = gthree_area_realize;
  widget_class->unrealize = gthree_area_unrealize;

  glarea_class->resize = gthree_area_real_resize;
  glarea_class->render = gthree_area_render;

  obj_props[PROP_SCENE] =
      g_param_spec_object ("scene", "Scene", "Scene", GTHREE_TYPE_SCENE,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_CAMERA] =
      g_param_spec_object ("camera", "Camera", "Camera", GTHREE_TYPE_CAMERA,
                           G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_RENDERER] =
      g_param_spec_object ("renderer", "Renderer", "Renderer", GTHREE_TYPE_RENDERER,
                           G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);

  obj_props[PROP_RESOURCE_GROUP] = g_param_spec_object (
      "resource-group", "Resource group", "Shared resources for compatible GL contexts",
      GTHREE_TYPE_RESOURCE_GROUP,
      G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (gobject_class, N_PROPS, obj_props);

  /**
   * GthreeArea::render-error:
   * @area: the area
   * @error: the rendering failure
   *
   * Emitted when the rendering diagnostic changes. Returning %TRUE handles the
   * error; otherwise the default handler logs a warning. Context creation
   * errors are reported by gtk_gl_area_get_error() instead.
   *
   * Returns: whether the error was handled
   */
  render_error_signal = g_signal_new_class_handler (
      "render-error", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
      G_CALLBACK (render_error_default), g_signal_accumulator_true_handled, NULL, NULL,
      G_TYPE_BOOLEAN, 1, G_TYPE_ERROR);
}

static void
gthree_area_init (GthreeArea *area)
{
#if GTK_CHECK_VERSION(4, 0, 0)
  gtk_gl_area_set_required_version (GTK_GL_AREA (area), 3, 0);
#endif
}

static gboolean
gthree_area_render (GtkGLArea *gl_area, GdkGLContext *context)
{
  GthreeArea *area = GTHREE_AREA (gl_area);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  if (priv->renderer && priv->scene && priv->camera)
    {
      g_autoptr(GError) error = NULL;
      if (gthree_renderer_render (priv->renderer, priv->scene, priv->camera, &error))
        g_clear_error (&priv->render_error);
      else if (priv->render_error == NULL || priv->render_error->domain != error->domain ||
               priv->render_error->code != error->code ||
               g_strcmp0 (priv->render_error->message, error->message) != 0)
        {
          gboolean handled;
          g_clear_error (&priv->render_error);
          priv->render_error = g_steal_pointer (&error);
          g_signal_emit (area, render_error_signal, 0, priv->render_error, &handled);
        }
    }

  return TRUE;
}

/**
 * gthree_area_get_render_error:
 * @area: an area
 *
 * Returns: (transfer none) (nullable): the last rendering failure, valid until
 *   the next render or unrealize; cleared by a successful render
 */
GError *
gthree_area_get_render_error (GthreeArea *area)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);
  return priv->render_error;
}

static void
gthree_area_realize (GtkWidget *widget)
{
  GtkGLArea *glarea = GTK_GL_AREA (widget);
  GthreeArea *area = GTHREE_AREA (widget);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

#if !GTK_CHECK_VERSION(4, 0, 0)
  int major, minor;
  gtk_gl_area_get_required_version (glarea, &major, &minor);
  if (major == 0 && minor == 0)
    gtk_gl_area_set_required_version (glarea, 3, gtk_gl_area_get_use_es (glarea) ? 0 : 3);
#endif

  GTK_WIDGET_CLASS (gthree_area_parent_class)->realize (widget);

  if (gtk_gl_area_get_error (glarea) != NULL)
    return;

  /* GTK attaches buffers after allocation; attaching at zero size fails on GLES. */
  gtk_gl_area_make_current (glarea);

  if (gtk_gl_area_get_error (glarea) != NULL)
    return;

  if (!gthree_capabilities_check_context ())
    {
      GError *error =
          g_error_new_literal (GDK_GL_ERROR, GDK_GL_ERROR_NOT_AVAILABLE, GTHREE_GL_REQUIREMENTS);
      gtk_gl_area_set_error (glarea, error);
      g_error_free (error);
      return;
    }

  GError *error = NULL;
  GthreeResourceGroup *cache = gthree_gtk_resource_group_for_context (
      gtk_gl_area_get_context (glarea), priv->resource_group, &error);
  if (cache == NULL)
    {
      gtk_gl_area_set_error (glarea, error);
      g_error_free (error);
      return;
    }
  priv->renderer = gthree_renderer_new_with_resource_group (cache, &error);
  if (priv->renderer == NULL)
    {
      gtk_gl_area_set_error (glarea, error);
      g_error_free (error);
      return;
    }
  g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_RENDERER]);
  if (priv->resource_group == NULL)
    g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_RESOURCE_GROUP]);
}

static void
gthree_area_unrealize (GtkWidget *widget)
{
  GtkGLArea *glarea = GTK_GL_AREA (widget);
  GthreeArea *area = GTHREE_AREA (widget);
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  g_clear_error (&priv->render_error);

  if (priv->renderer)
    {
      gtk_gl_area_make_current (glarea);
      gthree_renderer_unrealize (priv->renderer);
      g_clear_object (&priv->renderer);
      g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_RENDERER]);
      if (priv->resource_group == NULL)
        g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_RESOURCE_GROUP]);
    }

  GTK_WIDGET_CLASS (gthree_area_parent_class)->unrealize (widget);
}

/**
 * gthree_area_new:
 * @scene: (nullable): scene to render
 * @camera: (nullable): camera used to render the scene
 *
 * Returns: (transfer none): a new area with a floating reference
 */
GtkWidget *
gthree_area_new (GthreeScene *scene, GthreeCamera *camera)
{
  return g_object_new (GTHREE_TYPE_AREA, "has-depth-buffer", TRUE, "scene", scene, "camera", camera,
                       NULL);
}

/**
 * gthree_area_get_renderer:
 * @area: a GthreeArea
 *
 * Returns: (nullable) (transfer none): the renderer while realized, or %NULL
 */
GthreeRenderer *
gthree_area_get_renderer (GthreeArea *area)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  return priv->renderer;
}

/**
 * gthree_area_set_resource_group:
 * @area: a GthreeArea
 * @group: (nullable): resources for the area's GL share group, or %NULL for automatic selection
 *
 * Selects a group while @area is unrealized. The area retains @group across
 * realization cycles. The renderer manages its own realization hold. Automatic
 * selection uses GTK's context sharing relationships. An explicit group already
 * in use by incompatible GTK contexts causes realization to fail.
 */
void
gthree_area_set_resource_group (GthreeArea *area, GthreeResourceGroup *group)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);
  g_return_if_fail (!gtk_widget_get_realized (GTK_WIDGET (area)));
  g_return_if_fail (group == NULL || GTHREE_IS_RESOURCE_GROUP (group));

  if (g_set_object (&priv->resource_group, group))
    g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_RESOURCE_GROUP]);
}

/**
 * gthree_area_get_resource_group:
 * @area: a GthreeArea
 *
 * Returns: (nullable) (transfer none): the explicit group, or the automatically
 *   selected group while realized, or %NULL before automatic selection
 */
GthreeResourceGroup *
gthree_area_get_resource_group (GthreeArea *area)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);
  if (priv->resource_group)
    return priv->resource_group;
  return priv->renderer ? gthree_renderer_get_resource_group (priv->renderer) : NULL;
}

/**
 * gthree_area_set_scene:
 * @area: a GthreeArea
 * @scene: (nullable): the scene, retained by the area
 */
void
gthree_area_set_scene (GthreeArea *area, GthreeScene *scene)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  if (g_set_object (&priv->scene, scene))
    g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_SCENE]);
}

/**
 * gthree_area_get_scene:
 *
 * Returns: (nullable) (transfer none): the area's scene
 */
GthreeScene *
gthree_area_get_scene (GthreeArea *area)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  return priv->scene;
}

/**
 * gthree_area_set_camera:
 * @area: a GthreeArea
 * @camera: (nullable): the camera, retained by the area
 */
void
gthree_area_set_camera (GthreeArea *area, GthreeCamera *camera)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  if (g_set_object (&priv->camera, camera))
    g_object_notify_by_pspec (G_OBJECT (area), obj_props[PROP_CAMERA]);
}

/**
 * gthree_area_get_camera:
 *
 * Returns: (nullable) (transfer none): the area's camera
 */
GthreeCamera *
gthree_area_get_camera (GthreeArea *area)
{
  GthreeAreaPrivate *priv = gthree_area_get_instance_private (area);

  return priv->camera;
}
