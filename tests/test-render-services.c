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

static void
unsupported_shadow_casters (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeLineBasicMaterial) line_material = NULL;
  g_autoptr(GthreePointsMaterial) point_material = NULL;
  g_autoptr(GthreeLineSegments) line = NULL;
  g_autoptr(GthreePoints) points = NULL;
  g_autoptr(GthreeDirectionalLight) light = NULL;
  GthreeObject *parents[2];
  GthreeLightShadow *shadow;
  guint8 pixels[32 * 32 * 4];
  graphene_vec3_t white;
  gboolean written = FALSE;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  target = gthree_render_target_new (32, 32);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  line_material = gthree_line_basic_material_new ();
  point_material = gthree_points_material_new ();
  line = gthree_line_segments_new (geometry, GTHREE_MATERIAL (line_material));
  points = gthree_points_new (geometry, GTHREE_MATERIAL (point_material));
  parents[0] = GTHREE_OBJECT (line);
  parents[1] = GTHREE_OBJECT (points);
  for (int i = 0; i < 2; i++)
    {
      g_autoptr(GthreeMesh) child = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
      gthree_object_set_position_xyz (parents[i], i - 0.5, 0, 0);
      gthree_object_set_cast_shadow (parents[i], TRUE);
      gthree_object_set_is_frustum_culled (parents[i], FALSE);
      gthree_object_set_cast_shadow (GTHREE_OBJECT (child), TRUE);
      gthree_object_add_child (parents[i], GTHREE_OBJECT (child));
      gthree_object_add_child (GTHREE_OBJECT (scene), parents[i]);
    }
  light = gthree_directional_light_new (graphene_vec3_init (&white, 1, 1, 1), 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 0, 0, 4);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  shadow = gthree_light_get_shadow (GTHREE_LIGHT (light));
  gthree_light_shadow_set_map_size (shadow, 32, 32);
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_renderer_set_shadow_map_enabled (fixture->renderer, TRUE);
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "Unsupported object type for shadows: GthreeLineSegments");
  g_test_expect_message (NULL, G_LOG_LEVEL_WARNING, "Unsupported object type for shadows: GthreePoints");
  gthree_renderer_render (fixture->renderer, scene, camera);
  g_test_assert_expected_messages ();
  g_assert_nonnull (gthree_light_shadow_get_map (shadow));
  gthree_renderer_set_render_target (fixture->renderer, gthree_light_shadow_get_map (shadow), 0, 0);
  glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  for (guint i = 0; i < sizeof pixels; i++)
    written |= pixels[i] != 255;
  g_assert_true (written);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
grouped_material_pixels (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) red = NULL;
  g_autoptr(GthreeMeshBasicMaterial) blue = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  graphene_vec3_t color;
  guint8 pixel[4];

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (32, 32);
  geometry = gthree_geometry_new_plane (2, 2, 2, 1);
  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 6, 0);
  gthree_geometry_add_group (geometry, 6, 6, 1);
  red = gthree_mesh_basic_material_new ();
  blue = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (red, graphene_vec3_init (&color, 1, 0, 0));
  gthree_mesh_basic_material_set_color (blue, graphene_vec3_init (&color, 0, 0, 1));
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (red));
  gthree_mesh_add_material (mesh, GTHREE_MATERIAL (blue));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_renderer_render (fixture->renderer, scene, camera);
  assert_pixel (8, 16, 255, 0, 0);
  assert_pixel (24, 16, 0, 0, 255);

  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 6, 1);
  gthree_geometry_add_group (geometry, 6, 6, 0);
  gthree_renderer_render (fixture->renderer, scene, camera);
  assert_pixel (8, 16, 0, 0, 255);
  assert_pixel (24, 16, 255, 0, 0);

  gthree_material_set_is_transparent (GTHREE_MATERIAL (red), TRUE);
  gthree_material_set_is_transparent (GTHREE_MATERIAL (blue), TRUE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (red), FALSE);
  gthree_material_set_depth_write (GTHREE_MATERIAL (blue), FALSE);
  gthree_material_set_opacity (GTHREE_MATERIAL (red), 0.5);
  gthree_material_set_opacity (GTHREE_MATERIAL (blue), 0.5);
  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 12, 0);
  gthree_geometry_add_group (geometry, 0, 12, 1);
  gthree_renderer_render (fixture->renderer, scene, camera);
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (ABS (pixel[0] - 64), <=, 1);
  g_assert_cmpint (pixel[1], ==, 0);
  g_assert_cmpint (ABS (pixel[2] - 128), <=, 1);
  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 12, 1);
  gthree_geometry_add_group (geometry, 0, 12, 0);
  gthree_renderer_render (fixture->renderer, scene, camera);
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (ABS (pixel[0] - 128), <=, 1);
  g_assert_cmpint (pixel[1], ==, 0);
  g_assert_cmpint (ABS (pixel[2] - 64), <=, 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/render-services/background/pixels", Fixture, NULL, setup, background_pixels, teardown);
  g_test_add ("/render-services/shadows/unsupported-casters", Fixture, NULL, setup, unsupported_shadow_casters, teardown);
  g_test_add ("/render-services/materials/groups", Fixture, NULL, setup, grouped_material_pixels, teardown);
  return g_test_run ();
}
