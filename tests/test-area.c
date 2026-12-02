#include <gtk/gtk.h>
#include <gthree/gthree.h>
#include <gthree/gthreearea.h>
#include "gthree/gthreeprivate.h"
#include "resource-group-test-utils.h"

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
  g_assert_true (gthree_renderer_set_render_target (current, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_set_render_target (current, NULL, 0, 0, NULL));
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &restored_fbo);
  g_assert_cmpint (restored_fbo, ==, window_fbo);
  g_assert_true (gthree_renderer_render (current, gthree_area_get_scene (gthree_area),
                                         gthree_area_get_camera (gthree_area), NULL));
  glGetIntegerv (GL_VIEWPORT, viewport);
  glReadPixels (viewport[2] / 2, viewport[3] / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpint (pixel[0], ==, 255);

  if (*renderer == NULL)
    *renderer = g_object_ref (current);

  return TRUE;
}

static void
renderer_notified (GObject *object, GParamSpec *pspec, gpointer data)
{
  guint *count = data;
  GthreeRenderer *renderer = gthree_area_get_renderer (GTHREE_AREA (object));
  GthreeRenderer *property = NULL;
  g_object_get (object, "renderer", &property, NULL);
  g_assert_true (property == renderer);
  g_clear_object (&property);
  if (renderer)
    g_assert_true (gthree_renderer_is_active (renderer));
  (*count)++;
}

static void
area_realization_cycles (gconstpointer data)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  g_autoptr(GthreeMaterial) material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  GthreeMesh *mesh = gthree_mesh_new (geometry, material);
  GthreeCamera *camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (scene, camera);
  GthreeRenderer *renderer = NULL;
  guint renderer_notifications = 0;
  GParamSpec *renderer_pspec = g_object_class_find_property (G_OBJECT_GET_CLASS (area), "renderer");
  g_assert_true ((renderer_pspec->flags & G_PARAM_READABLE) != 0);
  g_assert_false ((renderer_pspec->flags & G_PARAM_WRITABLE) != 0);
  if (GPOINTER_TO_INT (data))
#if GTK_CHECK_VERSION(4, 12, 0)
    gtk_gl_area_set_allowed_apis (GTK_GL_AREA (area), GDK_GL_API_GLES);
#else
    gtk_gl_area_set_use_es (GTK_GL_AREA (area), TRUE);
#endif

  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_object_ref_sink (area);
  gtk_widget_set_size_request (area, 64, 64);
  g_signal_connect (area, "render", G_CALLBACK (capture_renderer), &renderer);
  g_signal_connect (area, "notify::renderer", G_CALLBACK (renderer_notified),
                    &renderer_notifications);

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
          if (g_getenv ("GTHREE_TEST_REQUIRE_GL"))
            g_error ("GL is required: %s", gtk_gl_area_get_error (GTK_GL_AREA (area))->message);
          g_test_skip (gtk_gl_area_get_error (GTK_GL_AREA (area))->message);
          break;
        }

      g_assert_nonnull (renderer);
#ifdef USE_GTK4
      gtk_gl_area_make_current (GTK_GL_AREA (area));
      if (GPOINTER_TO_INT (data))
        g_assert_false (epoxy_is_desktop_gl ());
#else
      int major, minor;
      gtk_gl_area_get_required_version (GTK_GL_AREA (area), &major, &minor);
      g_assert_cmpint (major, ==, 3);
      g_assert_cmpint (minor, ==, GPOINTER_TO_INT (data) ? 0 : 3);
#endif
      g_assert_cmpuint (renderer_notifications, ==, 2 * cycle + 1);
      g_assert_true (gthree_renderer_is_active (renderer));
      set_child (window, NULL);
      g_assert_null (gthree_area_get_renderer (GTHREE_AREA (area)));
      g_assert_cmpuint (renderer_notifications, ==, 2 * cycle + 2);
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

static gboolean
wait_for_renderer (GtkWidget *area)
{
  gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;
  while (gthree_area_get_renderer (GTHREE_AREA (area)) == NULL &&
         gtk_gl_area_get_error (GTK_GL_AREA (area)) == NULL && g_get_monotonic_time () < deadline)
    {
      g_main_context_iteration (NULL, FALSE);
      g_usleep (1000);
    }
  GError *error = gtk_gl_area_get_error (GTK_GL_AREA (area));
  if (error)
    {
      if (g_getenv ("GTHREE_TEST_REQUIRE_GL"))
        g_error ("GL is required: %s", error->message);
      g_test_skip (error->message);
      return FALSE;
    }
  g_assert_nonnull (gthree_area_get_renderer (GTHREE_AREA (area)));
  return TRUE;
}

