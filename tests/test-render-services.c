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
  static const guint8 colors[][4] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 } };
  GthreeTexture *textures[3];

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  target = gthree_render_target_new (8, 8);
  red = gthree_texture_new_from_memory (colors[0], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL,
                                        NULL);
  blue = gthree_texture_new_from_memory (colors[2], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL,
                                         NULL);
  for (int i = 0; i < 6; i++)
    faces[i] = g_bytes_new_static (colors[1], 4);
  green = gthree_cube_texture_new_from_bytes (faces, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  for (int i = 0; i < 6; i++)
    g_bytes_unref (faces[i]);
  textures[0] = red;
  textures[1] = GTHREE_TEXTURE (green);
  textures[2] = blue;
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int i = 0; i < 3; i++)
    {
      gthree_scene_set_background_texture (scene, textures[i]);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      assert_pixel (4, 4, colors[i][0], colors[i][1], colors[i][2]);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
primitive_shadow_casters (Fixture *fixture, gconstpointer data)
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
  GthreeObject *parents[2], *children[2];
  GthreeLightShadow *shadow;
  guint8 pixels[32 * 32 * 4];
  graphene_vec3_t white;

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
      gthree_object_set_is_frustum_culled (parents[i], FALSE);
      children[i] = GTHREE_OBJECT (child);
      gthree_object_add_child (parents[i], children[i]);
      gthree_object_add_child (GTHREE_OBJECT (scene), parents[i]);
    }
  light = gthree_directional_light_new (graphene_vec3_init (&white, 1, 1, 1), 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 0, 0, 4);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  shadow = gthree_light_get_shadow (GTHREE_LIGHT (light));
  gthree_light_shadow_set_map_size (shadow, 32, 32);
  GthreeRenderer *renderer = fixture->renderer;
  gthree_renderer_set_clear_color (renderer, &white);
  gthree_renderer_set_clear_alpha (renderer, 1);
  gthree_renderer_set_shadow_map_enabled (renderer, TRUE);
  for (int caster = 0; caster < 3; caster++)
    {
      gthree_object_set_cast_shadow (parents[0], caster == 0);
      gthree_object_set_cast_shadow (parents[1], caster == 1);
      gthree_object_set_cast_shadow (children[0], caster == 2);
      gthree_object_set_cast_shadow (children[1], caster == 2);
      g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));

      GthreeRenderTarget *map = gthree_light_shadow_get_map (shadow);
      g_assert_nonnull (map);
      g_assert_true (gthree_renderer_set_render_target (renderer, map, 0, 0, NULL));
      glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      gboolean written = FALSE;
      for (guint i = 0; i < sizeof pixels; i++)
        written |= pixels[i] != 255;
      g_assert_true (written);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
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
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_pixel (8, 16, 255, 0, 0);
  assert_pixel (24, 16, 0, 0, 255);

  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 6, 1);
  gthree_geometry_add_group (geometry, 6, 6, 0);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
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
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (ABS (pixel[0] - 64), <=, 1);
  g_assert_cmpint (pixel[1], ==, 0);
  g_assert_cmpint (ABS (pixel[2] - 128), <=, 1);
  gthree_geometry_clear_groups (geometry);
  gthree_geometry_add_group (geometry, 0, 12, 1);
  gthree_geometry_add_group (geometry, 0, 12, 0);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (ABS (pixel[0] - 128), <=, 1);
  g_assert_cmpint (pixel[1], ==, 0);
  g_assert_cmpint (ABS (pixel[2] - 64), <=, 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
assert_target_box (Fixture *fixture,
                   GthreeScene *scene,
                   GthreeCamera *camera,
                   GthreeRenderTarget *target,
                   int size)
{
  g_autofree guint8 *pixels = g_malloc (size * size * 4);
  float depth;
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  assert_pixel (size / 2, size / 2, 255, 0, 0);
  glReadPixels (size / 2, size / 2, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
  g_assert_cmpfloat (depth, >, 0);
  g_assert_cmpfloat (depth, <, 1);
  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   size * size * 4, size * 4, FALSE, NULL));
  guint offset = ((size / 2) * size + size / 2) * 4;
  g_assert_cmpint (pixels[offset], ==, 255);
  g_assert_cmpint (pixels[offset + 1], ==, 0);
  g_assert_cmpint (pixels[offset + 2], ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
target_depth_pixels (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeRenderTarget) clone = NULL;
  g_autoptr(GthreeTexture) first_depth = NULL;
  g_autoptr(GthreeTexture) second_depth = NULL;
  graphene_vec3_t red;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&red, 1, 0, 0));
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  target = gthree_render_target_new (16, 16);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  first_depth = gthree_texture_new_empty (16, 16, GTHREE_MEMORY_FORMAT_R8);
  second_depth = gthree_texture_new_empty (16, 16, GTHREE_MEMORY_FORMAT_R8);
  gthree_render_target_set_depth_texture (target, first_depth);
  assert_target_box (fixture, scene, camera, target, 16);
  gthree_render_target_set_depth_texture (target, second_depth);
  assert_target_box (fixture, scene, camera, target, 16);
  gthree_resource_unrealize (GTHREE_RESOURCE (second_depth), fixture->renderer);
  assert_target_box (fixture, scene, camera, target, 16);

  clone = gthree_render_target_clone (target);
  g_assert_true (gthree_render_target_get_depth_texture (clone) == second_depth);
  gthree_render_target_set_size (clone, 32, 32);
  assert_target_box (fixture, scene, camera, clone, 32);
  assert_target_box (fixture, scene, camera, target, 16);
  gthree_render_target_set_depth_texture (clone, NULL);
  assert_target_box (fixture, scene, camera, clone, 32);
  gthree_render_target_set_size (target, 8, 8);
  assert_target_box (fixture, scene, camera, target, 8);
}

