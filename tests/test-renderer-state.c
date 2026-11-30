#include "resource-test-utils.h"

typedef struct {
  GthreeRenderer *renderer;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreeRenderTarget *target;
  guint calls;
} NestedRender;

static void
render_nested (GthreeObject *object,
               GthreeRenderer *renderer,
               GthreeScene *scene,
               GthreeCamera *camera,
               gpointer user_data)
{
  NestedRender *nested = user_data;
  g_autoptr(GthreeRenderTarget) saved = NULL;
  int face = gthree_renderer_get_active_cube_face (nested->renderer);
  int mip = gthree_renderer_get_active_mipmap_level (nested->renderer);
  g_set_object (&saved, gthree_renderer_get_render_target (nested->renderer));
  nested->calls++;
  g_assert_true (gthree_renderer_set_render_target (nested->renderer, nested->target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (nested->renderer, nested->scene, nested->camera, NULL));
  g_assert_true (gthree_renderer_set_render_target (nested->renderer, saved, face, mip, NULL));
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
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, outer, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, expected);
  g_assert_cmpint (expected[0], ==, 0);
  g_assert_cmpint (expected[1], >, 0);

  NestedRender nested = { fixture->renderer, inner, camera, nested_target, 0 };
  gthree_object_set_before_render_callback (GTHREE_OBJECT (outer_mesh), render_nested, &nested,
                                            NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, outer, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpuint (nested.calls, ==, 1);
  g_assert_cmpmem (actual, sizeof actual, expected, sizeof expected);
  g_assert_false (glIsEnabled (GL_BLEND));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static GthreeScene *
new_transmission_scene (GthreeCamera **camera)
{
  GthreeScene *scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshPhysicalMaterial) material = gthree_mesh_physical_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  graphene_vec3_t white;
  graphene_vec3_init (&white, 1, 1, 1);
  g_autoptr(GthreeAmbientLight) ambient = gthree_ambient_light_new (&white);
  gthree_mesh_standard_material_set_color (GTHREE_MESH_STANDARD_MATERIAL (material), &white);
  gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material), 0);
  gthree_mesh_physical_material_set_transmission (material, 1);
  gthree_mesh_physical_material_set_ior (material, 1);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 0, 3);
  return scene;
}

static GthreeTexture *
solid_background (const guint8 color[4], gboolean cube)
{
  g_autoptr(GBytes) bytes = g_bytes_new (color, 4);
  if (cube)
    {
      GBytes *faces[6] = { bytes, bytes, bytes, bytes, bytes, bytes };
      return GTHREE_TEXTURE (
          gthree_cube_texture_new_from_bytes (faces, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8));
    }
  return gthree_texture_new_from_bytes (bytes, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
}

static void
nested_background (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeScene) outer = NULL;
  g_autoptr(GthreeScene) inner = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) trigger = NULL;
  g_autoptr(GthreeTexture) red = NULL;
  g_autoptr(GthreeTexture) blue = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeRenderTarget) nested_target = NULL;
  const guint8 red_pixel[4] = { 255, 0, 0, 255 };
  const guint8 blue_pixel[4] = { 0, 0, 255, 255 };
  guint8 expected[4], actual[4];

  if (!fixture->renderer)
    return;

  outer = new_transmission_scene (&camera);
  inner = gthree_scene_new ();
  red = solid_background (red_pixel, GPOINTER_TO_INT (data));
  blue = solid_background (blue_pixel, GPOINTER_TO_INT (data));
  gthree_scene_set_background_texture (outer, red);
  gthree_scene_set_background_texture (inner, blue);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  trigger = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (trigger), 100, 0, 0);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (trigger), FALSE);
  gthree_object_add_child (GTHREE_OBJECT (outer), GTHREE_OBJECT (trigger));
  target = gthree_render_target_new (32, 32);
  nested_target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, outer, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, expected);
  g_assert_cmpmem (expected, sizeof expected, red_pixel, sizeof red_pixel);

  NestedRender nested = { fixture->renderer, inner, camera, nested_target, 0 };
  gthree_object_set_before_render_callback (GTHREE_OBJECT (trigger), render_nested, &nested, NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, outer, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpuint (nested.calls, ==, 2);
  g_assert_cmpmem (actual, sizeof actual, expected, sizeof expected);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
transmission_target (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  int mip = GPOINTER_TO_INT (data);
  GLint face, level;

  if (!fixture->renderer)
    return;

  scene = new_transmission_scene (&camera);
  target = gthree_render_target_new_cube (32);
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  for (int i = 0; i < 6; i++)
    {
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, i, 0, NULL));
      gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
    }
  gthree_render_target_update_mipmap (target, fixture->renderer);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 4, mip, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == target);
  g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
  g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, mip);
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                         GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE, &face);
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                         GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &level);
  g_assert_cmphex (face, ==, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);
  g_assert_cmpint (level, ==, mip);
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
transmission_override (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_vec3_t red;
  guint8 actual[4];
  const guint8 expected[4] = { 255, 0, 0, 255 };

  if (!fixture->renderer)
    return;

  scene = new_transmission_scene (&camera);
  material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&red, 1, 0, 0));
  gthree_scene_set_override_material (scene, GTHREE_MATERIAL (material));
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, sizeof actual, expected, sizeof expected);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
try_shutdown_during_render (GthreeObject *object,
                            GthreeRenderer *renderer,
                            GthreeScene *scene,
                            GthreeCamera *camera,
                            gpointer user_data)
{
  g_test_expect_message (NULL, G_LOG_LEVEL_CRITICAL, "*render_nesting_depth == 0*");
  gthree_renderer_unrealize (renderer);
  g_test_assert_expected_messages ();
  g_assert_true (gthree_renderer_is_active (renderer));
}

