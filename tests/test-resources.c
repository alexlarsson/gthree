#include <epoxy/egl.h>
#include <epoxy/gl.h>

#include <gthree/gthree.h>
#include "gthree/gthreeprivate.h"

#include "resource-test-utils.h"

static GthreeProgram *
create_program (Fixture *fixture, GthreeProgramCache *cache)
{
  GthreeProgramParameters parameters = { 0 };
  GthreeShader *shader = gthree_clone_shader_from_library ("basic");
  GthreeProgram *program;

  if (cache)
    program = gthree_program_cache_get (cache, shader, &parameters, fixture->renderer, NULL);
  else
    program = gthree_program_new (shader, &parameters, fixture->renderer, NULL);

  g_object_unref (shader);
  return program;
}

static GLuint
program_handle (GthreeProgram *program)
{
  GLint handle;

  gthree_program_use (program);
  glGetIntegerv (GL_CURRENT_PROGRAM, &handle);
  glUseProgram (0);

  g_assert_true (glIsProgram (handle));
  return handle;
}

static void
program_renderer_first (Fixture *fixture, gconstpointer data)
{
  GthreeProgram *program;
  GLuint handle;

  if (fixture->renderer == NULL)
    return;

  program = create_program (fixture, NULL);
  handle = program_handle (program);
  g_assert_true (gthree_resource_is_realized_for (GTHREE_RESOURCE (program), fixture->renderer));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (program), fixture->renderer));
  g_assert_false (glIsProgram (handle));
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (program);
}

static void
program_object_first (Fixture *fixture, gconstpointer data)
{
  GthreeProgram *program;
  GLuint handle;

  if (fixture->renderer == NULL)
    return;

  program = create_program (fixture, NULL);
  handle = program_handle (program);
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (program);
  eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context);
  g_assert_true (glIsProgram (handle));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsProgram (handle));
}

static void
program_current_dispose (Fixture *fixture, gconstpointer data)
{
  GthreeProgram *program;
  GLuint handle;

  if (fixture->renderer == NULL)
    return;

  program = create_program (fixture, NULL);
  handle = program_handle (program);
  gthree_renderer_push_current (fixture->renderer);
  g_object_unref (program);
  gthree_renderer_pop_current (fixture->renderer);
  g_assert_false (glIsProgram (handle));
}

static void
object_finalized (gpointer data, GObject *object)
{
  gboolean *finalized = data;
  *finalized = TRUE;
}

static void
program_cache_ownership (Fixture *fixture, gconstpointer data)
{
  GthreeProgramCache *cache;
  GthreeProgram *program;
  gboolean finalized = FALSE;

  if (fixture->renderer == NULL)
    return;

  cache = gthree_program_cache_new ();
  program = create_program (fixture, cache);
  g_object_weak_ref (G_OBJECT (program), object_finalized, &finalized);
  gthree_program_cache_free (cache);
  g_assert_true (finalized);
}

static void
program_cache_retained (Fixture *fixture, gconstpointer data)
{
  GthreeProgramCache *cache;
  GthreeProgram *program;
  GLuint handle;

  if (fixture->renderer == NULL)
    return;

  cache = gthree_program_cache_new ();
  program = g_object_ref (create_program (fixture, cache));
  handle = program_handle (program);
  gthree_program_cache_free (cache);
  g_assert_true (gthree_resource_is_realized_for (GTHREE_RESOURCE (program), fixture->renderer));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsProgram (handle));
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (program);
}

static void
dfg_texture_shutdown (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeCubeTexture *environment;
  GthreeCamera *camera;
  GthreeMesh *mesh;
  GBytes *faces[6];
  guint16 pixels[16 * 16 * 4] = { 0 };
  GLint program, location, unit, texture, width, height, format, pmrem, updated_pmrem;

  if (fixture->renderer == NULL)
    return;

  for (int i = 0; i < 6; i++)
    faces[i] = g_bytes_new_static (pixels, sizeof pixels);
  environment = gthree_cube_texture_new_from_bytes (faces, 16, 16 * 4 * sizeof (guint16),
                                                    GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  for (int i = 0; i < 6; i++)
    g_bytes_unref (faces[i]);

  geometry = gthree_geometry_new_sphere (1, 8, 8);
  material = GTHREE_MATERIAL (gthree_mesh_standard_material_new ());
  gthree_mesh_standard_material_set_env_map (GTHREE_MESH_STANDARD_MATERIAL (material),
                                             GTHREE_TEXTURE (environment));
  mesh = gthree_mesh_new (geometry, material);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));

  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetUniformLocation (program, "dfgLUT");
  g_assert_cmpint (location, >=, 0);
  glGetUniformiv (program, location, &unit);
  glActiveTexture (GL_TEXTURE0 + unit);
  glGetIntegerv (GL_TEXTURE_BINDING_2D, &texture);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
  g_assert_cmpint (width, ==, 16);
  g_assert_cmpint (height, ==, 16);
  g_assert_cmpint (format, ==, GL_RG16F);
  g_assert_true (glIsTexture (texture));
  location = glGetUniformLocation (program, "envMap");
  g_assert_cmpint (location, >=, 0);
  glGetUniformiv (program, location, &unit);
  glActiveTexture (GL_TEXTURE0 + unit);
  glGetIntegerv (GL_TEXTURE_BINDING_CUBE_MAP, &pmrem);
  gthree_texture_begin_pmrem_update (GTHREE_TEXTURE (environment), fixture->renderer);
  gthree_texture_set_needs_update (GTHREE_TEXTURE (environment));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetUniformiv (program, location, &unit);
  glActiveTexture (GL_TEXTURE0 + unit);
  glGetIntegerv (GL_TEXTURE_BINDING_CUBE_MAP, &updated_pmrem);
  g_assert_cmpint (updated_pmrem, ==, pmrem);
  gthree_texture_set_needs_pmrem_update (GTHREE_TEXTURE (environment), fixture->renderer);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetUniformiv (program, location, &unit);
  glActiveTexture (GL_TEXTURE0 + unit);
  glGetIntegerv (GL_TEXTURE_BINDING_CUBE_MAP, &updated_pmrem);
  g_assert_cmpint (updated_pmrem, !=, pmrem);

  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsTexture (texture));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  g_object_unref (camera);
  g_object_unref (mesh);
  g_object_unref (environment);
}

static void
vao_shutdown (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeMesh *mesh;
  GthreeCamera *camera;
  GLint vao;

  if (fixture->renderer == NULL)
    return;

  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  mesh = gthree_mesh_new (geometry, material);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_VERTEX_ARRAY_BINDING, &vao);
  g_assert_true (glIsVertexArray (vao));

  if (GPOINTER_TO_INT (data))
    {
      g_clear_object (&scene);
      g_clear_object (&mesh);
      g_clear_object (&geometry);
    }

  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsVertexArray (vao));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_clear_object (&fixture->renderer);
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_clear_object (&mesh);
  g_object_unref (camera);
}

