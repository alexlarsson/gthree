#include <epoxy/gl.h>
#include <gtk/gtk.h>
#include <gthree/gthreearea.h>
#include "test-common.h"

typedef struct {
  GthreeScene *scene;
  GthreeCamera *camera;
  char *output_file;
  int frame_count;
  gboolean done;
  gboolean rendered;
  gboolean failed;
  gboolean saved;
  guint timeout_id;
  gboolean interactive;
  TestRendererFunc renderer_setup;
  TestPreRenderFunc pre_render;
  gboolean renderer_configured;
  gboolean size_adjusted;
} RenderData;

static gboolean
on_render (GtkGLArea *gl_area, GdkGLContext *context, gpointer user_data)
{
  RenderData *data = user_data;
  GthreeArea *area = GTHREE_AREA (gl_area);
  GLenum gl_error = glGetError ();
  if (gl_error != GL_NO_ERROR)
    {
      g_warning ("GL error entering render callback: 0x%x", gl_error);
      data->failed = data->done = TRUE;
      return TRUE;
    }

  if (!data->renderer_configured && data->renderer_setup)
    {
      data->renderer_setup (gthree_area_get_renderer (area));
      data->renderer_configured = TRUE;
    }

  if (data->pre_render)
    data->pre_render (gthree_area_get_renderer (area));

  g_autoptr(GError) render_error = NULL;
  if (!gthree_renderer_render (gthree_area_get_renderer (area), data->scene, data->camera,
                               &render_error))
    {
      g_warning ("Rendering failed: %s", render_error->message);
      data->failed = data->done = TRUE;
      return TRUE;
    }
  gl_error = glGetError ();
  if (gl_error != GL_NO_ERROR)
    {
      g_warning ("GL error after rendering: 0x%x", gl_error);
      data->failed = data->done = TRUE;
      return TRUE;
    }

  data->frame_count++;

  if (data->frame_count < 5)
    {
      gtk_widget_queue_draw (GTK_WIDGET (area));
      return TRUE;
    }

  data->rendered = TRUE;

  if (data->output_file && !data->done)
    {
      int scale = gtk_widget_get_scale_factor (GTK_WIDGET (area));
#ifdef USE_GTK4
      int width = gtk_widget_get_width (GTK_WIDGET (area)) * scale;
      int height = gtk_widget_get_height (GTK_WIDGET (area)) * scale;
#else
      int width = gtk_widget_get_allocated_width (GTK_WIDGET (area)) * scale;
      int height = gtk_widget_get_allocated_height (GTK_WIDGET (area)) * scale;
#endif

      if (width > 0 && height > 0)
        {
          data->saved = test_save_frame (data->output_file, width, height);
          data->failed = !data->saved;
        }
    }

  if (!data->interactive)
    data->done = TRUE;

  return TRUE;
}

static gboolean
tick_cb (GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
  gtk_widget_queue_draw (widget);
  return G_SOURCE_CONTINUE;
}

static gboolean
timeout_cb (gpointer user_data)
{
  RenderData *data = user_data;
  data->timeout_id = 0;
  data->done = TRUE;
  return G_SOURCE_REMOVE;
}

static gboolean
on_close_request (GtkWindow *window, gpointer user_data)
{
  RenderData *data = user_data;
  data->done = TRUE;
  return TRUE;
}

int
run_visual_test (TestCase *test, const char *output_file, gboolean interactive, int timeout_ms)
{
  GthreeScene *scene = NULL;
  GthreeCamera *camera = NULL;
  GtkWidget *window, *area;
  RenderData data = { 0 };

  test->setup (&scene, &camera);
  if (!scene || !camera)
    {
      g_warning ("Test %s failed to create scene/camera", test->name);
      g_clear_object (&scene);
      g_clear_object (&camera);
      return 1;
    }

  data.scene = scene;
  data.camera = camera;
  data.renderer_setup = test->renderer_setup;
  data.pre_render = test->pre_render;

  data.output_file = g_strdup (output_file);
  data.interactive = interactive;

#ifdef USE_GTK4
  window = gtk_window_new ();
#else
  window = gtk_window_new (GTK_WINDOW_TOPLEVEL);
#endif
  gtk_window_set_title (GTK_WINDOW (window), test->name);

  area = gthree_area_new (scene, camera);
  g_signal_connect (area, "render", G_CALLBACK (on_render), &data);
#ifdef USE_GTK4
  gtk_window_set_child (GTK_WINDOW (window), area);
#else
  gtk_container_add (GTK_CONTAINER (window), area);
#endif
  gtk_widget_add_tick_callback (area, tick_cb, NULL, NULL);

#ifdef USE_GTK4
  g_signal_connect (window, "close-request", G_CALLBACK (on_close_request), &data);
#else
  g_signal_connect (window, "delete-event", G_CALLBACK (on_close_request), &data);
#endif

  gtk_widget_set_size_request (area, TEST_WIDTH, TEST_HEIGHT);
#ifdef USE_GTK4
  gtk_window_present (GTK_WINDOW (window));
#else
  gtk_widget_show_all (window);
#endif

  if (interactive && timeout_ms > 0)
    data.timeout_id = g_timeout_add (timeout_ms, timeout_cb, &data);
  else if (!interactive)
    data.timeout_id = g_timeout_add (timeout_ms > 0 ? timeout_ms : 5000, timeout_cb, &data);

  while (!data.done)
    g_main_context_iteration (NULL, TRUE);

  if (data.timeout_id)
    g_source_remove (data.timeout_id);

#ifdef USE_GTK4
  gtk_window_destroy (GTK_WINDOW (window));
#else
  gtk_widget_destroy (window);
#endif
  /* Drain pending events so the window actually closes */
  while (g_main_context_pending (NULL))
    g_main_context_iteration (NULL, FALSE);

  g_free (data.output_file);
  g_object_unref (scene);
  g_object_unref (camera);

  return !data.failed && data.rendered && (!output_file || data.saved) ? 0 : 1;
}
