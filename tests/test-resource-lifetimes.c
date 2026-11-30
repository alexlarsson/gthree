#include "resource-test-utils.h"

static void
attribute_detach_reattach (void)
{
  GthreeAttributeArray *array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 6);
  GthreeAttributeArray *replacement =
      gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 5, 6);
  g_autoptr(GthreeAttribute) whole = gthree_attribute_new_with_array ("position", array, FALSE);
  g_autoptr(GthreeAttribute) view =
                gthree_attribute_new_with_array_interleaved ("normal", array, FALSE, 3, 3, 2);
  g_autoptr(GthreeAttribute) prefix =
                gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 2);
  GthreeAttribute *attributes[] = { whole, view, prefix };

  for (guint i = 0; i < G_N_ELEMENTS (attributes); i++)
    {
      int count = gthree_attribute_get_count (attributes[i]);
      gthree_attribute_set_array (attributes[i], NULL);
      g_assert_null (gthree_attribute_get_array (attributes[i]));
      g_assert_cmpint (gthree_attribute_get_count (attributes[i]), ==, count);
      gthree_attribute_set_array (attributes[i], replacement);
      g_assert_true (gthree_attribute_get_array (attributes[i]) == replacement);
      g_assert_cmpint (gthree_attribute_get_count (attributes[i]), ==, i == 0 ? 5 : 2);
    }
  gthree_attribute_array_unref (array);
  gthree_attribute_array_unref (replacement);
}

static void
attribute_detach_realized (Fixture *fixture, gconstpointer data)
{
  GthreeAttributeArray *array;
  GthreeAttributeArray *replacement;
  g_autoptr(GthreeAttribute) attribute = NULL;
  g_autoptr(GthreeAttribute) shared = NULL;
  guint old_buffer, new_buffer;
  float actual[9];

  if (!fixture->renderer)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 3);
  replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3);
  for (int i = 0; i < 9; i++)
    gthree_attribute_array_peek_float (replacement)[i] = i + 1;
  attribute = gthree_attribute_new_with_array ("position", array, FALSE);
  shared = gthree_attribute_new_with_array ("normal", array, FALSE);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_update (shared, fixture->renderer, GL_ARRAY_BUFFER);
  old_buffer = gthree_attribute_get_gl_buffer (shared, fixture->renderer);
  gthree_attribute_set_array (attribute, NULL);
  g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (attribute), fixture->renderer));
  g_assert_true (glIsBuffer (old_buffer));
  gthree_attribute_set_array (attribute, replacement);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  new_buffer = gthree_attribute_get_gl_buffer (attribute, fixture->renderer);
  g_assert_cmpuint (new_buffer, !=, old_buffer);
  g_assert_cmpint (gthree_attribute_get_count (attribute), ==, 3);
  glBindBuffer (GL_ARRAY_BUFFER, new_buffer);
  glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof actual, actual);
  for (int i = 0; i < 9; i++)
    g_assert_cmpfloat (actual[i], ==, i + 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_attribute_array_unref (array);
  gthree_attribute_array_unref (replacement);
}

static void
create_pmrem_scene (GthreeScene **scene, GthreeCamera **camera)
{
  guint8 pixels[16 * 16 * 4];
  GBytes *faces[6];
  g_autoptr(GthreeCubeTexture) environment = NULL;
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_sphere (1, 8, 8);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  g_autoptr(GthreeMesh) mesh = NULL;

  memset (pixels, 255, sizeof pixels);
  for (int i = 0; i < 6; i++)
    faces[i] = g_bytes_new (pixels, sizeof pixels);
  environment =
      gthree_cube_texture_new_from_bytes (faces, 16, 16 * 4, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  for (int i = 0; i < 6; i++)
    g_bytes_unref (faces[i]);
  gthree_mesh_standard_material_set_env_map (material, GTHREE_TEXTURE (environment));
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  *scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (*scene), GTHREE_OBJECT (mesh));
  *camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (*camera), 0, 0, 3);
}

static void
object_finalized (gpointer data, GObject *object)
{
  *(gboolean *) data = TRUE;
}

static void
pmrem_target_ownership (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  GthreeRenderTarget *target;
  gboolean finalized = FALSE;
  GLint framebuffer;

  if (!fixture->renderer)
    return;

  create_pmrem_scene (&scene, &camera);
  target = gthree_render_target_new (32, 32);
  g_object_weak_ref (G_OBJECT (target), object_finalized, &finalized);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_object_unref (target);
  for (int i = 0; i < 2; i++)
    {
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      g_assert_false (finalized);
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == target);
      glGetIntegerv (GL_FRAMEBUFFER_BINDING, &framebuffer);
      g_assert_cmpuint (framebuffer, ==,
                        gthree_render_target_get_gl_framebuffer (target, fixture->renderer));
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, NULL, 0, 0, NULL));
  g_assert_true (finalized);
}