static void
resource_unrealize_idempotent (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeTexture) texture = NULL;
  GLuint first, second;

  if (fixture->renderer == NULL)
    return;

  texture = gthree_texture_new_empty (1, 1, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);
  gthree_texture_bind (texture, fixture->renderer, 0, GL_TEXTURE_2D);
  first = gthree_texture_get_gl_texture (texture, fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);
  g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (texture), fixture->renderer));
  g_assert_true (glIsTexture (first));
  gthree_texture_bind (texture, fixture->renderer, 0, GL_TEXTURE_2D);
  second = gthree_texture_get_gl_texture (texture, fixture->renderer);
  g_assert_cmpuint (first, !=, second);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsTexture (first));
  g_assert_false (glIsTexture (second));
}

static void
shared_attribute_realizations (Fixture *fixture, gconstpointer data)
{
  GthreeAttributeArray *array;
  GthreeAttribute *position, *normal;
  GthreeRenderer *other;
  GLuint buffer, other_buffer;

  if (fixture->renderer == NULL)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 6);
  position = gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 3);
  normal = gthree_attribute_new_with_array_interleaved ("normal", array, FALSE, 3, 3, 3);
  other = gthree_renderer_new (NULL);
  gthree_attribute_update (position, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_update (normal, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_update (position, other, GL_ARRAY_BUFFER);
  gthree_attribute_update (normal, other, GL_ARRAY_BUFFER);
  buffer = gthree_attribute_get_gl_buffer (position, fixture->renderer);
  other_buffer = gthree_attribute_get_gl_buffer (position, other);
  g_assert_cmpuint (buffer, ==, gthree_attribute_get_gl_buffer (normal, fixture->renderer));
  g_assert_cmpuint (buffer, !=, other_buffer);

  gthree_renderer_push_current (fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (position), fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (position), fixture->renderer);
  gthree_renderer_pop_current (fixture->renderer);
  g_assert_true (glIsBuffer (buffer));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsBuffer (buffer));
  g_assert_true (glIsBuffer (other_buffer));
  gthree_renderer_unrealize (other);
  g_assert_false (glIsBuffer (other_buffer));
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (other);
  g_object_unref (position);
  g_object_unref (normal);
  gthree_attribute_array_unref (array);
}

static void
renderer_context_lifetime (Fixture *fixture, gconstpointer data)
{
  GthreeProgram *program;
  GthreeTexture *texture;
  GthreeAttribute *attribute;
  GthreeRenderTarget *target;
  GthreeScene *scene;
  GthreeCamera *camera;
  GthreeShader *shader;
  GthreeProgramParameters parameters = { 0 };
  GLuint handle;
  GLint current;
  guint8 pixels[4];

  if (fixture->renderer == NULL)
    return;

  program = create_program (fixture, NULL);
  handle = program_handle (program);
  gthree_program_use (program);
  texture = gthree_texture_new_empty (1, 1, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_bind (texture, fixture->renderer, 0, GL_TEXTURE_2D);
  attribute = gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3, FALSE);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  target = gthree_render_target_new (1, 1);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (gthree_renderer_is_active (fixture->renderer));
  g_assert_false (glIsProgram (handle));
  glGetIntegerv (GL_CURRENT_PROGRAM, &current);
  g_assert_cmpint (current, ==, 0);
  g_assert_null (gthree_renderer_get_render_target (fixture->renderer));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  eglDestroySurface (fixture->display, fixture->surface);
  eglDestroyContext (fixture->display, fixture->context);
  fixture->surface = EGL_NO_SURFACE;
  fixture->context = EGL_NO_CONTEXT;
  gthree_renderer_unrealize (fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (program), fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  shader = gthree_clone_shader_from_library ("basic");
  g_autoptr(GError) error = NULL;
  g_assert_false (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE);
  g_test_expect_message (NULL, G_LOG_LEVEL_CRITICAL, "*gthree_renderer_is_active*");
  gthree_texture_load (texture, fixture->renderer, 0);
  g_test_expect_message (NULL, G_LOG_LEVEL_CRITICAL, "*gthree_renderer_is_active*");
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  g_test_expect_message (NULL, G_LOG_LEVEL_CRITICAL, "*gthree_renderer_is_active*");
  g_assert_null (gthree_program_new (shader, &parameters, fixture->renderer, NULL));
  g_clear_error (&error);
  g_assert_false (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                    GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                    sizeof pixels, 4, FALSE, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE);
  g_test_assert_expected_messages ();

  g_object_unref (shader);
  g_object_unref (scene);
  g_object_unref (camera);
  g_clear_object (&fixture->renderer);
  g_object_unref (program);
  g_object_unref (texture);
  g_object_unref (attribute);
  g_object_unref (target);
}

static void
renderer_resource_id_reuse (Fixture *fixture, gconstpointer data)
{
  GthreeRenderer *first, *second;
  guint32 first_id, second_id;

  if (fixture->renderer == NULL)
    return;

  first = gthree_renderer_new (NULL);
  second = gthree_renderer_new (NULL);
  first_id = gthree_renderer_get_resource_id (first);
  second_id = gthree_renderer_get_resource_id (second);
  gthree_renderer_unrealize (first);
  gthree_renderer_unrealize (second);
  g_object_unref (first);
  g_object_unref (second);

  first = gthree_renderer_new (NULL);
  second = gthree_renderer_new (NULL);
  g_assert_cmpuint (gthree_renderer_get_resource_id (first), ==, first_id);
  g_assert_cmpuint (gthree_renderer_get_resource_id (second), ==, second_id);
  gthree_renderer_unrealize (first);
  gthree_renderer_unrealize (second);
  g_object_unref (first);
  g_object_unref (second);
}

static float
read_buffer_first (GLuint buffer)
{
  float value;
  glBindBuffer (GL_ARRAY_BUFFER, buffer);
  glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof value, &value);
  return value;
}

static void
attribute_update_ranges (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeAttributeArray) array =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 4, 1);
  g_autoptr(GthreeAttribute) attribute = gthree_attribute_new_with_array ("value", array, FALSE);
  GthreeRenderer *other;
  GLuint buffers[2];
  float sentinel = 99;
  float values[4];

  if (!fixture->renderer)
    return;

  other = gthree_renderer_new (NULL);
  GthreeRenderer *renderers[] = { fixture->renderer, other };
  gthree_attribute_array_set_dynamic (array, TRUE);
  g_assert_true (gthree_attribute_get_dynamic (attribute));
  for (int i = 0; i < 2; i++)
    {
      gthree_attribute_update (attribute, renderers[i], GL_ARRAY_BUFFER);
      buffers[i] = gthree_attribute_get_gl_buffer (attribute, renderers[i]);
      glBufferSubData (GL_ARRAY_BUFFER, 3 * sizeof (float), sizeof sentinel, &sentinel);
    }

  gthree_attribute_array_peek_float (array)[0] = 1;
  gthree_attribute_array_set_needs_update_range (array, 0, 1);
  gthree_attribute_update (attribute, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_array_peek_float (array)[2] = 2;
  gthree_attribute_array_set_needs_update_range (array, 2, 1);
  for (int i = 0; i < 2; i++)
    {
      gthree_attribute_update (attribute, renderers[i], GL_ARRAY_BUFFER);
      glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof values, values);
      g_assert_cmpfloat (values[0], ==, 1);
      g_assert_cmpfloat (values[2], ==, 2);
      g_assert_cmpfloat (values[3], ==, sentinel);
    }

  gthree_attribute_array_peek_float (array)[3] = 5;
  gthree_attribute_array_set_needs_update (array);
  gthree_attribute_array_peek_float (array)[0] = 3;
  gthree_attribute_array_set_needs_update_range (array, 0, 1);
  for (int i = 0; i < 2; i++)
    {
      gthree_attribute_update (attribute, renderers[i], GL_ARRAY_BUFFER);
      glGetBufferSubData (GL_ARRAY_BUFFER, 0, sizeof values, values);
      g_assert_cmpfloat (values[0], ==, 3);
      g_assert_cmpfloat (values[3], ==, 5);
    }
  gthree_attribute_set_dynamic (attribute, FALSE);
  g_assert_false (gthree_attribute_array_get_dynamic (array));
  for (int i = 0; i < 2; i++)
    {
      GLint usage;
      gthree_attribute_update (attribute, renderers[i], GL_ARRAY_BUFFER);
      glGetBufferParameteriv (GL_ARRAY_BUFFER, GL_BUFFER_USAGE, &usage);
      g_assert_cmpint (usage, ==, GL_STATIC_DRAW);
      g_assert_cmpuint (gthree_attribute_get_gl_buffer (attribute, renderers[i]), ==, buffers[i]);
    }
  gthree_renderer_unrealize (other);
  g_object_unref (other);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
