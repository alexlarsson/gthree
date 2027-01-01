#include "resource-test-utils.h"

static void
render_pixel (Fixture *fixture, GthreeScene *scene, GthreeCamera *camera, float pixel[4])
{
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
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

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/light-probes/lighting", Fixture, NULL, setup, probe_lighting, teardown);
  return g_test_run ();
}