static void
pmrem_restore_state (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_vec3_t green;
  guint8 pixel[4];
  GLint face, level;
  int mipmap_level = GPOINTER_TO_INT (data);

  if (!fixture->renderer)
    return;

  create_pmrem_scene (&scene, &camera);
  target = gthree_render_target_new_cube (32);
  gthree_render_target_set_depth_buffer (target, FALSE);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  if (mipmap_level)
    {
      GthreeTexture *texture = gthree_render_target_get_texture (target);
      gthree_texture_set_generate_mipmaps (texture, TRUE);
      gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
      gthree_render_target_update_mipmap (target, fixture->renderer);
      gthree_texture_set_generate_mipmaps (texture, FALSE);
    }
  gthree_render_target_set_viewport (target, 0, 0, 32 >> mipmap_level, 32 >> mipmap_level);
  g_assert_true (
      gthree_renderer_set_render_target (fixture->renderer, target, 4, mipmap_level, NULL));
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&green, 0, 1, 0));
  gthree_renderer_set_clear_alpha (fixture->renderer, 0.25);
  gthree_renderer_set_autoclear (fixture->renderer, FALSE);
  gthree_renderer_clear (fixture->renderer, TRUE, FALSE, FALSE);
  for (int i = 0; i < 2; i++)
    {
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == target);
      g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
      g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==,
                       mipmap_level);
      glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                             GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE,
                                             &face);
      glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                             GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &level);
      g_assert_cmphex (face, ==, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);
      g_assert_cmpint (level, ==, mipmap_level);
      g_assert_true (
          graphene_vec3_equal (gthree_renderer_get_clear_color (fixture->renderer), &green));
      g_assert_cmpfloat (gthree_renderer_get_clear_alpha (fixture->renderer), ==, 0.25);
      g_assert_false (gthree_renderer_get_autoclear (fixture->renderer));
      gthree_renderer_clear (fixture->renderer, TRUE, FALSE, FALSE);
      glReadPixels (0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpuint (pixel[0], ==, 0);
      g_assert_cmpuint (pixel[1], ==, 255);
      g_assert_cmpuint (pixel[2], ==, 0);
      g_assert_cmpuint (pixel[3], ==, 64);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
surviving_resource_id_reuse (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeAttribute) attribute = NULL;
  g_autoptr(GthreeTexture) texture = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  guint8 pixels[4] = { 255, 0, 0, 255 }, actual[4];
  float value;
  guint32 id;
  guint old_buffer, old_texture, old_framebuffer;

  if (!fixture->renderer)
    return;

  attribute = gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 1, FALSE);
  texture = gthree_texture_new_from_memory (pixels, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL,
                                            NULL);
  target = gthree_render_target_new (8, 8);
  gthree_attribute_peek_float (attribute)[0] = 1;
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_texture_load (texture, fixture->renderer, 0);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  old_buffer = gthree_attribute_get_gl_buffer (attribute, fixture->renderer);
  old_texture = gthree_texture_get_gl_texture (texture, fixture->renderer);
  old_framebuffer = gthree_render_target_get_gl_framebuffer (target, fixture->renderer);
  id = gthree_renderer_get_resource_id (fixture->renderer);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsBuffer (old_buffer));
  g_assert_false (glIsTexture (old_texture));
  g_assert_false (glIsFramebuffer (old_framebuffer));
  g_clear_object (&fixture->renderer);

  gthree_attribute_peek_float (attribute)[0] = 4;
  gthree_attribute_set_needs_update (attribute);
  pixels[0] = 0;
  pixels[1] = 255;
  gthree_texture_set_needs_update (texture);
  fixture->renderer = gthree_renderer_new (NULL);
  g_assert_cmpuint (gthree_renderer_get_resource_id (fixture->renderer), ==, id);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  glBindBuffer (GL_ARRAY_BUFFER, gthree_attribute_get_gl_buffer (attribute, fixture->renderer));
  glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof value, &value);
  g_assert_cmpfloat (value, ==, 4);
  gthree_texture_load (texture, fixture->renderer, 0);
  glGetTexImage (GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, sizeof actual, pixels, sizeof pixels);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  graphene_vec3_t green;
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&green, 0, 1, 0));
  gthree_renderer_clear (fixture->renderer, TRUE, TRUE, TRUE);
  glReadPixels (0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, sizeof actual, pixels, sizeof pixels);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