attribute_content_versions (Fixture *fixture, gconstpointer data)
{
  GthreeAttributeArray *array;
  GthreeAttribute *a, *b;
  GthreeRenderer *other;
  GLuint buffer, other_buffer;
  float sentinel = 99;

  if (!fixture->renderer)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 6);
  a = gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 2);
  b = gthree_attribute_new_with_array_interleaved ("normal", array, FALSE, 3, 3, 2);
  gthree_attribute_array_peek_float (array)[0] = 1;
  gthree_attribute_update (a, fixture->renderer, GL_ARRAY_BUFFER);
  buffer = gthree_attribute_get_gl_buffer (a, fixture->renderer);
  glBufferSubData (GL_ARRAY_BUFFER, 0, sizeof sentinel, &sentinel);
  gthree_attribute_update (b, fixture->renderer, GL_ARRAY_BUFFER);
  g_assert_cmpfloat (read_buffer_first (buffer), ==, sentinel);

  other = gthree_renderer_new (NULL);
  gthree_attribute_update (b, other, GL_ARRAY_BUFFER);
  other_buffer = gthree_attribute_get_gl_buffer (b, other);
  g_assert_cmpfloat (read_buffer_first (other_buffer), ==, 1);
  gthree_attribute_array_peek_float (array)[0] = 2;
  gthree_attribute_set_needs_update (a);
  gthree_attribute_update (b, other, GL_ARRAY_BUFFER);
  g_assert_cmpfloat (read_buffer_first (other_buffer), ==, 2);
  g_assert_cmpfloat (read_buffer_first (buffer), ==, sentinel);
  gthree_attribute_update (b, fixture->renderer, GL_ARRAY_BUFFER);
  g_assert_cmpfloat (read_buffer_first (buffer), ==, 2);
  glBufferSubData (GL_ARRAY_BUFFER, 0, sizeof sentinel, &sentinel);
  gthree_attribute_update (a, fixture->renderer, GL_ARRAY_BUFFER);
  g_assert_cmpfloat (read_buffer_first (buffer), ==, sentinel);
  gthree_renderer_unrealize (other);
  g_object_unref (other);
  g_object_unref (a);
  g_object_unref (b);
  gthree_attribute_array_unref (array);
}

static void
attribute_replace_array (Fixture *fixture, gconstpointer data)
{
  GthreeAttributeArray *array, *replacement;
  GthreeAttribute *a, *b;
  GLuint old_buffer, new_buffer;

  if (!fixture->renderer)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 2, 3);
  replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3);
  gthree_attribute_array_peek_float (replacement)[0] = 8;
  a = gthree_attribute_new_with_array ("position", array, FALSE);
  b = gthree_attribute_new_with_array ("normal", array, FALSE);
  gthree_attribute_update (a, fixture->renderer, GL_ARRAY_BUFFER);
  gthree_attribute_update (b, fixture->renderer, GL_ARRAY_BUFFER);
  old_buffer = gthree_attribute_get_gl_buffer (b, fixture->renderer);
  gthree_attribute_set_array (a, replacement);
  g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (a), fixture->renderer));
  g_assert_true (glIsBuffer (old_buffer));
  gthree_attribute_update (a, fixture->renderer, GL_ARRAY_BUFFER);
  new_buffer = gthree_attribute_get_gl_buffer (a, fixture->renderer);
  g_assert_cmpuint (new_buffer, !=, old_buffer);
  g_assert_cmpfloat (read_buffer_first (new_buffer), ==, 8);
  g_assert_cmpint (gthree_attribute_get_count (a), ==, 3);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsBuffer (old_buffer));
  g_assert_false (glIsBuffer (new_buffer));
  g_object_unref (a);
  g_object_unref (b);
  gthree_attribute_array_unref (array);
  gthree_attribute_array_unref (replacement);
}

static void
vertex_binding_versions (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeAttributeArray *array;
  GthreeAttribute *a, *b;
  GthreeMesh *mesh;
  GthreeCamera *camera;
  GLint program, location, buffer;
  gpointer offset;
  guint64 allocation;

  if (!fixture->renderer)
    return;

  array = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 6);
  a = gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 0, 3);
  b = gthree_attribute_new_with_array_interleaved ("position", array, FALSE, 3, 3, 3);
  geometry = gthree_geometry_new ();
  gthree_geometry_add_attribute (geometry, "position", a);
  material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  mesh = gthree_mesh_new (geometry, material);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (mesh), FALSE);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetAttribLocation (program, "position");
  g_assert_cmpint (location, >=, 0);
  gthree_geometry_add_attribute (geometry, "position", b);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetVertexAttribPointerv (location, GL_VERTEX_ATTRIB_ARRAY_POINTER, &offset);
  g_assert_cmpuint (GPOINTER_TO_SIZE (offset), ==, 3 * sizeof (float));

  allocation = gthree_attribute_get_buffer_allocation (b, fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (a), fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (b), fixture->renderer);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpuint (gthree_attribute_get_buffer_allocation (b, fixture->renderer), >, allocation);
  glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &buffer);
  g_assert_cmpuint (buffer, ==, gthree_attribute_get_gl_buffer (b, fixture->renderer));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_object_unref (camera);
  g_object_unref (mesh);
  g_object_unref (a);
  g_object_unref (b);
  gthree_attribute_array_unref (array);
}