static void
box_add (GtkWidget *box, GtkWidget *child)
{
#ifdef USE_GTK4
  gtk_box_append (GTK_BOX (box), child);
#else
  gtk_box_pack_start (GTK_BOX (box), child, TRUE, TRUE, 0);
#endif
}

static void
box_remove (GtkWidget *box, GtkWidget *child)
{
#ifdef USE_GTK4
  gtk_box_remove (GTK_BOX (box), child);
#else
  gtk_container_remove (GTK_CONTAINER (box), child);
#endif
}

static gboolean
contexts_share (GdkGLContext *first, GdkGLContext *second)
{
#ifdef USE_GTK4
  return gdk_gl_context_is_shared (first, second);
#else
  GdkGLContext *shared;
  while ((shared = gdk_gl_context_get_shared_context (first)))
    first = shared;
  while ((shared = gdk_gl_context_get_shared_context (second)))
    second = shared;
  return first == second;
#endif
}

static void
area_resource_group_sharing (void)
{
  g_autoptr(GthreeShader) shader = make_shader ();
  GtkWidget *windows[2] = { create_window (), create_window () };
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *areas[3];
  GthreeProgram *programs[3] = { NULL };
  ProgramInfo infos[3];
  gboolean ready = TRUE;

  set_child (windows[0], box);
  for (int i = 0; i < 3; i++)
    {
      areas[i] = gthree_area_new (NULL, NULL);
      gtk_widget_set_size_request (areas[i], 64, 64);
      g_assert_null (gthree_area_get_resource_group (GTHREE_AREA (areas[i])));
      if (i < 2)
        box_add (box, areas[i]);
      else
        set_child (windows[1], areas[i]);
    }
  for (int i = 0; i < 2; i++)
    present_window (windows[i]);
  for (int i = 0; i < 3 && ready; i++)
    ready = wait_for_renderer (areas[i]);
  if (ready)
    {
      GthreeResourceGroup *cache = gthree_area_get_resource_group (GTHREE_AREA (areas[0]));
      g_assert_true (cache == gthree_area_get_resource_group (GTHREE_AREA (areas[1])));
      gboolean shared = contexts_share (gtk_gl_area_get_context (GTK_GL_AREA (areas[0])),
                                        gtk_gl_area_get_context (GTK_GL_AREA (areas[2])));
      g_assert_cmpint (cache == gthree_area_get_resource_group (GTHREE_AREA (areas[2])), ==,
                       shared);
      for (int i = 0; i < 3; i++)
        {
          gtk_gl_area_make_current (GTK_GL_AREA (areas[i]));
          programs[i] = make_program (gthree_area_get_renderer (GTHREE_AREA (areas[i])), shader);
          infos[i] = program_info (programs[i]);
          g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
        }
      g_assert_cmpuint (infos[0].program, !=, infos[1].program);
      for (int i = 0; i < 2; i++)
        {
          g_assert_cmpuint (infos[0].stages[i], ==, infos[1].stages[i]);
          if (shared)
            g_assert_cmpuint (infos[0].stages[i], ==, infos[2].stages[i]);
        }
    }
  for (int i = 0; i < 2; i++)
    destroy_window (windows[i]);
  gdk_gl_context_clear_current ();
  for (int i = 0; i < 3; i++)
    g_clear_object (&programs[i]);
}