cross_context_deletion (Fixture *fixture, gconstpointer data)
{
  EGLConfig config;
  EGLint count;
  const EGLint attributes[] = { EGL_SURFACE_TYPE,
                                EGL_PBUFFER_BIT,
                                EGL_RENDERABLE_TYPE,
                                EGL_OPENGL_BIT,
                                EGL_RED_SIZE,
                                8,
                                EGL_GREEN_SIZE,
                                8,
                                EGL_BLUE_SIZE,
                                8,
                                EGL_NONE };
  const EGLint surface_attributes[] = { EGL_WIDTH, 8, EGL_HEIGHT, 8, EGL_NONE };
  EGLContext context;
  EGLSurface surface;
  GthreeRenderer *other;
  GthreeTexture *texture;
  GthreeRawTexture *raw;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  guint handles[2][2];
  const float value[4] = { 1, 0, 0, 1 };
  gboolean marked = GPOINTER_TO_INT (data);

  if (!fixture->renderer)
    return;

  texture = gthree_texture_new_empty (1, 1, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  raw = gthree_raw_texture_new_2d (1, 1, GL_RGBA32F, GL_RGBA, value);
  gthree_texture_load (texture, fixture->renderer, 0);
  handles[0][0] = gthree_texture_get_gl_texture (texture, fixture->renderer);
  handles[0][1] = gthree_raw_texture_realize (raw, fixture->renderer);
  g_assert_true (eglChooseConfig (fixture->display, attributes, &config, 1, &count));
  g_assert_cmpint (count, ==, 1);
  context = eglCreateContext (fixture->display, config, EGL_NO_CONTEXT, NULL);
  surface = eglCreatePbufferSurface (fixture->display, config, surface_attributes);
  g_assert_true (context != EGL_NO_CONTEXT && surface != EGL_NO_SURFACE);
  g_assert_true (eglMakeCurrent (fixture->display, surface, surface, context));
  other = gthree_renderer_new (NULL);
  gthree_texture_bind (texture, other, 0, GL_TEXTURE_2D);
  handles[1][0] = gthree_texture_get_gl_texture (texture, other);
  handles[1][1] = gthree_raw_texture_realize (raw, other);
  if (marked)
    gthree_renderer_push_current (other);
  g_object_unref (texture);
  g_object_unref (raw);
  if (marked)
    gthree_renderer_pop_current (other);
  for (int i = 0; i < 2; i++)
    g_assert_cmpint (glIsTexture (handles[1][i]), ==, !marked);

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  g_assert_true (gthree_renderer_render (other, scene, camera, NULL));
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsTexture (handles[1][i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  for (int i = 0; i < 2; i++)
    g_assert_true (glIsTexture (handles[0][i]));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsTexture (handles[0][i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  g_assert_true (eglMakeCurrent (fixture->display, surface, surface, context));
  gthree_renderer_unrealize (other);
  g_object_unref (other);
  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  eglDestroySurface (fixture->display, surface);
  eglDestroyContext (fixture->display, context);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/resource-lifetimes/attributes/detach-reattach", attribute_detach_reattach);
  g_test_add ("/resource-lifetimes/attributes/detach-realized", Fixture, NULL, setup,
              attribute_detach_realized, teardown);
  g_test_add ("/resource-lifetimes/pmrem/target-ownership", Fixture, NULL, setup,
              pmrem_target_ownership, teardown);
  g_test_add ("/resource-lifetimes/pmrem/restore-cube-face", Fixture, NULL, setup,
              pmrem_restore_state, teardown);
  g_test_add ("/resource-lifetimes/pmrem/restore-cube-mip", Fixture, GINT_TO_POINTER (1), setup,
              pmrem_restore_state, teardown);
  g_test_add ("/resource-lifetimes/surviving-id-reuse", Fixture, NULL, setup,
              surviving_resource_id_reuse, teardown);
  g_test_add ("/resource-lifetimes/cross-context-deferred", Fixture, GINT_TO_POINTER (FALSE), setup,
              cross_context_deletion, teardown);
  g_test_add ("/resource-lifetimes/cross-context-current", Fixture, GINT_TO_POINTER (TRUE), setup,
              cross_context_deletion, teardown);
  return g_test_run ();
}