static void
render_target_versions (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeTexture) depth = NULL;
  GthreeRenderer *other;
  GthreeTexture *texture;
  guint64 allocation, other_allocation;
  GLint width, type, format;

  if (!fixture->renderer)
    return;

  target = gthree_render_target_new (8, 8);
  other = gthree_renderer_new (NULL);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  allocation = gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), fixture->renderer);
  g_assert_true (gthree_renderer_set_render_target (other, target, 0, 0, NULL));
  other_allocation = gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), other);
  texture = gthree_render_target_get_texture (target);
  guint64 other_image = gthree_texture_get_image_version (texture, other);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  guint64 image = gthree_texture_get_image_version (texture, fixture->renderer);
  gthree_renderer_clear_color (fixture->renderer);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), >, image);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, other), ==, other_image);
  gthree_render_target_set_viewport (target, 1, 1, 6, 6);
  gthree_render_target_set_scissor (target, 2, 2, 4, 4);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_cmpuint (gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), fixture->renderer),
                    ==, allocation);

  gthree_render_target_set_size (target, 16, 16);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_cmpuint (gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), fixture->renderer),
                    >, allocation);
  texture = gthree_render_target_get_texture (target);
  gthree_texture_bind (texture, fixture->renderer, 0, GL_TEXTURE_2D);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
  g_assert_cmpint (width, ==, 16);
  gthree_texture_bind (texture, other, 0, GL_TEXTURE_2D);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
  g_assert_cmpint (width, ==, 8);
  g_assert_true (gthree_renderer_set_render_target (other, target, 0, 0, NULL));
  g_assert_cmpuint (gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), other), >,
                    other_allocation);

  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  depth = gthree_texture_new_empty (16, 16, GTHREE_MEMORY_FORMAT_R8);
  gthree_render_target_set_depth_texture (target, depth);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                         GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
  g_assert_cmpint (type, ==, GL_TEXTURE);
  texture = gthree_render_target_get_texture (target);
  gthree_texture_bind (texture, fixture->renderer, 0, GL_TEXTURE_2D);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
  g_assert_cmpint (format, ==, GL_RGBA16F);

  allocation = gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), fixture->renderer);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_cmpuint (gthree_resource_get_allocation_id (GTHREE_RESOURCE (target), fixture->renderer),
                    >, allocation);
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  gthree_render_target_set_depth_buffer (target, FALSE);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                         GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
  g_assert_cmpint (type, ==, GL_NONE);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_renderer_unrealize (other);
  g_object_unref (other);
}

static void
texture_versions (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeTexture) texture = NULL;
  GthreeRenderer *other;
  guint8 pixels[4] = { 1, 2, 3, 255 };
  guint8 sentinel[4] = { 10, 20, 30, 255 };
  guint8 actual[4];
  guint64 image_version, shader_version;
  GLint wrap;

  if (!fixture->renderer)
    return;

  texture = gthree_texture_new_from_memory (pixels, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8,
                                            GTHREE_TEXTURE_DATA_KEEP_LIVE, NULL, NULL);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  other = gthree_renderer_new (NULL);
  gthree_texture_load (texture, fixture->renderer, 0);
  image_version = gthree_texture_get_image_version (texture, fixture->renderer);
  glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, sentinel);
  gthree_texture_load (texture, other, 0);
  gthree_texture_set_wrap_s (texture, GTHREE_WRAPPING_REPEAT);
  gthree_texture_load (texture, fixture->renderer, 0);
  glGetTexImage (GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, 4, sentinel, 4);
  glGetTexParameteriv (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, &wrap);
  g_assert_cmpint (wrap, ==, GL_REPEAT);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), ==,
                    image_version);

  shader_version = gthree_texture_get_shader_version (texture);
  gthree_texture_set_channel (texture, 1);
  g_assert_cmpuint (gthree_texture_get_shader_version (texture), >, shader_version);
  gthree_texture_load (texture, fixture->renderer, 0);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), ==,
                    image_version);
  pixels[0] = 42;
  gthree_texture_set_needs_update (texture);
  gthree_texture_load (texture, other, 0);
  glGetTexImage (GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, 4, pixels, 4);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), ==,
                    image_version);
  gthree_texture_load (texture, fixture->renderer, 0);
  glGetTexImage (GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, 4, pixels, 4);
  g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), >,
                    image_version);

  image_version = gthree_texture_get_image_version (texture, other);
  gthree_texture_set_needs_pmrem_update (texture, fixture->renderer);
  g_assert_true (gthree_texture_get_pmrem_ready (texture, fixture->renderer));
  g_assert_false (gthree_texture_get_pmrem_ready (texture, other));
  g_assert_cmpuint (gthree_texture_get_image_version (texture, other), ==, image_version);
  gthree_resource_unrealize (GTHREE_RESOURCE (texture), fixture->renderer);
  gthree_texture_load (texture, fixture->renderer, 0);
  g_assert_false (gthree_texture_get_pmrem_ready (texture, fixture->renderer));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_renderer_unrealize (other);
  g_object_unref (other);
}

static void
wireframe_versions (void)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) index =
                gthree_attribute_new ("index", GTHREE_ATTRIBUTE_TYPE_UINT32, 3, 1, FALSE);
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_FLOAT, 6, 3, FALSE);
  GthreeAttribute *wireframe;
  GthreeAttributeArray *replacement;

  gthree_geometry_set_index (geometry, index);
  gthree_attribute_set_uint (index, 0, 0);
  gthree_attribute_set_uint (index, 1, 1);
  gthree_attribute_set_uint (index, 2, 2);
  wireframe = gthree_geometry_get_wireframe_index (geometry);
  g_assert_cmpuint (gthree_attribute_get_uint (wireframe, 1), ==, 1);
  gthree_attribute_set_uint (index, 1, 3);
  gthree_attribute_set_needs_update (index);
  wireframe = gthree_geometry_get_wireframe_index (geometry);
  g_assert_cmpuint (gthree_attribute_get_uint (wireframe, 1), ==, 3);
  replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_UINT32, 3, 1);
  gthree_attribute_array_peek_uint32 (replacement)[1] = 4;
  gthree_attribute_set_array (index, replacement);
  gthree_attribute_array_unref (replacement);
  wireframe = gthree_geometry_get_wireframe_index (geometry);
  g_assert_cmpuint (gthree_attribute_get_uint (wireframe, 1), ==, 4);
  gthree_geometry_set_index (geometry, NULL);
  gthree_geometry_add_attribute (geometry, "position", position);
  wireframe = gthree_geometry_get_wireframe_index (geometry);
  g_assert_cmpint (gthree_attribute_get_count (wireframe), ==, 12);
  g_assert_cmpuint (gthree_attribute_get_uint (wireframe, 11), ==, 3);
}

