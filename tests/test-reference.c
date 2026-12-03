#include "test-common.h"
#include "test-egl.h"

G_DEFINE_AUTO_CLEANUP_CLEAR_FUNC (TestEGL, test_egl_close)

int
run_visual_test (TestCase *test, const char *output_file, gboolean interactive, int timeout_ms)
{
  const int scale = 2;
  const int width = TEST_WIDTH * scale;
  const int height = TEST_HEIGHT * scale;
  g_auto (TestEGL) egl = { 0 };
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GError) error = NULL;
  gboolean use_gles = g_strcmp0 (g_getenv ("GTHREE_TEST_GL_API"), "gles") == 0;

  if (!test_egl_open (&egl, width, height, 8, 24, use_gles, &error))
    {
      g_printerr ("%s\n", error->message);
      return 1;
    }

  test->setup (&scene, &camera);
  if (!scene || !camera)
    {
      g_warning ("Test %s failed to create scene/camera", test->name);
      return 1;
    }
  gthree_renderer_set_size (egl.renderer, TEST_WIDTH, TEST_HEIGHT);
  gthree_renderer_set_pixel_ratio (egl.renderer, scale);
  if (test->renderer_setup)
    test->renderer_setup (egl.renderer);

  for (int i = 0; i < 5; i++)
    {
      if (test->pre_render)
        test->pre_render (egl.renderer);
      if (!gthree_renderer_render (egl.renderer, scene, camera, &error))
        {
          g_warning ("Rendering %s failed: %s", test->name, error->message);
          return 1;
        }
      GLenum status = glGetError ();
      if (status != GL_NO_ERROR)
        {
          g_warning ("GL error rendering %s: 0x%x", test->name, status);
          return 1;
        }
    }

  return output_file && !test_save_frame (output_file, width, height);
}

int
main (int argc, char *argv[])
{
  return test_main (argc, argv, FALSE);
}
