#include "resource-test-utils.h"
#include <math.h>

static void
render_pixel (Fixture *fixture, GthreeScene *scene, GthreeCamera *camera, float pixel[4])
{
  float pixels[9 * 9 * 4];
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  glReadPixels (0, 0, 9, 9, GL_RGBA, GL_FLOAT, pixels);
  for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
    g_assert_true (isfinite (pixels[i]));
  memcpy (pixel, pixels + 4 * (4 * 9 + 4), 4 * sizeof (float));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static GthreeScene *
create_scene (gboolean physical,
              GthreeCamera **camera,
              GthreeRectAreaLight **light,
              GthreeMesh **mesh)
{
  graphene_vec3_t color;
  GthreeScene *scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshStandardMaterial) material =
                physical ? GTHREE_MESH_STANDARD_MATERIAL (gthree_mesh_physical_material_new ())
                         : gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_roughness (material, 0.4);
  gthree_mesh_standard_material_set_metalness (material, 0.35);
  if (physical)
    gthree_mesh_physical_material_set_clearcoat (GTHREE_MESH_PHYSICAL_MATERIAL (material), 1);
  *mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (*mesh));
  *camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 20));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 0, 5);
  *light = gthree_rect_area_light_new (graphene_vec3_init (&color, 0.75, 0.5, 0.25), 4, 2, 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (*light), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (*light));
  return scene;
}

static void
lighting_response (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRectAreaLight) light = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  float baseline[4], pixel[4];

  if (!fixture->renderer)
    return;

  scene = create_scene (GPOINTER_TO_INT (data), &camera, &light, &mesh);
  target = gthree_render_target_new (9, 9);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  render_pixel (fixture, scene, camera, baseline);
  g_assert_cmpfloat (baseline[2], >, 0.01);
  g_assert_cmpfloat_with_epsilon (baseline[0], 3 * baseline[2], 0.001);
  g_assert_cmpfloat_with_epsilon (baseline[1], 2 * baseline[2], 0.001);

  gthree_light_set_intensity (GTHREE_LIGHT (light), 8);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], 2 * baseline[c], 0.001);
  gthree_light_set_intensity (GTHREE_LIGHT (light), 4);

  g_object_set (light, "width", 4.f, NULL);
  g_assert_cmpfloat (gthree_rect_area_light_get_width (light), ==, 4);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat (pixel[0], >, baseline[0]);
  gthree_rect_area_light_set_width (light, 2);
  g_object_set (light, "height", 2.f, NULL);
  g_assert_cmpfloat (gthree_rect_area_light_get_height (light), ==, 2);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpfloat (pixel[0], >, baseline[0]);

  gthree_rect_area_light_set_height (light, 0);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat (pixel[c], ==, 0);
  gthree_rect_area_light_set_height (light, 1);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (light), 0, 180, 0);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat (pixel[c], ==, 0);

  gthree_object_look_at_xyz (GTHREE_OBJECT (light), 0, 0, 0);
  gthree_object_set_scale_xyz (GTHREE_OBJECT (light), 4, 0.5, 2);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], baseline[c], 0.001);

  graphene_vec3_t color;
  g_autoptr(GthreeRectAreaLight) other =
                gthree_rect_area_light_new (graphene_vec3_init (&color, 0.75, 0.5, 0.25), 4, 2, 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (other), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (other));
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], 2 * baseline[c], 0.001);

  GthreeMeshStandardMaterial *material =
      GTHREE_MESH_STANDARD_MATERIAL (gthree_mesh_get_material (mesh, 0));
  const float roughness[] = { 0.05, 0.4, 1 };
  gthree_mesh_standard_material_set_metalness (material, 1);
  for (guint i = 0; i < G_N_ELEMENTS (roughness); i++)
    {
      gthree_mesh_standard_material_set_roughness (material, roughness[i]);
      render_pixel (fixture, scene, camera, pixel);
      g_assert_cmpfloat (pixel[2], >, 0.01);
    }
}

typedef struct {
  GthreeCamera *camera;
  GthreeRenderTarget *target;
  gboolean rendering;
  guint calls;
} NestedRender;