static void
morph_versions (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3, FALSE);
  g_autoptr(GthreeAttribute) color =
                gthree_attribute_new ("color", GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 4, FALSE);
  GthreeRawTexture *texture;
  GthreeRenderer *other;
  GthreeAttributeArray *replacement;
  GLuint handle, other_handle;
  float actual[36], sentinel[4] = { 99, 0, 0, 0 };

  if (!fixture->renderer)
    return;

  gthree_attribute_peek_float (position)[0] = 1;
  gthree_geometry_add_morph_attribute (geometry, "position", position);
  gthree_geometry_ensure_morph_texture (geometry);
  texture = gthree_geometry_get_morph_texture (geometry);
  handle = gthree_raw_texture_realize (texture, fixture->renderer);
  glBindTexture (GL_TEXTURE_2D_ARRAY, handle);
  glTexSubImage3D (GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, 1, 1, 1, GL_RGBA, GL_FLOAT, sentinel);
  gthree_geometry_ensure_morph_texture (geometry);
  gthree_raw_texture_realize (texture, fixture->renderer);
  glBindTexture (GL_TEXTURE_2D_ARRAY, handle);
  glGetTexImage (GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, actual);
  g_assert_cmpfloat (actual[0], ==, 99);

  other = gthree_renderer_new (NULL);
  other_handle = gthree_raw_texture_realize (texture, other);
  gthree_attribute_peek_float (position)[0] = 2;
  gthree_attribute_set_needs_update (position);
  gthree_geometry_ensure_morph_texture (geometry);
  g_assert_true (texture == gthree_geometry_get_morph_texture (geometry));
  gthree_raw_texture_realize (texture, other);
  glBindTexture (GL_TEXTURE_2D_ARRAY, other_handle);
  glGetTexImage (GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, actual);
  g_assert_cmpfloat (actual[0], ==, 2);
  gthree_raw_texture_realize (texture, fixture->renderer);
  glBindTexture (GL_TEXTURE_2D_ARRAY, handle);
  glGetTexImage (GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, actual);
  g_assert_cmpfloat (actual[0], ==, 2);

  replacement = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3);
  gthree_attribute_array_peek_float (replacement)[0] = 3;
  gthree_attribute_set_array (position, replacement);
  gthree_attribute_array_unref (replacement);
  gthree_attribute_peek_float (color)[0] = 0.25;
  gthree_attribute_peek_float (color)[3] = 0.5;
  gthree_geometry_add_morph_attribute (geometry, "color", color);
  gthree_geometry_ensure_morph_texture (geometry);
  g_assert_cmpint (gthree_geometry_get_morph_texture_stride (geometry), ==, 3);
  gthree_raw_texture_realize (texture, fixture->renderer);
  glBindTexture (GL_TEXTURE_2D_ARRAY, handle);
  glGetTexImage (GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_FLOAT, actual);
  g_assert_cmpfloat (actual[0], ==, 3);
  g_assert_cmpfloat (actual[8], ==, 0.25);
  g_assert_cmpfloat (actual[11], ==, 0.5);
  gthree_geometry_remove_morph_attributes (geometry, "color");
  gthree_geometry_ensure_morph_texture (geometry);
  g_assert_cmpint (gthree_geometry_get_morph_texture_stride (geometry), ==, 1);
  gthree_geometry_remove_morph_attributes (geometry, "position");
  gthree_geometry_ensure_morph_texture (geometry);
  g_assert_null (gthree_geometry_get_morph_texture (geometry));
  g_assert_cmpint (gthree_geometry_get_morph_target_count (geometry), ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_renderer_unrealize (other);
  g_object_unref (other);
}

static void
program_variants (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeAttribute) color = NULL;
  g_autoptr(GthreeAttribute) morph = NULL;
  g_autoptr(GthreeTexture) texture = NULL;
  g_autoptr(GPtrArray) defines = g_ptr_array_new_with_free_func (g_free);
  GthreeMesh *mesh;
  GthreeInstancedMesh *instanced;
  GthreeCamera *camera;
  GthreeShader *shader;
  GthreeMaterialProperties *properties;
  GLint plain, instance, alpha, mapped, mapped_uv1, defined, restored;
  guint8 pixels[4] = { 255, 255, 255, 255 };
  int count;

  if (!fixture->renderer)
    return;

  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  mesh = gthree_mesh_new (geometry, material);
  instanced = gthree_instanced_mesh_new (geometry, material, 1);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (mesh), FALSE);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (instanced), FALSE);
  gthree_object_set_visible (GTHREE_OBJECT (instanced), FALSE);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (instanced));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &plain);
  g_assert_cmpint (glGetAttribLocation (plain, "instanceMatrix"), ==, -1);
  GthreeUniforms *plain_bindings =
      gthree_renderer_get_material_properties (fixture->renderer, material)->uniforms;
  gthree_object_set_visible (GTHREE_OBJECT (mesh), FALSE);
  gthree_object_set_visible (GTHREE_OBJECT (instanced), TRUE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &instance);
  g_assert_cmpint (instance, !=, plain);
  g_assert_true (gthree_renderer_get_material_properties (fixture->renderer, material)->uniforms !=
                 plain_bindings);
  g_assert_cmpint (glGetAttribLocation (instance, "instanceMatrix"), >=, 0);
  gthree_object_set_visible (GTHREE_OBJECT (mesh), TRUE);
  gthree_object_set_visible (GTHREE_OBJECT (instanced), FALSE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &restored);
  g_assert_cmpint (restored, ==, plain);
  g_assert_true (gthree_renderer_get_material_properties (fixture->renderer, material)->uniforms ==
                 plain_bindings);

  count = gthree_geometry_get_position_count (geometry);
  color = gthree_attribute_new ("color", GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 4, FALSE);
  gthree_geometry_add_attribute (geometry, "color", color);
  gthree_material_set_vertex_colors (material, TRUE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &alpha);
  properties = gthree_renderer_get_material_properties (fixture->renderer, material);
  g_assert_true (properties->parameters.vertex_alphas);
  g_assert_cmpint (alpha, !=, plain);

  texture = gthree_texture_new_from_memory (pixels, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL,
                                            NULL);
  gthree_mesh_basic_material_set_map (GTHREE_MESH_BASIC_MATERIAL (material), texture);
  gthree_geometry_add_attribute (geometry, "uv1", gthree_geometry_get_uv (geometry));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &mapped);
  gthree_texture_set_channel (texture, 1);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &mapped_uv1);
  g_assert_cmpint (mapped_uv1, !=, mapped);
  g_assert_cmpint (glGetAttribLocation (mapped_uv1, "uv1"), >=, 0);

  shader = gthree_material_get_shader (material);
  g_ptr_array_add (defines, g_strdup ("VERSION_TEST"));
  g_ptr_array_add (defines, g_strdup ("1"));
  gthree_shader_set_defines (shader, defines);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &defined);
  g_assert_cmpint (defined, !=, mapped_uv1);
  gthree_shader_set_defines (shader, NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &restored);
  g_assert_cmpint (restored, ==, mapped_uv1);

  morph = gthree_attribute_new ("morph", GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 3, FALSE);
  gthree_geometry_add_morph_attribute (geometry, "position", morph);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), TRUE);
  gthree_mesh_update_morph_targets (mesh);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpint (properties->parameters.morph_targets_count, ==, 1);
  gthree_geometry_add_morph_attribute (geometry, "position", morph);
  gthree_mesh_update_morph_targets (mesh);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpint (properties->parameters.morph_targets_count, ==, 2);
  g_clear_object (&color);
  color = gthree_attribute_new ("color", GTHREE_ATTRIBUTE_TYPE_FLOAT, count, 3, FALSE);
  gthree_geometry_add_attribute (geometry, "color", color);
  gthree_geometry_add_morph_attribute (geometry, "color", color);
  gthree_geometry_add_morph_attribute (geometry, "color", color);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (properties->parameters.morph_colors);
  g_assert_false (properties->parameters.vertex_alphas);
  gthree_mesh_update_morph_targets (GTHREE_MESH (instanced));
  gthree_instanced_mesh_set_morph_at (instanced, 0, mesh);
  gthree_object_set_visible (GTHREE_OBJECT (mesh), FALSE);
  gthree_object_set_visible (GTHREE_OBJECT (instanced), TRUE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (properties->parameters.instancing_morph);
  gthree_geometry_add_morph_attribute (geometry, "position", morph);
  gthree_geometry_add_morph_attribute (geometry, "color", color);
  gthree_mesh_update_morph_targets (mesh);
  gthree_mesh_update_morph_targets (GTHREE_MESH (instanced));
  gthree_instanced_mesh_set_morph_at (instanced, 0, mesh);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpint (properties->parameters.morph_targets_count, ==, 3);
  guint morph_handle = gthree_raw_texture_realize (
      gthree_instanced_mesh_get_morph_texture (instanced), fixture->renderer);
  GLint morph_width;
  glBindTexture (GL_TEXTURE_2D, morph_handle);
  glGetTexLevelParameteriv (GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &morph_width);
  g_assert_cmpint (morph_width, ==, 4);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), FALSE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_false (properties->parameters.instancing_morph);
  GthreeProgram *unrealized = properties->program;
  gthree_resource_unrealize (GTHREE_RESOURCE (unrealized), fixture->renderer);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (properties->program != unrealized);
  g_assert_true (
      gthree_resource_is_realized_for (GTHREE_RESOURCE (properties->program), fixture->renderer));
  gthree_resource_set_used (GTHREE_RESOURCE (properties->program), FALSE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (gthree_resource_get_used (GTHREE_RESOURCE (properties->program)));

  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_object_unref (camera);
  g_object_unref (mesh);
  g_object_unref (instanced);
}

