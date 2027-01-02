#include "resource-test-utils.h"

static void
render_pixel (Fixture *fixture, GthreeScene *scene, GthreeCamera *camera, float pixel[4])
{
  g_autoptr(GError) error = NULL;
  gboolean rendered = gthree_renderer_render (fixture->renderer, scene, camera, &error);
  g_assert_no_error (error);
  g_assert_true (rendered);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
probe_lighting (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshLambertMaterial) material = gthree_mesh_lambert_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (9, 9);
  g_autoptr(GthreeLightProbe) first = gthree_light_probe_new ();
  g_autoptr(GthreeLightProbe) second = gthree_light_probe_new ();
  graphene_vec3_t coefficient;
  float pixel[4], expected[3];

  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  gthree_light_probe_set_coefficient (first, 0, graphene_vec3_init (&coefficient, 2, 1, 0.5));
  gthree_light_probe_set_coefficient (second, 2, graphene_vec3_init (&coefficient, 0.5, 1, 2));
  gthree_light_set_intensity (GTHREE_LIGHT (second), 0.5);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (first));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (second));

  for (int c = 0; c < 3; c++)
    {
      float low = (float[]){ 2, 1, 0.5 }[c];
      float high = (float[]){ 0.5, 1, 2 }[c];
      expected[c] = (0.886227f * low + 0.511664f * high) / G_PI;
    }
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], expected[c], 0.002);

  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 2, 1, 4);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 0, 0);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], expected[c], 0.002);

  gthree_object_set_visible (GTHREE_OBJECT (second), FALSE);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 2 * 0.886227 / G_PI, 0.002);
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (first));
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat (pixel[0], ==, 0);
  g_assert_cmpfloat (pixel[1], ==, 0);
  g_assert_cmpfloat (pixel[2], ==, 0);
}

static void
cube_texture_projection (void)
{
  const int size = 4;
  const gsize stride = size * 4;
  GBytes *faces[6];
  for (int face = 0; face < 6; face++)
    {
      guint8 pixels[4 * 4 * 4] = { 0 };
      for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
          {
            guint8 *pixel = pixels + y * stride + x * 3;
            pixel[0] = face == 0 ? 255 : 0;
            pixel[1] = 128;
            pixel[2] = 0;
          }
      faces[face] = g_bytes_new (pixels, sizeof pixels);
    }
  g_autoptr(GthreeCubeTexture) texture = gthree_cube_texture_new_from_bytes (
      faces, size, stride, GTHREE_MEMORY_FORMAT_R8G8B8);
  for (int face = 0; face < 6; face++)
    g_bytes_unref (faces[face]);
  gthree_texture_set_encoding (GTHREE_TEXTURE (texture), GTHREE_ENCODING_FORMAT_SRGB);

  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLightProbe) probe = gthree_light_probe_new_from_cube_texture (texture, &error);
  g_assert_no_error (error);
  g_assert_nonnull (probe);
  graphene_vec3_t coefficient;
  gthree_light_probe_get_coefficient (probe, 0, &coefficient);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&coefficient), sqrt (4 * G_PI) / 6, 0.0001);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_y (&coefficient), 0.2158605 * sqrt (4 * G_PI),
                                  0.0001);
  gthree_light_probe_get_coefficient (probe, 3, &coefficient);
  g_assert_cmpfloat (graphene_vec3_get_x (&coefficient), <, -0.5);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_y (&coefficient), 0, 0.0001);
}

static void
cube_target_projection (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeRenderTarget) capture = gthree_render_target_new_cube (4);
  g_autoptr(GError) error = NULL;
  GthreeMemoryFormat format = GPOINTER_TO_INT (data);
  gthree_render_target_set_texture_format (capture, format);
  for (int face = 0; face < 6; face++)
    {
      graphene_vec3_t color;
      g_assert_true (
          gthree_renderer_set_render_target (fixture->renderer, capture, face, 0, &error));
      g_assert_no_error (error);
      gthree_renderer_set_clear_color (fixture->renderer,
                                       graphene_vec3_init (&color, face == 0 ? 1 : 0, 0, 0));
      gthree_renderer_clear_color (fixture->renderer);
    }

  g_autoptr(GthreeLightProbe) probe =
                gthree_light_probe_new_from_render_target (fixture->renderer, capture, &error);
  g_assert_no_error (error);
  g_assert_nonnull (probe);
  graphene_vec3_t coefficient;
  gthree_light_probe_get_coefficient (probe, 0, &coefficient);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&coefficient), sqrt (4 * G_PI) / 6, 0.0001);
  gthree_light_probe_get_coefficient (probe, 3, &coefficient);
  g_assert_cmpfloat (graphene_vec3_get_x (&coefficient), >, 0.5);
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == capture);
  g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 5);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