static void
render_nested (GthreeObject *object,
               GthreeRenderer *renderer,
               GthreeScene *scene,
               GthreeCamera *camera,
               gpointer data)
{
  NestedRender *nested = data;
  if (nested->rendering)
    return;
  nested->rendering = TRUE;
  nested->calls++;
  g_autoptr(GthreeRenderTarget) saved = g_object_ref (gthree_renderer_get_render_target (renderer));
  g_assert_true (gthree_renderer_set_render_target (renderer, nested->target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (renderer, scene, nested->camera, NULL));
  g_assert_true (gthree_renderer_set_render_target (renderer, saved, 0, 0, NULL));
  nested->rendering = FALSE;
}

static void
nested_lighting (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRectAreaLight) light = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeRenderTarget) nested_target = NULL;
  g_autoptr(GthreeCamera) nested_camera = NULL;
  float expected[4], pixel[4];

  if (!fixture->renderer)
    return;

  scene = create_scene (TRUE, &camera, &light, &mesh);
  target = gthree_render_target_new (9, 9);
  nested_target = gthree_render_target_new (9, 9);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  nested_camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 20));
  gthree_object_set_position_xyz (GTHREE_OBJECT (nested_camera), 4, 0, 5);
  gthree_object_look_at_xyz (GTHREE_OBJECT (nested_camera), 0, 0, 0);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  render_pixel (fixture, scene, camera, expected);
  g_autoptr(GthreeGroup) parent = gthree_group_new ();
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (mesh));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (light));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (camera));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (parent));
  gthree_object_set_position_xyz (GTHREE_OBJECT (parent), 2, -1, 0.5);
  gthree_object_set_rotation_xyz (GTHREE_OBJECT (parent), 20, 35, 10);
  render_pixel (fixture, scene, camera, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], expected[c], 0.001);
  NestedRender nested = { nested_camera, nested_target, FALSE, 0 };
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), render_nested, &nested, NULL);
  render_pixel (fixture, scene, camera, pixel);
  g_assert_cmpuint (nested.calls, ==, 1);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], expected[c], 0.001);
}

static void
lookup_lifetime (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRectAreaLight) light = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  const char *names[] = { "ltc_1", "ltc_2" };
  GLint program, handles[2];
  float pixel[4];

  if (!fixture->renderer)
    return;

  scene = create_scene (FALSE, &camera, &light, &mesh);
  target = gthree_render_target_new (9, 9);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  render_pixel (fixture, scene, camera, pixel);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  for (guint i = 0; i < G_N_ELEMENTS (names); i++)
    {
      GLint unit, min_filter, mag_filter;
      GLint location = glGetUniformLocation (program, names[i]);
      g_assert_cmpint (location, >=, 0);
      glGetUniformiv (program, location, &unit);
      glActiveTexture (GL_TEXTURE0 + unit);
      glGetIntegerv (GL_TEXTURE_BINDING_2D, &handles[i]);
      g_assert_true (glIsTexture (handles[i]));
      glGetTexParameteriv (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &min_filter);
      glGetTexParameteriv (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &mag_filter);
      g_assert_cmpint (min_filter, ==, GL_LINEAR);
      g_assert_cmpint (mag_filter, ==, GL_NEAREST);
      if (epoxy_is_desktop_gl ())
        {
          GLint width, format;
          glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
          glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
          g_assert_cmpint (width, ==, 64);
          g_assert_cmpint (format, ==, GL_RGBA16F);
        }
    }
  g_assert_cmpint (handles[0], !=, handles[1]);
  gthree_renderer_unrealize (fixture->renderer);
  for (guint i = 0; i < G_N_ELEMENTS (handles); i++)
    g_assert_false (glIsTexture (handles[i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/area-lights/standard", Fixture, GINT_TO_POINTER (FALSE), setup, lighting_response,
              teardown);
  g_test_add ("/area-lights/physical", Fixture, GINT_TO_POINTER (TRUE), setup, lighting_response,
              teardown);
  g_test_add ("/area-lights/nested", Fixture, NULL, setup, nested_lighting, teardown);
  g_test_add ("/area-lights/lookup-lifetime", Fixture, NULL, setup, lookup_lifetime, teardown);
  return g_test_run ();
}