static void
uniform_copy_ownership (void)
{
  GthreeUniformsDefinition definitions[] = {
    { "textures", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL },
    { "lights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL }
  };
  float intensity = 1;
  GthreeUniformsDefinition light_definition = { "intensity", GTHREE_UNIFORM_TYPE_FLOAT,
                                                &intensity };
  GthreeUniforms *source =
      gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
  GthreeUniforms *child = gthree_uniforms_new_from_definitions (&light_definition, 1);
  GthreeTexture *texture = gthree_texture_new_empty (1, 1, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  GPtrArray *textures = g_ptr_array_new ();
  GPtrArray *lights = g_ptr_array_new ();
  gboolean finalized = FALSE;

  g_object_weak_ref (G_OBJECT (texture), object_finalized, &finalized);
  g_ptr_array_add (textures, texture);
  g_ptr_array_add (textures, NULL);
  g_ptr_array_add (lights, child);
  gthree_uniforms_set_texture_array (source, "textures", textures);
  gthree_uniforms_set_uarray (source, "lights", lights, FALSE);
  GthreeUniforms *copy = gthree_uniforms_clone (source);
  GPtrArray *source_lights =
      gthree_uniform_get_uarray (gthree_uniforms_lookup_from_string (source, "lights"));
  GPtrArray *copy_lights =
      gthree_uniform_get_uarray (gthree_uniforms_lookup_from_string (copy, "lights"));
  g_assert_cmpuint (source_lights->len, ==, 1);
  g_assert_cmpuint (copy_lights->len, ==, 1);
  g_assert_true (g_ptr_array_index (source_lights, 0) != g_ptr_array_index (copy_lights, 0));
  g_ptr_array_set_size (textures, 0);
  gthree_uniforms_set_texture_array (source, "textures", textures);
  g_object_unref (texture);
  g_assert_false (finalized);
  for (int i = 0; i < 3; i++)
    gthree_uniforms_copy_values (copy, source);
  g_assert_true (finalized);
  g_ptr_array_set_size (lights, 0);
  gthree_uniforms_set_uarray (source, "lights", lights, FALSE);
  gthree_uniforms_copy_values (copy, source);
  g_assert_cmpuint (copy_lights->len, ==, 0);
  g_object_unref (source);
  g_object_unref (copy);
  g_object_unref (child);
  g_ptr_array_unref (textures);
  g_ptr_array_unref (lights);
}

static void
material_renderer_isolation (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeUniforms *uniforms;
  GthreeUniformsDefinition definitions[] = { { "gain", GTHREE_UNIFORM_TYPE_FLOAT, NULL },
                                             { "weights", GTHREE_UNIFORM_TYPE_FLOAT_ARRAY, NULL },
                                             { "testLight", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY,
                                               NULL } };
  GthreeUniforms *light_uniforms;
  GArray *weights = g_array_new (FALSE, TRUE, sizeof (float));
  GPtrArray *lights = g_ptr_array_new ();
  GthreeRenderer *other;
  GthreeCamera *camera;
  GthreeMesh *mesh;
  GthreeMaterialProperties *first, *second;
  EGLContext other_context;
  EGLConfig config;
  EGLint config_id, count;
  GLint program, location;
  float gain = 0.25, actual;
  gboolean finalized = FALSE;

  if (!fixture->renderer)
    return;

  uniforms = gthree_uniforms_new_from_definitions (definitions, G_N_ELEMENTS (definitions));
  gthree_uniforms_set_float (uniforms, "gain", gain);
  g_array_set_size (weights, 2);
  g_array_index (weights, float, 0) = 0.125;
  g_array_index (weights, float, 1) = 0.375;
  gthree_uniforms_set_float_array (uniforms, "weights", weights);
  float strength = 0.5;
  GthreeUniformsDefinition light_definition = { "strength", GTHREE_UNIFORM_TYPE_FLOAT, &strength };
  light_uniforms = gthree_uniforms_new_from_definitions (&light_definition, 1);
  g_ptr_array_add (lights, light_uniforms);
  gthree_uniforms_set_uarray (uniforms, "testLight", lights, FALSE);
  shader = gthree_shader_new (
      NULL, uniforms, NULL,
      "uniform float gain; uniform float weights[2]; struct Light { float strength; }; uniform Light testLight[1]; void main() { gl_FragColor = vec4(gain + weights[0] + weights[1] + testLight[0].strength); }");
  material = GTHREE_MATERIAL (gthree_shader_material_new (shader));
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  mesh = gthree_mesh_new (geometry, material);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  first = gthree_renderer_get_material_properties (fixture->renderer, material);
  g_assert_true (first->uniforms != uniforms);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetUniformLocation (program, "gain");
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, gain);

  eglQueryContext (fixture->display, fixture->context, EGL_CONFIG_ID, &config_id);
  EGLint attributes[] = { EGL_CONFIG_ID, config_id, EGL_NONE };
  g_assert_true (eglChooseConfig (fixture->display, attributes, &config, 1, &count));
  other_context = eglCreateContext (fixture->display, config, EGL_NO_CONTEXT, NULL);
  g_assert_true (other_context != EGL_NO_CONTEXT);
  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, other_context));
  other = gthree_renderer_new (NULL);
  g_assert_true (gthree_renderer_set_render_target (other, target, 0, 0, NULL));
  gthree_uniforms_set_float (uniforms, "gain", 0.5);
  g_assert_true (gthree_renderer_render (other, scene, camera, NULL));
  second = gthree_renderer_get_material_properties (other, material);
  g_assert_true (second != first);
  g_assert_true (second->uniforms != first->uniforms);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetUniformLocation (program, "gain");
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, 0.5);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  gthree_uniform_set_location (gthree_uniforms_lookup_from_string (uniforms, "gain"), 12345);
  gthree_uniforms_set_float (uniforms, "gain", 0.75);
  g_array_index (weights, float, 1) = 0.875;
  GthreeUniforms *source_child = g_ptr_array_index (
      gthree_uniform_get_uarray (gthree_uniforms_lookup_from_string (uniforms, "testLight")), 0);
  gthree_uniforms_set_float (source_child, "strength", 1.0);
  GthreeUniforms *bindings = first->uniforms;
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (gthree_renderer_get_material_properties (fixture->renderer, material) == first);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetUniformLocation (program, "gain");
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, 0.75);
  g_assert_true (first->uniforms == bindings);
  glGetUniformfv (program, glGetUniformLocation (program, "weights[1]"), &actual);
  g_assert_cmpfloat (actual, ==, 0.875);
  glGetUniformfv (program, glGetUniformLocation (program, "testLight[0].strength"), &actual);
  g_assert_cmpfloat (actual, ==, 1.0);
  guint64 layout = first->uniforms_version;
  GthreeUniform *replacement =
      gthree_uniform_newq (g_quark_from_static_string ("strength"), GTHREE_UNIFORM_TYPE_FLOAT);
  gthree_uniform_set_float (replacement, 1.25);
  gthree_uniforms_add (source_child, replacement);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmpuint (first->uniforms_version, >, layout);
  glGetUniformfv (program, glGetUniformLocation (program, "testLight[0].strength"), &actual);
  g_assert_cmpfloat (actual, ==, 1.25);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  GthreeUniform *gain_uniform = gthree_uniforms_lookup_from_string (uniforms, "gain");
  gthree_uniform_set_needs_update (gain_uniform, FALSE);
  gthree_uniforms_set_float (uniforms, "gain", 0.875);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, 0.75);
  gthree_uniform_set_needs_update (gain_uniform, TRUE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, 0.875);
  gthree_renderer_unrealize (fixture->renderer);

  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, other_context));
  g_assert_true (gthree_renderer_render (other, scene, camera, NULL));
  g_assert_true (gthree_renderer_get_material_properties (other, material) == second);
  g_object_weak_ref (G_OBJECT (material), object_finalized, &finalized);
  g_clear_object (&scene);
  g_object_unref (mesh);
  g_clear_object (&material);
  g_assert_true (finalized);
  gthree_renderer_unrealize (other);
  g_object_unref (other);
  g_assert_true (
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  eglDestroyContext (fixture->display, other_context);
  g_object_unref (camera);
  g_object_unref (uniforms);
  g_object_unref (light_uniforms);
  g_array_unref (weights);
  g_ptr_array_unref (lights);
}