scene_projection (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeRenderTarget) saved = gthree_render_target_new (9, 9);
  g_autoptr(GError) error = NULL;
  graphene_vec3_t color, coefficient;
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 4, 2, 1));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, saved, 0, 0, NULL));
  gthree_renderer_set_autoclear (fixture->renderer, FALSE);
  GLint framebuffer, current;
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &framebuffer);

  g_autoptr(GthreeLightProbe) probe = gthree_light_probe_new_from_scene (fixture->renderer, scene,
                                                                         NULL, 0.1, 10, 0, &error);
  g_assert_no_error (error);
  g_assert_nonnull (probe);
  gthree_light_probe_get_coefficient (probe, 0, &coefficient);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&coefficient), 4 * sqrt (4 * G_PI), 0.0001);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_y (&coefficient), 2 * sqrt (4 * G_PI), 0.0001);
  for (int i = 1; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
    {
      gthree_light_probe_get_coefficient (probe, i, &coefficient);
      g_assert_cmpfloat_with_epsilon (graphene_vec3_length (&coefficient), 0, 0.0001);
    }
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &current);
  g_assert_cmpint (current, ==, framebuffer);
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);
  g_assert_false (gthree_renderer_get_autoclear (fixture->renderer));
}

static void
probe_grid_lighting (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshLambertMaterial) material = gthree_mesh_lambert_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (9, 9);
  g_autoptr(GError) error = NULL;
  graphene_box_t bounds;
  graphene_point3d_t minimum = { -0.8f, -0.8f, -1 };
  graphene_point3d_t maximum = { 0.8f, 0.8f, 1 };
  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS] = { 0 };
  float pixel[4];
  float weight = 0.886227f / G_PI;

  g_autoptr(GthreeLightProbeGrid) grid = gthree_light_probe_grid_new (
      graphene_box_init (&bounds, &minimum, &maximum), 2, 2, 2, &error);
  g_assert_no_error (error);
  g_assert_nonnull (grid);

  for (int z = 0; z < 2; z++)
    for (int y = 0; y < 2; y++)
      for (int x = 0; x < 2; x++)
        {
          graphene_vec3_init (&coefficients[0], 1 + x, 1 + y, 1 + z);
          gthree_light_probe_grid_set_probe_coefficients (grid, x, y, z, coefficients);
        }

  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (grid));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], 1.5 * weight, 0.002);
  glReadPixels (0, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat (pixel[0], ==, 0);

  minimum = (graphene_point3d_t){ -0.2f, -0.2f, -1 };
  maximum = (graphene_point3d_t){ 0.2f, 0.2f, 1 };
  g_autoptr(GthreeLightProbeGrid) high = gthree_light_probe_grid_new (
      graphene_box_init (&bounds, &minimum, &maximum), 1, 1, 1, &error);
  g_assert_no_error (error);
  g_assert_nonnull (high);
  graphene_point3d_t position;
  gthree_light_probe_grid_get_probe_position (high, 0, 0, 0, &position);
  g_assert_cmpfloat (position.x, ==, 0);
  graphene_vec3_init (&coefficients[0], 4, 0, 0);
  graphene_vec3_init (&coefficients[2], 0, -1, 0);
  gthree_light_probe_grid_set_probe_coefficients (high, 0, 0, 0, coefficients);
  gthree_light_set_intensity (GTHREE_LIGHT (high), 0.5);
  gthree_light_probe_grid_set_priority (high, 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (high), 0.35f, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (high));

  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 1.5 * weight, 0.002);
  glReadPixels (6, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 2 * weight, 0.002);
  g_assert_cmpfloat (pixel[1], ==, 0);

  gthree_light_probe_grid_set_priority (high, -1);
  render_pixel (fixture, scene, camera, pixel);
  glReadPixels (6, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[1], 1.5 * weight, 0.002);

  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 2, 1, 4);
  gthree_object_look_at_xyz (GTHREE_OBJECT (camera), 0, 0, 0);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], 1.5 * weight, 0.002);
}

static void
probe_grid_cell_sampling (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  graphene_box_t bounds;
  graphene_box_init (&bounds, &GRAPHENE_POINT3D_INIT (-1, -1, 0.2),
                     &GRAPHENE_POINT3D_INIT (1, 1, 1.8));
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeLightProbeGrid) grid =
                gthree_light_probe_grid_new_full (&bounds, 2, 1, 2, TRUE, 0.5, &error);
  g_assert_no_error (error);
  graphene_point3d_t probe;
  gthree_light_probe_grid_get_probe_position (grid, 0, 0, 0, &probe);
  g_assert_cmpfloat_with_epsilon (probe.x, -0.5, 0.0001);
  g_assert_cmpfloat_with_epsilon (probe.y, 0, 0.0001);
  g_assert_cmpfloat_with_epsilon (probe.z, 0.6, 0.0001);
  gthree_light_probe_grid_get_probe_position (grid, 1, 0, 1, &probe);
  g_assert_cmpfloat_with_epsilon (probe.x, 0.5, 0.0001);
  g_assert_cmpfloat_with_epsilon (probe.z, 1.4, 0.0001);

  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS] = { 0 };
  for (int z = 0; z < 2; z++)
    for (int x = 0; x < 2; x++)
      {
        graphene_vec3_init (&coefficients[0], 1 + x, 1 + z, 0);
        gthree_light_probe_grid_set_probe_coefficients (grid, x, 0, z, coefficients);
      }

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshLambertMaterial) material = gthree_mesh_lambert_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (9, 9);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (grid));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  float pixel[4], weight = 0.886227f / G_PI;
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[0], 1.5 * weight, 0.002);
  g_assert_cmpfloat_with_epsilon (pixel[1], weight, 0.002);

  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), 0, 0, 0.6);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat_with_epsilon (pixel[1], 1.5 * weight, 0.002);

  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), 0, 0, -0.3);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat (pixel[1], ==, 0);
}