static void
area_resource_group_hold (void)
{
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (NULL, NULL);
  g_autoptr(GthreeShader) shader = make_shader ();
  g_autoptr(GthreeResourceGroup) cache = NULL;
  g_autoptr(GdkGLContext) keepalive = NULL;
  GError *error = NULL;
  GthreeProgram *program;
  ProgramInfo original, replacement;

  gtk_widget_set_size_request (area, 64, 64);
  set_child (window, area);
  present_window (window);
  if (!wait_for_renderer (area))
    {
      destroy_window (window);
      return;
    }
  cache = g_object_ref (gthree_area_get_resource_group (GTHREE_AREA (area)));
#ifdef USE_GTK4
  keepalive = gdk_surface_create_gl_context (gtk_native_get_surface (GTK_NATIVE (window)), &error);
#else
  keepalive = gdk_window_create_gl_context (gtk_widget_get_window (window), &error);
#endif
  g_assert_no_error (error);
  g_assert_true (gdk_gl_context_realize (keepalive, &error));
  g_assert_no_error (error);
  g_assert_true (contexts_share (keepalive, gtk_gl_area_get_context (GTK_GL_AREA (area))));
  gtk_gl_area_make_current (GTK_GL_AREA (area));
  gthree_resource_group_ref_realized (cache);
  program = make_program (gthree_area_get_renderer (GTHREE_AREA (area)), shader);
  original = program_info (program);
  set_child (window, NULL);
  g_object_unref (program);
  gdk_gl_context_make_current (keepalive);
  g_assert_true (glIsShader (original.stages[0]));

  area = gthree_area_new (NULL, NULL);
  gtk_widget_set_size_request (area, 64, 64);
  set_child (window, area);
  present_window (window);
  g_assert_true (wait_for_renderer (area));
  g_assert_true (cache == gthree_area_get_resource_group (GTHREE_AREA (area)));
  gtk_gl_area_make_current (GTK_GL_AREA (area));
  program = make_program (gthree_area_get_renderer (GTHREE_AREA (area)), shader);
  replacement = program_info (program);
  for (int i = 0; i < 2; i++)
    g_assert_cmpuint (original.stages[i], ==, replacement.stages[i]);
  gthree_resource_group_unref_realized (cache);
  g_assert_true (glIsShader (original.stages[0]));
  set_child (window, NULL);
  g_object_unref (program);
  gdk_gl_context_make_current (keepalive);
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsShader (original.stages[i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  destroy_window (window);
  gdk_gl_context_clear_current ();
}

static void
area_resource_group_override (void)
{
  GtkWidget *window = create_window ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  GtkWidget *areas[2];
  g_autoptr(GthreeResourceGroup) cache = gthree_resource_group_new ();

  set_child (window, box);
  for (int i = 0; i < 2; i++)
    {
      areas[i] = gthree_area_new (NULL, NULL);
      g_object_ref_sink (areas[i]);
      gtk_widget_set_size_request (areas[i], 64, 64);
      gthree_area_set_resource_group (GTHREE_AREA (areas[i]), cache);
      g_assert_true (gthree_area_get_resource_group (GTHREE_AREA (areas[i])) == cache);
      box_add (box, areas[i]);
    }
  present_window (window);
  if (wait_for_renderer (areas[0]) && wait_for_renderer (areas[1]))
    {
      for (int i = 0; i < 2; i++)
        g_assert_true (gthree_renderer_get_resource_group (
                           gthree_area_get_renderer (GTHREE_AREA (areas[i]))) == cache);
      box_remove (box, areas[1]);
      gthree_area_set_resource_group (GTHREE_AREA (areas[1]), NULL);
      g_assert_null (gthree_area_get_resource_group (GTHREE_AREA (areas[1])));
      box_add (box, areas[1]);
      present_window (window);
      g_assert_true (wait_for_renderer (areas[1]));
      g_assert_true (gthree_area_get_resource_group (GTHREE_AREA (areas[1])) != cache);
      g_test_expect_message (NULL, G_LOG_LEVEL_CRITICAL, "*gtk_widget_get_realized*");
      gthree_area_set_resource_group (GTHREE_AREA (areas[0]), NULL);
      g_test_assert_expected_messages ();
      box_remove (box, areas[0]);
      g_assert_true (gthree_area_get_resource_group (GTHREE_AREA (areas[0])) == cache);
      box_add (box, areas[0]);
      present_window (window);
      g_assert_true (wait_for_renderer (areas[0]));
      g_assert_true (gthree_area_get_resource_group (GTHREE_AREA (areas[0])) == cache);
    }
  destroy_window (window);
  for (int i = 0; i < 2; i++)
    g_object_unref (areas[i]);
  gdk_gl_context_clear_current ();
}

static void
area_resource_group_incompatible (void)
{
  g_autoptr(GthreeResourceGroup) cache = gthree_resource_group_new ();
  g_autoptr(GdkDisplay) display =
                gdk_display_open (gdk_display_get_name (gdk_display_get_default ()));
  GtkWidget *windows[2] = { create_window (), create_window () };
  GtkWidget *areas[2];

  g_assert_nonnull (display);
  /* gdk_display_open() returns a display-manager-owned reference. */
  g_object_ref (display);
#ifdef USE_GTK4
  gtk_window_set_display (GTK_WINDOW (windows[1]), display);
#else
  gtk_window_set_screen (GTK_WINDOW (windows[1]), gdk_display_get_default_screen (display));
#endif
  for (int i = 0; i < 2; i++)
    {
      areas[i] = gthree_area_new (NULL, NULL);
      gtk_widget_set_size_request (areas[i], 64, 64);
      gthree_area_set_resource_group (GTHREE_AREA (areas[i]), cache);
      set_child (windows[i], areas[i]);
    }
  present_window (windows[0]);
  if (wait_for_renderer (areas[0]))
    {
      present_window (windows[1]);
      gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;
      while (!gtk_widget_get_realized (areas[1]) && g_get_monotonic_time () < deadline)
        {
          g_main_context_iteration (NULL, FALSE);
          g_usleep (1000);
        }
      GError *error = gtk_gl_area_get_error (GTK_GL_AREA (areas[1]));
      g_assert_nonnull (error);
      g_assert_cmpstr (error->message, ==,
                       "Resource group belongs to an incompatible GL share group");
      g_assert_null (gthree_area_get_renderer (GTHREE_AREA (areas[1])));
      g_assert_true (gthree_renderer_is_active (gthree_area_get_renderer (GTHREE_AREA (areas[0]))));
    }
  for (int i = 0; i < 2; i++)
    destroy_window (windows[i]);
  gdk_gl_context_clear_current ();
  gdk_display_close (display);
}

static void
area_context_failure (void)
{
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (NULL, NULL);
  gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;

  gtk_gl_area_set_required_version (GTK_GL_AREA (area), 4, 1);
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
  int major, minor;
  gtk_gl_area_get_required_version (GTK_GL_AREA (area), &major, &minor);
  g_assert_cmpint (major, ==, 4);
  g_assert_cmpint (minor, ==, 1);
  destroy_window (window);
}

static gboolean
handle_render_error (GthreeArea *area, GError *error, gpointer data)
{
  (*(guint *) data)++;
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_SHADER);
  g_assert_null (gtk_gl_area_get_error (GTK_GL_AREA (area)));
  return TRUE;
}

static void
area_shader_recovery (void)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, NULL,
      "void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }",
      "#ifndef WORKING\ninvalid_fragment\n#endif\nvoid main() { gl_FragColor = vec4(1.0); }");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  GtkWidget *window = create_window ();
  GtkWidget *area = gthree_area_new (scene, camera);
  guint errors = 0;
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_signal_connect (area, "render-error", G_CALLBACK (handle_render_error), &errors);
  set_child (window, area);
  present_window (window);
  if (wait_for_renderer (area))
    {
      gint64 deadline = g_get_monotonic_time () + 10 * G_TIME_SPAN_SECOND;
      while (errors == 0 && g_get_monotonic_time () < deadline)
        {
          g_main_context_iteration (NULL, FALSE);
          g_usleep (1000);
        }
      g_assert_cmpuint (errors, ==, 1);
      g_assert_nonnull (gthree_area_get_render_error (GTHREE_AREA (area)));
      gtk_gl_area_queue_render (GTK_GL_AREA (area));
      gtk_gl_area_make_current (GTK_GL_AREA (area));
      gtk_gl_area_attach_buffers (GTK_GL_AREA (area));
      gboolean handled;
      g_signal_emit_by_name (area, "render", gtk_gl_area_get_context (GTK_GL_AREA (area)),
                             &handled);
      g_assert_cmpuint (errors, ==, 1);
      gthree_shader_set_define (shader, "WORKING", NULL);
      g_signal_emit_by_name (area, "render", gtk_gl_area_get_context (GTK_GL_AREA (area)),
                             &handled);
      g_assert_null (gthree_area_get_render_error (GTHREE_AREA (area)));
      g_assert_null (gtk_gl_area_get_error (GTK_GL_AREA (area)));
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  destroy_window (window);
}