typedef struct {
  GthreeRenderer *renderer;
  GthreeCamera *cameras[3];
  GthreeRenderTarget *targets[2];
  guint depth;
  guint calls;
  float inner_direction[3];
} NestedRender;

static void
nested_render_callback (GthreeObject *object,
                        GthreeRenderer *renderer,
                        GthreeScene *scene,
                        GthreeCamera *camera,
                        gpointer user_data)
{
  NestedRender *nested = user_data;
  nested->calls++;
  if (nested->depth == 2)
    return;

  GthreeRenderTarget *saved = g_object_ref (gthree_renderer_get_render_target (nested->renderer));
  g_assert_true (gthree_renderer_set_render_target (nested->renderer,
                                                    nested->targets[nested->depth], 0, 0, NULL));
  nested->depth++;
  g_assert_true (
      gthree_renderer_render (nested->renderer, scene, nested->cameras[nested->depth], NULL));
  GLint program, location;
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  location = glGetUniformLocation (program, "directionalLights[0].direction");
  g_assert_cmpint (location, >=, 0);
  glGetUniformfv (program, location, nested->inner_direction);
  nested->depth--;
  g_assert_true (gthree_renderer_set_render_target (nested->renderer, saved, 0, 0, NULL));
  g_object_unref (saved);
}

static void
nested_render_state (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMaterial) material = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeMesh *mesh;
  GthreeDirectionalLight *light;
  NestedRender nested = { 0 };
  graphene_vec3_t white, normal;
  graphene_plane_t plane;
  guint8 baseline[32 * 32 * 4], actual[32 * 32 * 4];
  float direction[3], clip[4], final_direction[3], final_clip[4];
  GLint program, direction_location, clip_location;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = GTHREE_MATERIAL (gthree_mesh_lambert_material_new ());
  mesh = gthree_mesh_new (geometry, material);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  graphene_vec3_init (&white, 1, 1, 1);
  light = gthree_directional_light_new (&white, 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 1, 2, 3);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  graphene_vec3_init (&normal, 1, 0, 0);
  graphene_plane_init (&plane, &normal, 0);
  gthree_renderer_set_clipping_plane (fixture->renderer, 0, &plane);
  nested.renderer = fixture->renderer;
  for (int i = 0; i < 3; i++)
    nested.cameras[i] = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (nested.cameras[0]), 0, 0, 4);
  gthree_object_set_position_xyz (GTHREE_OBJECT (nested.cameras[1]), 3, 1, 4);
  gthree_object_set_position_xyz (GTHREE_OBJECT (nested.cameras[2]), -2, 3, 4);
  for (int i = 0; i < 3; i++)
    gthree_object_look_at_xyz (GTHREE_OBJECT (nested.cameras[i]), 0, 0, 0);
  for (int i = 0; i < 2; i++)
    nested.targets[i] = gthree_render_target_new (16, 16);
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, nested.cameras[0], NULL));
  glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, baseline);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  direction_location = glGetUniformLocation (program, "directionalLights[0].direction");
  clip_location = glGetUniformLocation (program, "clippingPlanes[0]");
  g_assert_cmpint (direction_location, >=, 0);
  g_assert_cmpint (clip_location, >=, 0);
  glGetUniformfv (program, direction_location, direction);
  glGetUniformfv (program, clip_location, clip);

  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), nested_render_callback, &nested,
                                            NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, nested.cameras[0], NULL));
  glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  glGetUniformfv (program, direction_location, final_direction);
  glGetUniformfv (program, clip_location, final_clip);
  g_assert_cmpuint (nested.calls, ==, 3);
  g_assert_cmpmem (actual, sizeof actual, baseline, sizeof baseline);
  g_assert_cmpmem (final_direction, sizeof final_direction, direction, sizeof direction);
  g_assert_cmpmem (final_clip, sizeof final_clip, clip, sizeof clip);
  g_assert_true (memcmp (direction, nested.inner_direction, sizeof direction) != 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), NULL, NULL, NULL);
  gthree_renderer_remove_all_clipping_planes (fixture->renderer);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, nested.cameras[0], NULL));
  g_assert_cmpint (gthree_renderer_get_material_properties (fixture->renderer, material)
                       ->parameters.num_clipping_planes,
                   ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  for (int i = 0; i < 3; i++)
    g_object_unref (nested.cameras[i]);
  for (int i = 0; i < 2; i++)
    g_object_unref (nested.targets[i]);
  g_object_unref (light);
  g_object_unref (mesh);
}

