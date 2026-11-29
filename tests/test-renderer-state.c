#include "resource-test-utils.h"

typedef struct {
  GthreeRenderer *renderer;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreeRenderTarget *target;
  guint calls;
} NestedRender;

static void
render_nested (GthreeObject *object, GthreeScene *scene, GthreeCamera *camera)
{
  NestedRender *nested = g_object_get_data (G_OBJECT (object), "nested-render");
  g_autoptr(GthreeRenderTarget) saved = NULL;
  int face = gthree_renderer_get_active_cube_face (nested->renderer);
  int mip = gthree_renderer_get_active_mipmap_level (nested->renderer);
  g_set_object (&saved, gthree_renderer_get_render_target (nested->renderer));
  nested->calls++;
  gthree_renderer_set_render_target (nested->renderer, nested->target, 0, 0);
  gthree_renderer_render (nested->renderer, nested->scene, nested->camera);
  gthree_renderer_set_render_target (nested->renderer, saved, face, mip);
}

static void
nested_blending (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) outer = NULL;
  g_autoptr(GthreeScene) inner = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) opaque = NULL;
  g_autoptr(GthreeMeshBasicMaterial) additive = NULL;
  g_autoptr(GthreeMesh) outer_mesh = NULL;
  g_autoptr(GthreeMesh) inner_mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeRenderTarget) nested_target = NULL;
  graphene_vec3_t color;
  guint8 expected[4], actual[4];

  if (!fixture->renderer)
    return;

  outer = gthree_scene_new ();
  inner = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  opaque = gthree_mesh_basic_material_new ();
  additive = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (opaque, graphene_vec3_init (&color, 0, 0.2, 0));
  gthree_material_set_is_transparent (GTHREE_MATERIAL (additive), TRUE);
  gthree_material_set_blend_mode (GTHREE_MATERIAL (additive), GTHREE_BLEND_ADDITIVE, 0, 0, 0);
  outer_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (opaque));
  inner_mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (additive));
  gthree_object_add_child (GTHREE_OBJECT (outer), GTHREE_OBJECT (outer_mesh));
  gthree_object_add_child (GTHREE_OBJECT (inner), GTHREE_OBJECT (inner_mesh));
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 0.2, 0, 0));
  target = gthree_render_target_new (32, 32);
  nested_target = gthree_render_target_new (8, 8);
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_renderer_render (fixture->renderer, outer, camera);
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, expected);
  g_assert_cmpint (expected[0], ==, 0);
  g_assert_cmpint (expected[1], >, 0);

  NestedRender nested = { fixture->renderer, inner, camera, nested_target, 0 };
  g_object_set_data (G_OBJECT (outer_mesh), "nested-render", &nested);
  gthree_object_set_before_render_callback (GTHREE_OBJECT (outer_mesh), render_nested);
  gthree_renderer_render (fixture->renderer, outer, camera);
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpuint (nested.calls, ==, 1);
  g_assert_cmpmem (actual, sizeof actual, expected, sizeof expected);
  g_assert_false (glIsEnabled (GL_BLEND));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/renderer-state/nested-blending", Fixture, NULL, setup, nested_blending, teardown);
  return g_test_run ();
}
