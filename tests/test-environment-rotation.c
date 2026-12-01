#include "resource-test-utils.h"
#include <math.h>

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
read_scene (GthreeRenderer *renderer,
            GthreeScene *scene,
            GthreeCamera *camera,
            GthreeRenderTarget *target,
            float *pixel)
{
  g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (renderer, scene, camera, NULL));
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
assert_face (const float *pixel, int face)
{
  for (int c = 0; c < 3; c++)
    {
      g_assert_true (isfinite (pixel[c]));
      if (face_colors[face][c])
        g_assert_cmpfloat (pixel[c], >, 0.3);
      else
        g_assert_cmpfloat (pixel[c], <, 0.1);
    }
}

static GLuint
environment_texture_name (GLint *program)
{
  glGetIntegerv (GL_CURRENT_PROGRAM, program);
  GLint location = glGetUniformLocation (*program, "envMap");
  g_assert_cmpint (location, >=, 0);
  GLint unit, active, texture;
  glGetUniformiv (*program, location, &unit);
  glGetIntegerv (GL_ACTIVE_TEXTURE, &active);
  glActiveTexture (GL_TEXTURE0 + unit);
  glGetIntegerv (GL_TEXTURE_BINDING_CUBE_MAP, &texture);
  glActiveTexture (active);
  return texture;
}

static void
assert_upstream_matrix (const char *uniform, gboolean image)
{
  /* three.js: transpose XYZ(10, 20, 30), then premultiply the image cubemap X flip. */
  const float expected[2][9] = { { 0.813797681, -0.469846310, 0.342020143, 0.543838142, 0.823172945,
                                   -0.163175911, -0.204874129, 0.318795778, 0.925416578 },
                                 { -0.813797681, -0.469846310, 0.342020143, -0.543838142,
                                   0.823172945, -0.163175911, 0.204874129, 0.318795778,
                                   0.925416578 } };
  GLint program;
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  GLint location = glGetUniformLocation (program, uniform);
  g_assert_cmpint (location, >=, 0);
  float matrix[9];
  glGetUniformfv (program, location, matrix);
  for (int i = 0; i < 9; i++)
    g_assert_cmpfloat_with_epsilon (matrix[i], expected[image][i], 0.00001);
}

static void
background_rotation (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  gboolean captured = GPOINTER_TO_INT (data);
  g_autoptr(GthreeTexture) texture = NULL;
  g_autoptr(GthreeRenderTarget) capture = NULL;
  if (captured)
    {
      capture = captured_cube (fixture->renderer);
      texture = g_object_ref (gthree_render_target_get_texture (capture));
    }
  else
    texture = image_cube ();
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_scene_set_background_texture (scene, texture);
  gthree_scene_set_environment_rotation_xyz (scene, 0, 90, 0);
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 100));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  float pixel[4];
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 5);
  gthree_scene_set_background_rotation_xyz (scene, 0, 90, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, captured ? 0 : 1);
  gthree_scene_set_background_rotation_xyz (scene, 90, 0, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 3);
  gthree_scene_set_background_rotation_xyz (scene, 10, 20, 30);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_upstream_matrix ("backgroundRotation", !captured);
  gthree_scene_set_background_rotation_xyz (scene, 0, 0, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 5);

  const guint8 rgba[] = { 64, 128, 192, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (rgba, sizeof rgba);
  g_autoptr(GthreeTexture) flat =
                gthree_texture_new_from_bytes (bytes, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  gthree_scene_set_background_texture (scene, flat);
  gthree_scene_set_background_rotation_xyz (scene, 10, 80, 30);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], rgba[c] / 255.f, 0.001);
}

static GthreeMaterial *
material_new (int type)
{
  GthreeMaterial *material;
  switch (type)
    {
    case 0:
      material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
      break;
    case 1:
      material = GTHREE_MATERIAL (gthree_mesh_lambert_material_new ());
      break;
    case 2:
      material = GTHREE_MATERIAL (gthree_mesh_phong_material_new ());
      break;
    default:
      material = type == 3 ? GTHREE_MATERIAL (gthree_mesh_standard_material_new ())
                           : GTHREE_MATERIAL (gthree_mesh_physical_material_new ());
      gthree_mesh_standard_material_set_metalness (GTHREE_MESH_STANDARD_MATERIAL (material), 1);
      gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material), 0);
      break;
    }
  return material;
}

static void
material_rotation (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  int flags = GPOINTER_TO_INT (data), type = flags & 7;
  gboolean captured = flags & 8, refraction = flags & 16;
  g_autoptr(GthreeRenderTarget) capture = NULL;
  g_autoptr(GthreeTexture) texture = NULL;
  if (captured)
    {
      capture = captured_cube (fixture->renderer);
      texture = g_object_ref (gthree_render_target_get_texture (capture));
    }
  else
    texture = image_cube ();
  if (refraction)
    gthree_texture_set_mapping (texture, GTHREE_MAPPING_CUBE_REFRACTION);
  g_autoptr(GthreeMaterial) material = material_new (type);
  g_object_set (material, "env-map", texture, NULL);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  graphene_vec3_t white;
  g_autoptr(GthreeAmbientLight) ambient =
                gthree_ambient_light_new (graphene_vec3_init (&white, 1, 1, 1));
  gthree_light_set_intensity (GTHREE_LIGHT (ambient), G_PI);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));
  gthree_scene_set_environment_rotation_xyz (scene, 0, 180, 0);
  gthree_scene_set_background_rotation_xyz (scene, 0, 180, 0);
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  float pixel[4];
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, refraction ? 5 : 4);
  GLint original_program;
  GLuint original_texture = environment_texture_name (&original_program);
  guint64 original_version = gthree_texture_get_image_version (texture, fixture->renderer);
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 0, 90, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, refraction ? 1 : (captured ? 1 : 0));
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 10, 20, 30);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_upstream_matrix ("envMapRotation", !captured && type < 3);
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 0, 0, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, refraction ? 5 : 4);
  GLint current_program;
  g_assert_cmpuint (environment_texture_name (&current_program), ==, original_texture);
  g_assert_cmpint (current_program, ==, original_program);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), ==,
                    original_version);
}