static void
target_cube_pixels (Fixture *fixture, gconstpointer data)
{
  static const guint8 colors[][3] = { { 255, 0, 0 },   { 0, 255, 0 },   { 0, 0, 255 },
                                      { 255, 255, 0 }, { 255, 0, 255 }, { 0, 255, 255 } };
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeRenderTarget) clone = NULL;
  graphene_vec3_t color;
  guint8 pixels[16 * 16 * 4];

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  target = gthree_render_target_new_cube (8);
  gthree_texture_set_generate_mipmaps (gthree_render_target_get_texture (target), TRUE);
  gthree_texture_set_min_filter (gthree_render_target_get_texture (target),
                                 GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  for (int pass = 0; pass < 2; pass++)
    {
      int size = pass == 0 ? 8 : 16;
      gthree_render_target_set_size (target, size, size);
      for (int face = 0; face < 6; face++)
        {
          graphene_vec3_init (&color, colors[face][0] / 255.f, colors[face][1] / 255.f,
                              colors[face][2] / 255.f);
          gthree_scene_set_background_color (scene, &color);
          g_assert_true (
              gthree_renderer_set_render_target (fixture->renderer, target, face, 0, NULL));
          g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
        }
      for (int face = 0; face < 6; face++)
        {
          g_assert_true (
              gthree_renderer_set_render_target (fixture->renderer, target, face, 0, NULL));
          assert_pixel (size / 2, size / 2, colors[face][0], colors[face][1], colors[face][2]);
          gthree_texture_bind (gthree_render_target_get_texture (target), fixture->renderer, 0,
                               GL_TEXTURE_CUBE_MAP);
          glGetTexImage (GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                         pixels);
          for (int i = 0; i < (size / 2) * (size / 2); i++)
            {
              g_assert_cmpint (pixels[4 * i], ==, colors[face][0]);
              g_assert_cmpint (pixels[4 * i + 1], ==, colors[face][1]);
              g_assert_cmpint (pixels[4 * i + 2], ==, colors[face][2]);
            }
        }
    }
  clone = gthree_render_target_clone (target);
  g_assert_true (gthree_render_target_get_is_cube (clone));
  g_assert_cmpint (gthree_render_target_get_width (clone), ==, 16);
  g_assert_true (gthree_render_target_get_texture (clone) !=
                 gthree_render_target_get_texture (target));
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 1, 0, 0));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, clone, 1, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_pixel (8, 8, 255, 0, 0);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 1, 0, NULL));
  assert_pixel (8, 8, 0, 255, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/render-services/background/pixels", Fixture, NULL, setup, background_pixels,
              teardown);
  g_test_add ("/render-services/shadows/primitive-casters", Fixture, NULL, setup,
              primitive_shadow_casters, teardown);
  g_test_add ("/render-services/materials/groups", Fixture, NULL, setup, grouped_material_pixels,
              teardown);
  g_test_add ("/render-services/targets/depth-pixels", Fixture, NULL, setup, target_depth_pixels,
              teardown);
  g_test_add ("/render-services/targets/cube-pixels", Fixture, NULL, setup, target_cube_pixels,
              teardown);
  return g_test_run ();
}