static void
reentrant_shutdown (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  guint8 actual[4];
  const guint8 white[4] = { 255, 255, 255, 255 };

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), try_shutdown_during_render, NULL,
                                            NULL);
  target = gthree_render_target_new (16, 16);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, sizeof actual, white, sizeof white);
  g_assert_true (gthree_renderer_is_active (fixture->renderer));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (gthree_renderer_is_active (fixture->renderer));
}

typedef struct {
  GthreeRenderer *renderer;
  GthreeScene *scene;
  GthreeCamera *camera;
  int calls;
  int destroyed;
  gboolean clear;
} CallbackData;

static void
callback_data_destroy (gpointer data)
{
  ((CallbackData *) data)->destroyed++;
}

static void
before_render_context (GthreeObject *object,
                       GthreeRenderer *renderer,
                       GthreeScene *scene,
                       GthreeCamera *camera,
                       gpointer user_data)
{
  CallbackData *data = user_data;
  g_assert_true (renderer == data->renderer);
  g_assert_true (scene == data->scene);
  g_assert_true (camera == data->camera);
  g_assert_cmpint (data->destroyed, ==, 0);
  data->calls++;
  if (data->clear)
    gthree_object_set_before_render_callback (object, NULL, NULL, NULL);
  g_assert_cmpint (data->destroyed, ==, 0);
}

static void
callback_lifetime (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMaterial) material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, material);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (4, 4);

  if (!fixture->renderer)
    return;

  g_autoptr(GthreeRenderer) other = gthree_renderer_new (NULL);
  CallbackData first = { fixture->renderer, scene, camera, 0, 0, TRUE };
  CallbackData second = { other, scene, camera, 0, 0, FALSE };
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), before_render_context, &first,
                                            callback_data_destroy);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpint (first.calls, ==, 1);
  g_assert_cmpint (first.destroyed, ==, 1);
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), before_render_context, &second,
                                            callback_data_destroy);
  g_assert_true (gthree_renderer_set_render_target (other, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (other, scene, camera, NULL));
  g_assert_cmpint (second.calls, ==, 1);
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_clear_object (&mesh);
  g_assert_cmpint (second.destroyed, ==, 1);
  gthree_renderer_unrealize (other);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/renderer-state/callback-lifetime", Fixture, NULL, setup, callback_lifetime,
              teardown);
  g_test_add ("/renderer-state/nested-blending", Fixture, NULL, setup, nested_blending, teardown);
  g_test_add ("/renderer-state/nested-background-2d", Fixture, GINT_TO_POINTER (FALSE), setup,
              nested_background, teardown);
  g_test_add ("/renderer-state/nested-background-cube", Fixture, GINT_TO_POINTER (TRUE), setup,
              nested_background, teardown);
  g_test_add ("/renderer-state/transmission-face", Fixture, GINT_TO_POINTER (0), setup,
              transmission_target, teardown);
  g_test_add ("/renderer-state/transmission-mip", Fixture, GINT_TO_POINTER (1), setup,
              transmission_target, teardown);
  g_test_add ("/renderer-state/transmission-override", Fixture, NULL, setup, transmission_override,
              teardown);
  g_test_add ("/renderer-state/reentrant-shutdown", Fixture, NULL, setup, reentrant_shutdown,
              teardown);
  return g_test_run ();
}