static void
color_conversion (void)
{
  GdkRGBA input = { 0.5, 0.25, 0.75, 0.3 }, output;
  graphene_vec3_t linear;
  gthree_color_from_gdk_rgba (&input, &linear);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&linear), 0.21404114, 0.000001);
  gthree_color_to_gdk_rgba (&linear, input.alpha, &output);
  g_assert_cmpfloat_with_epsilon (output.red, input.red, 0.000001);
  g_assert_cmpfloat_with_epsilon (output.green, input.green, 0.000001);
  g_assert_cmpfloat_with_epsilon (output.blue, input.blue, 0.000001);
  g_assert_cmpfloat_with_epsilon (output.alpha, input.alpha, 0.000001);
  graphene_vec3_init (&linear, -1, 0, 4);
  gthree_color_to_gdk_rgba (&linear, 1, &output);
  g_assert_cmpfloat (output.red, ==, 0);
  g_assert_cmpfloat (output.green, ==, 0);
  g_assert_cmpfloat (output.blue, ==, 1);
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

  g_test_add_func ("/color/gdk-rgba", color_conversion);
  g_test_add_data_func ("/area/realization-cycles", GINT_TO_POINTER (FALSE),
                        area_realization_cycles);
  g_test_add_data_func ("/area/realization-cycles-gles", GINT_TO_POINTER (TRUE),
                        area_realization_cycles);
  g_test_add_func ("/area/shader-recovery", area_shader_recovery);
  g_test_add_func ("/area/context-failure", area_context_failure);
  g_test_add_func ("/area/resource-group-sharing", area_resource_group_sharing);
  g_test_add_func ("/area/resource-group-hold", area_resource_group_hold);
  g_test_add_func ("/area/resource-group-override", area_resource_group_override);
  g_test_add_func ("/area/resource-group-incompatible", area_resource_group_incompatible);

  return g_test_run ();
}