static void
background_service_shutdown (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeCamera *camera;
  GthreeTexture *textures[2];
  GBytes *faces[6];
  guint8 pixels[] = { 64, 128, 192, 255 };
  gboolean finalized[2] = { FALSE, FALSE };
  GLint handles[2], program, location, unit, vao;

  if (!fixture->renderer)
    return;

  textures[0] = gthree_texture_new_from_memory (pixels, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0,
                                                NULL, NULL);
  for (int i = 0; i < 6; i++)
    faces[i] = g_bytes_new_static (pixels, sizeof pixels);
  textures[1] = GTHREE_TEXTURE (
      gthree_cube_texture_new_from_bytes (faces, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8));
  for (int i = 0; i < 6; i++)
    g_bytes_unref (faces[i]);
  scene = gthree_scene_new ();
  target = gthree_render_target_new (8, 8);
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int i = 0; i < 2; i++)
    {
      g_object_weak_ref (G_OBJECT (textures[i]), object_finalized, &finalized[i]);
      gthree_scene_set_background_texture (scene, textures[i]);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glGetIntegerv (GL_CURRENT_PROGRAM, &program);
      location = glGetUniformLocation (program, i == 0 ? "t2D" : "tCube");
      g_assert_cmpint (location, >=, 0);
      glGetUniformiv (program, location, &unit);
      glActiveTexture (GL_TEXTURE0 + unit);
      glGetIntegerv (i == 0 ? GL_TEXTURE_BINDING_2D : GL_TEXTURE_BINDING_CUBE_MAP, &handles[i]);
      g_assert_true (glIsTexture (handles[i]));
      g_object_unref (textures[i]);
    }
  gthree_scene_set_background_texture (scene, NULL);
  glGetIntegerv (GL_VERTEX_ARRAY_BINDING, &vao);
  g_assert_false (finalized[0]);
  g_assert_false (finalized[1]);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_true (finalized[0]);
  g_assert_true (finalized[1]);
  g_assert_false (glIsTexture (handles[0]));
  g_assert_false (glIsTexture (handles[1]));
  g_assert_false (glIsVertexArray (vao));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_object_unref (camera);
}

static void
shadow_target_ownership (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeLight) light = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  GthreeLightShadow *shadow;
  GthreeRenderTarget *map;
  gboolean point = GPOINTER_TO_INT (data);
  gboolean finalized = FALSE;
  graphene_vec3_t white;
  GLint framebuffer, face;
  guint shadow_framebuffer;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 4);
  graphene_vec3_init (&white, 1, 1, 1);
  light = point ? GTHREE_LIGHT (gthree_point_light_new (&white, 1, 0))
                : GTHREE_LIGHT (gthree_directional_light_new (&white, 1));
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 2, 3, 4);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  shadow = gthree_light_get_shadow (light);
  gthree_light_shadow_set_map_size (shadow, 16, 16);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_cast_shadow (GTHREE_OBJECT (mesh), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  target = gthree_render_target_new_cube (8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 4, 0, NULL));
  gthree_renderer_set_shadow_map_enabled (fixture->renderer, TRUE);
  gthree_renderer_set_shadow_map_auto_update (fixture->renderer, FALSE);
  gthree_renderer_set_shadow_map_needs_update (fixture->renderer, TRUE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_false (gthree_renderer_get_shadow_map_needs_update (fixture->renderer));
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == target);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &framebuffer);
  g_assert_cmpuint (
      framebuffer, ==,
      gthree_render_target_get_gl_framebuffer_for_face (target, fixture->renderer, 4));
  glGetFramebufferAttachmentParameteriv (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                         GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_CUBE_MAP_FACE, &face);
  g_assert_cmphex (face, ==, GL_TEXTURE_CUBE_MAP_POSITIVE_Z);

  map = gthree_light_shadow_get_map (shadow);
  g_assert_nonnull (map);
  g_assert_cmpint (gthree_render_target_get_width (map), ==, 16);
  g_assert_cmpint (gthree_render_target_get_height (map), ==, 16);
  g_assert_cmpint (gthree_render_target_get_is_cube (map), ==, point);
  shadow_framebuffer = point
      ? gthree_render_target_get_gl_framebuffer_for_face (map, fixture->renderer, 0)
      : gthree_render_target_get_gl_framebuffer (map, fixture->renderer);
  g_assert_true (glIsFramebuffer (shadow_framebuffer));
  g_object_weak_ref (G_OBJECT (map), object_finalized, &finalized);
  gthree_renderer_push_current (fixture->renderer);
  gthree_light_shadow_set_map (shadow, NULL);
  g_assert_true (finalized);
  gthree_renderer_pop_current (fixture->renderer);
  g_assert_false (glIsFramebuffer (shadow_framebuffer));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);

  g_test_add ("/resources/program/renderer-first", Fixture, NULL, setup, program_renderer_first,
              teardown);
  g_test_add ("/resources/program/object-first", Fixture, NULL, setup, program_object_first,
              teardown);
  g_test_add ("/resources/program/current-dispose", Fixture, NULL, setup, program_current_dispose,
              teardown);
  g_test_add ("/resources/program/cache-ownership", Fixture, NULL, setup, program_cache_ownership,
              teardown);
  g_test_add ("/resources/program/cache-retained", Fixture, NULL, setup, program_cache_retained,
              teardown);
  g_test_add ("/resources/dfg/shutdown", Fixture, NULL, setup, dfg_texture_shutdown, teardown);
  g_test_add ("/resources/vao/renderer-first", Fixture, NULL, setup, vao_shutdown, teardown);
  g_test_add ("/resources/vao/geometry-first", Fixture, GINT_TO_POINTER (1), setup, vao_shutdown,
              teardown);
  g_test_add ("/resources/unrealize/idempotent", Fixture, NULL, setup,
              resource_unrealize_idempotent, teardown);
  g_test_add ("/resources/attributes/shared-realizations", Fixture, NULL, setup,
              shared_attribute_realizations, teardown);
  g_test_add ("/resources/renderer/context-lifetime", Fixture, NULL, setup,
              renderer_context_lifetime, teardown);
  g_test_add ("/resources/renderer/resource-id-reuse", Fixture, NULL, setup,
              renderer_resource_id_reuse, teardown);
  g_test_add ("/resources/attributes/content-versions", Fixture, NULL, setup,
              attribute_content_versions, teardown);
  g_test_add ("/resources/attributes/update-ranges", Fixture, NULL, setup, attribute_update_ranges,
              teardown);
  g_test_add ("/resources/attributes/replace-array", Fixture, NULL, setup, attribute_replace_array,
              teardown);
  g_test_add ("/resources/vao/binding-versions", Fixture, NULL, setup, vertex_binding_versions,
              teardown);

  g_test_add ("/resources/render-target/versions", Fixture, NULL, setup, render_target_versions,
              teardown);

  g_test_add ("/resources/texture/versions", Fixture, NULL, setup, texture_versions, teardown);

  g_test_add_func ("/resources/geometry/wireframe-versions", wireframe_versions);

  g_test_add ("/resources/geometry/morph-versions", Fixture, NULL, setup, morph_versions, teardown);

  g_test_add ("/resources/program/variants", Fixture, NULL, setup, program_variants, teardown);

  g_test_add_func ("/resources/uniforms/copy-ownership", uniform_copy_ownership);

  g_test_add ("/resources/material/renderer-isolation", Fixture, NULL, setup,
              material_renderer_isolation, teardown);

  g_test_add ("/resources/renderer/nested-state", Fixture, NULL, setup, nested_render_state,
              teardown);

  g_test_add ("/resources/background/shutdown", Fixture, NULL, setup, background_service_shutdown,
              teardown);

  g_test_add ("/resources/shadows/directional-target", Fixture, GINT_TO_POINTER (FALSE), setup,
              shadow_target_ownership, teardown);
  g_test_add ("/resources/shadows/point-target", Fixture, GINT_TO_POINTER (TRUE), setup,
              shadow_target_ownership, teardown);

  return g_test_run ();
}