static void
scene_rotation (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeTexture) texture = image_cube ();
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_scene_set_environment (scene, texture);
  g_autoptr(GthreeMaterial) material = material_new (GPOINTER_TO_INT (data));
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 0, -90, 0);
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  float pixel[4];
  read_scene (fixture->renderer, scene, camera, target, pixel);
  if (GPOINTER_TO_INT (data) >= 3)
    assert_face (pixel, 4);
  gthree_scene_set_environment_rotation_xyz (scene, 0, 90, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  if (GPOINTER_TO_INT (data) >= 3)
    assert_face (pixel, 0);
  if (GPOINTER_TO_INT (data) < 3)
    {
      float rotated[4], original[4];
      memcpy (rotated, pixel, sizeof pixel);
      gthree_scene_set_environment_rotation_xyz (scene, 0, 0, 0);
      read_scene (fixture->renderer, scene, camera, target, original);
      float difference = 0;
      for (int c = 0; c < 3; c++)
        difference += fabsf (original[c] - rotated[c]);
      g_assert_cmpfloat (difference, >, 0.05);
      gthree_scene_set_environment_rotation_xyz (scene, 10, 20, 30);
      read_scene (fixture->renderer, scene, camera, target, pixel);
      assert_upstream_matrix ("envMapRotation", FALSE);
      return;
    }
  g_object_set (material, "env-map", texture, NULL);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 1);
  gthree_scene_set_environment_rotation_xyz (scene, 0, 180, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 1);
  gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (material), 0, 90, 0);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 0);
  g_object_set (material, "env-map", NULL, NULL);
  read_scene (fixture->renderer, scene, camera, target, pixel);
  assert_face (pixel, 5);
}

static void
shared_texture_rotations (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeTexture) texture = image_cube ();
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeMaterial) left_material = material_new (GPOINTER_TO_INT (data));
  g_autoptr(GthreeMaterial) right_material = material_new (GPOINTER_TO_INT (data));
  g_object_set (left_material, "env-map", texture, NULL);
  g_object_set (right_material, "env-map", texture, NULL);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (1, 2, 1, 1);
  g_autoptr(GthreeMesh) left = gthree_mesh_new (geometry, left_material);
  g_autoptr(GthreeMesh) right = gthree_mesh_new (geometry, right_material);
  gthree_object_set_position_xyz (GTHREE_OBJECT (left), -0.5, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (right), 0.5, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (left));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (right));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  for (int frame = 0; frame < 3; frame++)
    {
      gboolean swapped = frame == 1;
      gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (left_material), 0,
                                                     swapped ? 90 : 0, 0);
      gthree_mesh_material_set_env_map_rotation_xyz (GTHREE_MESH_MATERIAL (right_material), 0,
                                                     swapped ? 0 : 90, 0);
      float pixel[4];
      read_scene (fixture->renderer, scene, camera, target, pixel);
      glReadPixels (2, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      assert_face (pixel, swapped ? 0 : 4);
      glReadPixels (6, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      assert_face (pixel, swapped ? 4 : 0);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/rotation/background/image", Fixture, GINT_TO_POINTER (FALSE), setup,
              background_rotation, teardown);
  g_test_add ("/rotation/background/captured", Fixture, GINT_TO_POINTER (TRUE), setup,
              background_rotation, teardown);
  const char *names[] = { "basic", "lambert", "phong", "standard", "physical" };
  for (int type = 0; type < 5; type++)
    for (int captured = 0; captured < 2; captured++)
      {
        g_autofree char *path = g_strdup_printf ("/rotation/material/%s/%s", names[type],
                                                 captured ? "captured" : "image");
        g_test_add (path, Fixture, GINT_TO_POINTER (type | (captured ? 8 : 0)), setup,
                    material_rotation, teardown);
      }
  for (int type = 0; type < 3; type++)
    {
      g_autofree char *path = g_strdup_printf ("/rotation/refraction/%s", names[type]);
      g_test_add (path, Fixture, GINT_TO_POINTER (type | 16), setup, material_rotation, teardown);
    }
  g_test_add ("/rotation/scene/lambert", Fixture, GINT_TO_POINTER (1), setup, scene_rotation,
              teardown);
  g_test_add ("/rotation/scene/phong", Fixture, GINT_TO_POINTER (2), setup, scene_rotation,
              teardown);
  g_test_add ("/rotation/scene/standard", Fixture, GINT_TO_POINTER (3), setup, scene_rotation,
              teardown);
  g_test_add ("/rotation/scene/physical", Fixture, GINT_TO_POINTER (4), setup, scene_rotation,
              teardown);
  g_test_add ("/rotation/shared-texture/basic", Fixture, GINT_TO_POINTER (0), setup,
              shared_texture_rotations, teardown);
  g_test_add ("/rotation/shared-texture/standard", Fixture, GINT_TO_POINTER (3), setup,
              shared_texture_rotations, teardown);
  return g_test_run ();
}
