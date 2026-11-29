#include "resource-test-utils.h"

static void
assert_pixel (int x, int y, guint8 r, guint8 g, guint8 b)
{
  guint8 pixel[4];
  glReadPixels (x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (pixel[0], ==, r);
  g_assert_cmpint (pixel[1], ==, g);
  g_assert_cmpint (pixel[2], ==, b);
}

static void
background_pixels (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeTexture) red = NULL;
  g_autoptr(GthreeTexture) blue = NULL;
  g_autoptr(GthreeCubeTexture) green = NULL;
  GBytes *faces[6];
  static const guint8 colors[][4] = {
    { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }
  };
  GthreeTexture *textures[3];

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  target = gthree_render_target_new (8, 8);
  red = gthree_texture_new_from_memory (colors[0], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
  blue = gthree_texture_new_from_memory (colors[2], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
  for (int i = 0; i < 6; i++)
    faces[i] = g_bytes_new_static (colors[1], 4);
  green = gthree_cube_texture_new_from_bytes (faces, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  for (int i = 0; i < 6; i++)
    g_bytes_unref (faces[i]);
  textures[0] = red;
  textures[1] = GTHREE_TEXTURE (green);
  textures[2] = blue;
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  for (int i = 0; i < 3; i++)
    {
      gthree_scene_set_background_texture (scene, textures[i]);
      gthree_renderer_render (fixture->renderer, scene, camera);
      assert_pixel (4, 4, colors[i][0], colors[i][1], colors[i][2]);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/render-services/background/pixels", Fixture, NULL, setup, background_pixels, teardown);
  return g_test_run ();
}