static void
probe_grid_bake (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeRenderTarget) saved = gthree_render_target_new (9, 9);
  g_autoptr(GthreeGeometry) box = gthree_geometry_new_box (0.3f, 0.3f, 0.3f, 1, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) red = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMeshBasicMaterial) blue = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) left = gthree_mesh_new (box, GTHREE_MATERIAL (red));
  g_autoptr(GthreeMesh) right = gthree_mesh_new (box, GTHREE_MATERIAL (blue));
  g_autoptr(GError) error = NULL;
  graphene_box_t bounds;
  graphene_point3d_t minimum = { -1, -0.5f, -0.5f };
  graphene_point3d_t maximum = { 1, 0.5f, 0.5f };
  graphene_vec3_t color, previous, baked;
  g_autoptr(GthreeLightProbeGrid) grid = gthree_light_probe_grid_new (
      graphene_box_init (&bounds, &minimum, &maximum), 2, 1, 1, &error);
  g_assert_no_error (error);
  g_assert_nonnull (grid);

  g_autoptr(GthreeGroup) parent = gthree_group_new ();
  gthree_object_set_position_xyz (GTHREE_OBJECT (parent), 4, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (parent));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (grid));
  gthree_mesh_basic_material_set_color (red, graphene_vec3_init (&color, 4, 0, 0));
  gthree_mesh_basic_material_set_color (blue, graphene_vec3_init (&color, 0, 0, 4));
  gthree_object_set_position_xyz (GTHREE_OBJECT (left), 2.55f, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (right), 5.45f, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (left));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (right));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, saved, 0, 0, &error));
  g_assert_no_error (error);

  g_assert_true (
      gthree_light_probe_grid_bake (grid, fixture->renderer, scene, 0.1, 0.8, 8, &error));
  g_assert_no_error (error);
  gthree_light_probe_grid_get_probe_coefficient (grid, 0, 0, 0, 0, &previous);
  g_assert_cmpfloat (graphene_vec3_get_x (&previous), >, 0.1);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_z (&previous), 0, 0.0001);
  gthree_light_probe_grid_get_probe_coefficient (grid, 1, 0, 0, 0, &baked);
  g_assert_cmpfloat (graphene_vec3_get_z (&baked), >, 0.1);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&baked), 0, 0.0001);
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);

  g_autoptr(GthreeShader) shader =
                gthree_shader_new (NULL, NULL, NULL, "void main() { invalid_fragment; }");
  g_autoptr(GthreeShaderMaterial) invalid = gthree_shader_material_new (shader);
  gthree_mesh_set_material (right, 0, GTHREE_MATERIAL (invalid));
  gthree_mesh_basic_material_set_color (red, graphene_vec3_init (&color, 0, 4, 0));
  g_assert_false (
      gthree_light_probe_grid_bake (grid, fixture->renderer, scene, 0.1, 0.8, 8, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_SHADER);
  g_clear_error (&error);
  gthree_light_probe_grid_get_probe_coefficient (grid, 0, 0, 0, 0, &baked);
  g_assert_true (graphene_vec3_equal (&baked, &previous));
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == saved);

  gthree_mesh_set_material (right, 0, GTHREE_MATERIAL (blue));
  g_assert_true (
      gthree_light_probe_grid_bake (grid, fixture->renderer, scene, 0.1, 0.8, 8, &error));
  g_assert_no_error (error);
  gthree_light_probe_grid_get_probe_coefficient (grid, 0, 0, 0, 0, &baked);
  g_assert_cmpfloat (graphene_vec3_get_y (&baked), >, 0.1);
  g_assert_cmpfloat_with_epsilon (graphene_vec3_get_x (&baked), 0, 0.0001);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/light-probes/lighting", Fixture, NULL, setup, probe_lighting, teardown);
  g_test_add_func ("/light-probes/cube-texture", cube_texture_projection);
  g_test_add ("/light-probes/cube-target/rgba8", Fixture,
              GINT_TO_POINTER (GTHREE_MEMORY_FORMAT_R8G8B8A8), setup, cube_target_projection,
              teardown);
  g_test_add ("/light-probes/cube-target/rgba16f", Fixture,
              GINT_TO_POINTER (GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT), setup,
              cube_target_projection, teardown);
  g_test_add ("/light-probes/scene", Fixture, NULL, setup, scene_projection, teardown);
  g_test_add ("/light-probes/grid", Fixture, NULL, setup, probe_grid_lighting, teardown);
  g_test_add ("/light-probes/grid-cell-sampling", Fixture, NULL, setup, probe_grid_cell_sampling,
              teardown);
  g_test_add ("/light-probes/grid-bake", Fixture, NULL, setup, probe_grid_bake, teardown);
  return g_test_run ();
}
