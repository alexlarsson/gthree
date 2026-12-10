#include "resource-test-utils.h"

static const float face_colors[6][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 },
                                         { 1, 1, 0 }, { 1, 0, 1 }, { 0, 1, 1 } };

static GthreeTexture *
image_cube (void)
{
  GBytes *faces[6];
  for (int face = 0; face < 6; face++)
    {
      guint8 pixels[16 * 16 * 4];
      for (int p = 0; p < 16 * 16; p++)
        {
          for (int c = 0; c < 3; c++)
            pixels[4 * p + c] = face_colors[face][c] * 255;
          pixels[4 * p + 3] = 255;
        }
      faces[face] = g_bytes_new (pixels, sizeof pixels);
    }
  GthreeTexture *texture = GTHREE_TEXTURE (
      gthree_cube_texture_new_from_bytes (faces, 16, 64, GTHREE_MEMORY_FORMAT_R8G8B8A8));
  for (int face = 0; face < 6; face++)
    g_bytes_unref (faces[face]);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR);
  return texture;
}

static GthreeRenderTarget *
captured_cube (GthreeRenderer *renderer)
{
  GthreeRenderTarget *target = gthree_render_target_new_cube (16);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_depth_buffer (target, FALSE);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  for (int face = 0; face < 6; face++)
    {
      graphene_vec3_t color;
      gthree_renderer_set_clear_color (renderer,
                                       graphene_vec3_init_from_float (&color, face_colors[face]));
      g_assert_true (gthree_renderer_set_render_target (renderer, target, face, 0, NULL));
      gthree_renderer_clear (renderer, TRUE, FALSE, FALSE);
    }
  gthree_texture_set_needs_pmrem_update (gthree_render_target_get_texture (target), renderer);
  return target;
}

static void
assert_face (int x, int y, GLenum face)
{
  const float *color = face_colors[face - GL_TEXTURE_CUBE_MAP_POSITIVE_X];
  guint8 pixel[4];
  glReadPixels (x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_test_message ("Pixel (%d, %d) = (%u, %u, %u), expected cube face %d", x, y, pixel[0], pixel[1],
                  pixel[2], face - GL_TEXTURE_CUBE_MAP_POSITIVE_X);
  for (int c = 0; c < 3; c++)
    {
      if (color[c])
        g_assert_cmpint (pixel[c], >, 80);
      else
        g_assert_cmpint (pixel[c], <, 25);
    }
}

static void
rotation (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  gboolean captured = GPOINTER_TO_INT (data);
  g_autoptr(GthreeRenderTarget) capture = captured ? captured_cube (fixture->renderer) : NULL;
  g_autoptr(GthreeTexture) texture =
                capture ? g_object_ref (gthree_render_target_get_texture (capture)) : image_cube ();
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_scene_set_background_texture (scene, texture);
  gthree_scene_set_environment (scene, texture);

  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (22, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (0.45, 0.7, 1, 1);
  g_autoptr(GthreeMeshStandardMaterial) metal = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_metalness (metal, 1);
  gthree_mesh_standard_material_set_roughness (metal, 0);
  g_autoptr(GthreeMeshBasicMaterial) mirror = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_env_map (mirror, texture);

  g_autoptr(GthreeMesh) left = gthree_mesh_new (plane, GTHREE_MATERIAL (metal));
  g_autoptr(GthreeMesh) right = gthree_mesh_new (plane, GTHREE_MATERIAL (mirror));
  gthree_object_set_position_xyz (GTHREE_OBJECT (left), -0.3, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (right), 0.3, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (left));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (right));

  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (16, 16);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_face (8, 15, GL_TEXTURE_CUBE_MAP_NEGATIVE_Z);
  assert_face (4, 8, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);
  assert_face (12, 8, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);

  gthree_scene_set_environment_rotation_xyz (scene, 0, 90, 0);
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (mirror), 0, 180, 0);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_face (8, 15, GL_TEXTURE_CUBE_MAP_NEGATIVE_Z);
  assert_face (4, 8, captured ? GL_TEXTURE_CUBE_MAP_NEGATIVE_X : GL_TEXTURE_CUBE_MAP_POSITIVE_X);
  assert_face (12, 8, GL_TEXTURE_CUBE_MAP_NEGATIVE_Z);

  gthree_scene_set_background_rotation_xyz (scene, 0, 90, 0);
  gthree_mesh_standard_material_set_env_map (metal, texture);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_face (8, 15, captured ? GL_TEXTURE_CUBE_MAP_POSITIVE_X : GL_TEXTURE_CUBE_MAP_NEGATIVE_X);
  assert_face (4, 8, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);
  gthree_mesh_standard_material_set_env_map (metal, NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_face (4, 8, captured ? GL_TEXTURE_CUBE_MAP_NEGATIVE_X : GL_TEXTURE_CUBE_MAP_POSITIVE_X);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
hdr_environment (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  static const char header[] = "#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y 4 +X 8\n";
  static const guint8 north[] = { 2,   2,   0,   8, 132, 0, 4,   128, 128,
                                  128, 128, 136, 0, 136, 0, 136, 131 };
  static const guint8 south[] = { 2, 2, 0, 8, 136, 0, 136, 0, 136, 128, 136, 131 };
  g_autoptr(GByteArray) image = g_byte_array_new ();
  g_byte_array_append (image, (const guint8 *) header, sizeof header - 1);
  for (int i = 0; i < 2; i++)
    g_byte_array_append (image, north, sizeof north);
  for (int i = 0; i < 2; i++)
    g_byte_array_append (image, south, sizeof south);
  g_autoptr(GBytes) bytes = g_byte_array_free_to_bytes (g_steal_pointer (&image));
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeTexture) texture = gthree_loader_parse_hdr (bytes, &error);
  g_assert_no_error (error);
  g_assert_nonnull (texture);

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (22, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (1, 1, 1, 1);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));

  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (17, 17);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  graphene_vec3_t white;
  gthree_mesh_standard_material_set_emissive_color (material, graphene_vec3_init (&white, 1, 1, 1));
  gthree_mesh_standard_material_set_emissive_map (material, texture);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  float pixel[4];
  glReadPixels (12, 12, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 4.015625, 0.01);
  g_assert_cmpfloat (pixel[2], <, 0.03);
  glReadPixels (12, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], <, 0.03);
  g_assert_cmpfloat_with_epsilon (pixel[2], 4.015625, 0.01);

  gthree_mesh_standard_material_set_emissive_map (material, NULL);
  gthree_mesh_standard_material_set_emissive_color (material, graphene_vec3_init (&white, 0, 0, 0));
  gthree_mesh_standard_material_set_metalness (material, 1);
  gthree_mesh_standard_material_set_roughness (material, 0);
  gthree_texture_set_mapping (texture, GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION);
  gthree_scene_set_environment (scene, texture);
  gthree_scene_set_environment_rotation_xyz (scene, 45, 0, 0);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], >, 3);
  g_assert_cmpfloat (pixel[2], <, 0.1);
  gthree_scene_set_environment_rotation_xyz (scene, -45, 0, 0);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (8, 8, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], <, 0.1);
  g_assert_cmpfloat (pixel[2], >, 3);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/rotation/image-cubemap", Fixture, GINT_TO_POINTER (FALSE), setup, rotation,
              teardown);
  g_test_add ("/rotation/captured-cubemap", Fixture, GINT_TO_POINTER (TRUE), setup, rotation,
              teardown);
  g_test_add ("/rotation/hdr-environment", Fixture, NULL, setup, hdr_environment, teardown);
  return g_test_run ();
}
