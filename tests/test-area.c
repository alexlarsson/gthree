#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include <gthree/gthreearea.h>
#include "gthree/gthreeprivate.h"

static GtkWidget *
create_window (void)
{
#ifdef USE_GTK4
  return gtk_window_new ();
#else
  return gtk_window_new (GTK_WINDOW_TOPLEVEL);
#endif
}

static void
set_child (GtkWidget *window, GtkWidget *child)
{
#ifdef USE_GTK4
  gtk_window_set_child (GTK_WINDOW (window), child);
#else
  GtkWidget *old = gtk_bin_get_child (GTK_BIN (window));
  if (old)
    gtk_container_remove (GTK_CONTAINER (window), old);
  if (child)
    gtk_container_add (GTK_CONTAINER (window), child);
#endif
}

static void
present_window (GtkWidget *window)
{
#ifdef USE_GTK4
  gtk_window_present (GTK_WINDOW (window));
#else
  gtk_widget_show_all (window);
#endif
}

static void
destroy_window (GtkWidget *window)
{
#ifdef USE_GTK4
  gtk_window_destroy (GTK_WINDOW (window));
#else
  gtk_widget_destroy (window);
#endif
}

static gboolean
capture_renderer (GtkGLArea *area, GdkGLContext *context, gpointer data)
{
  GthreeRenderer **renderer = data;
  GthreeArea *gthree_area = GTHREE_AREA (area);
  GthreeRenderer *current = gthree_area_get_renderer (gthree_area);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  GLint window_fbo, restored_fbo, viewport[4];
  guint8 pixel[4];

  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &window_fbo);
  gthree_renderer_set_render_target (current, target, 0, 0);
  gthree_renderer_set_render_target (current, NULL, 0, 0);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &restored_fbo);
  g_assert_cmpint (restored_fbo, ==, window_fbo);
  gthree_renderer_render (current, gthree_area_get_scene (gthree_area),
                           gthree_area_get_camera (gthree_area));
  glGetIntegerv (GL_VIEWPORT, viewport);
  glReadPixels (viewport[2] / 2, viewport[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpint (pixel[0], ==, 255);

  if (*renderer == NULL)
    *renderer = g_object_ref (current);

  return TRUE;
}

static void
area_realization_cycles (void)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  g_autoptr(GthreeMaterial) material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  GthreeMesh *mesh = gthree_mesh_new (geometry, material);
  GthreeCamera *camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (scene, camera);
  GthreeRenderer *renderer = NULL;

  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_object_ref_sink (area);
  gtk_widget_set_size_request (area, 64, 64);
  g_signal_connect (area, "render", G_CALLBACK (capture_renderer), &renderer);

  for (int cycle = 0; cycle < 2; cycle++)
    {
      gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;

      set_child (window, area);
      present_window (window);
      while (renderer == NULL && gtk_gl_area_get_error (GTK_GL_AREA (area)) == NULL &&
             g_get_monotonic_time () < deadline)
        {
          g_main_context_iteration (NULL, FALSE);
          g_usleep (1000);
        }

      if (gtk_gl_area_get_error (GTK_GL_AREA (area)) != NULL)
        {
          g_test_skip (gtk_gl_area_get_error (GTK_GL_AREA (area))->message);
          break;
        }

      g_assert_nonnull (renderer);
      g_assert_true (gthree_renderer_is_active (renderer));
      set_child (window, NULL);
      g_assert_null (gthree_area_get_renderer (GTHREE_AREA (area)));
      g_assert_false (gthree_renderer_is_active (renderer));
      gdk_gl_context_clear_current ();
      g_clear_object (&renderer);
    }

  destroy_window (window);
  g_object_unref (area);
  g_object_unref (camera);
  g_object_unref (mesh);
}

static GdkGLContext *
fail_context (GtkGLArea *area, gpointer data)
{
  GError *error = g_error_new_literal (GDK_GL_ERROR, GDK_GL_ERROR_NOT_AVAILABLE,
                                      "Test context creation failure");
  gtk_gl_area_set_error (area, error);
  g_error_free (error);

  return NULL;
}

static void
area_context_failure (void)
{
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (NULL, NULL);
  gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;

  g_signal_connect (area, "create-context", G_CALLBACK (fail_context), NULL);
  set_child (window, area);
  present_window (window);
  while (!gtk_widget_get_realized (area) && g_get_monotonic_time () < deadline)
    {
      g_main_context_iteration (NULL, FALSE);
      g_usleep (1000);
    }

  g_assert_true (gtk_widget_get_realized (area));
  g_assert_nonnull (gtk_gl_area_get_error (GTK_GL_AREA (area)));
  g_assert_null (gthree_area_get_renderer (GTHREE_AREA (area)));
  destroy_window (window);
}

int
main (int argc, char **argv)
{
  g_setenv ("GTK_A11Y", "none", TRUE);
  g_test_init (&argc, &argv, NULL);
#ifdef USE_GTK4
  if (!gtk_init_check ())
#else
  if (!gtk_init_check (&argc, &argv))
#endif
    return 77;

  g_test_add_func ("/area/realization-cycles", area_realization_cycles);
  g_test_add_func ("/area/context-failure", area_context_failure);

  return g_test_run ();
}
