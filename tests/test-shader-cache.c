#include "resource-test-utils.h"
#include "gthree/gthreeshadercacheprivate.h"

typedef struct {
  GLuint program;
  GLuint stages[2];
} ProgramInfo;

static ProgramInfo
program_info (GthreeProgram *program)
{
  ProgramInfo info = {0};
  GLint previous, linked, handle;
  GLuint stages[2];
  GLsizei count;

  glGetIntegerv (GL_CURRENT_PROGRAM, &previous);
  gthree_program_use (program);
  glGetIntegerv (GL_CURRENT_PROGRAM, &handle);
  info.program = handle;
  glGetProgramiv (info.program, GL_LINK_STATUS, &linked);
  g_assert_true (linked);
  glGetAttachedShaders (info.program, 2, &count, stages);
  g_assert_cmpint (count, ==, 2);
  for (int i = 0; i < 2; i++)
    {
      GLint type;
      glGetShaderiv (stages[i], GL_SHADER_TYPE, &type);
      info.stages[type == GL_VERTEX_SHADER ? 0 : 1] = stages[i];
    }
  glUseProgram (previous);
  return info;
}

static GthreeProgram *
make_program (GthreeRenderer *renderer, GthreeShader *shader)
{
  GthreeProgramParameters parameters = {0};
  parameters.precision = GTHREE_PRECISION_HIGH;
  return gthree_program_new (shader, &parameters, renderer);
}

static GthreeShader *
make_shader (void)
{
  return gthree_shader_new (NULL, NULL, NULL,
                            "uniform float value; void main() { gl_FragColor = vec4(value); }");
}

static EGLContext
shared_context (Fixture *fixture)
{
  EGLint id, count;
  EGLConfig config;
  EGLint attributes[] = { EGL_CONFIG_ID, 0, EGL_NONE };
  EGLint context_attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
  gboolean gles = g_strcmp0 (g_getenv ("GTHREE_TEST_GL_API"), "gles") == 0;

  g_assert_true (eglQueryContext (fixture->display, fixture->context, EGL_CONFIG_ID, &id));
  attributes[1] = id;
  g_assert_true (eglChooseConfig (fixture->display, attributes, &config, 1, &count));
  g_assert_cmpint (count, ==, 1);
  EGLContext context = eglCreateContext (fixture->display, config, fixture->context,
                                         gles ? context_attributes : NULL);
  g_assert_true (context != EGL_NO_CONTEXT);
  return context;
}

static void
cache_sharing (Fixture *fixture, gconstpointer data)
{
  gboolean share_cache = GPOINTER_TO_INT (data);
  g_autoptr(GthreeShader) shader = NULL;
  GthreeRenderer *second;
  GthreeProgram *first_program, *second_program;
  ProgramInfo first, other;
  EGLContext context;
  float value;

  if (!fixture->renderer)
    return;

  shader = make_shader ();
  first_program = make_program (fixture->renderer, shader);
  first = program_info (first_program);
  glUseProgram (first.program);
  glUniform1f (glGetUniformLocation (first.program, "value"), 0.25);
  glUseProgram (0);
  context = shared_context (fixture);
  g_assert_true (eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, context));
  second = gthree_renderer_new_with_shader_cache (
    share_cache ? gthree_renderer_get_shader_cache (fixture->renderer) : NULL);
  second_program = make_program (second, shader);
  other = program_info (second_program);
  g_assert_cmpuint (first.program, !=, other.program);
  for (int i = 0; i < 2; i++)
    g_assert_cmpint (first.stages[i] == other.stages[i], ==, share_cache);
  glUseProgram (other.program);
  glUniform1f (glGetUniformLocation (other.program, "value"), 0.75);
  glUseProgram (0);
  glGetUniformfv (first.program, glGetUniformLocation (first.program, "value"), &value);
  g_assert_cmpfloat (value, ==, 0.25);

  g_assert_true (eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsProgram (first.program));
  g_assert_true (glIsProgram (other.program));
  for (int i = 0; i < 2; i++)
    g_assert_cmpint (glIsShader (first.stages[i]), ==, share_cache);

  g_assert_true (eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, context));
  glGetUniformfv (other.program, glGetUniformLocation (other.program, "value"), &value);
  g_assert_cmpfloat (value, ==, 0.75);
  gthree_renderer_unrealize (second);
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsShader (other.stages[i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_true (eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context));
  eglDestroyContext (fixture->display, context);
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (first_program);
  g_object_unref (second_program);
  g_object_unref (second);
}

static void
cache_holds (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderCache) cache = NULL;
  GthreeProgram *program;
  GthreeRenderer *renderer;
  ProgramInfo original, next;

  if (!fixture->renderer)
    return;

  shader = make_shader ();
  cache = g_object_ref (gthree_renderer_get_shader_cache (fixture->renderer));
  gthree_shader_cache_ref_realized (cache);
  gthree_shader_cache_ref_realized (cache);
  program = make_program (fixture->renderer, shader);
  original = program_info (program);
  gthree_renderer_unrealize (fixture->renderer);
  g_object_unref (program);
  gthree_shader_cache_unref_realized (cache);
  g_assert_true (glIsShader (original.stages[0]));
  renderer = gthree_renderer_new_with_shader_cache (cache);
  program = make_program (renderer, shader);
  next = program_info (program);
  for (int i = 0; i < 2; i++)
    g_assert_cmpuint (original.stages[i], ==, next.stages[i]);
  gthree_renderer_unrealize (renderer);
  g_object_unref (program);
  g_object_unref (renderer);
  g_assert_true (glIsShader (original.stages[0]));
  gthree_shader_cache_unref_realized (cache);
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsShader (original.stages[i]));

  renderer = gthree_renderer_new_with_shader_cache (cache);
  program = make_program (renderer, shader);
  next = program_info (program);
  gthree_shader_cache_ref_realized (cache);
  gthree_shader_cache_unref_realized (cache);
  g_assert_true (glIsShader (next.stages[0]));
  gthree_renderer_unrealize (renderer);
  gthree_renderer_unrealize (renderer);
  for (int i = 0; i < 2; i++)
    g_assert_false (glIsShader (next.stages[i]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
  g_object_unref (program);
  g_object_unref (renderer);
  g_clear_object (&cache);
}

static void
cache_keys (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeShader) first = NULL;
  g_autoptr(GthreeShader) second = NULL;
  GthreeProgram *programs[3];
  ProgramInfo infos[3];

  if (!fixture->renderer)
    return;

  first = make_shader ();
  second = gthree_shader_new (NULL, NULL, NULL,
                               "uniform float value; void main() { gl_FragColor = vec4(value * 0.5); }");
  programs[0] = make_program (fixture->renderer, first);
  programs[1] = make_program (fixture->renderer, second);
  GPtrArray *defines = g_ptr_array_new_with_free_func (g_free);
  g_ptr_array_add (defines, g_strdup ("CACHE_VARIANT"));
  g_ptr_array_add (defines, g_strdup ("1"));
  gthree_shader_set_defines (first, defines);
  g_ptr_array_unref (defines);
  programs[2] = make_program (fixture->renderer, first);
  for (int i = 0; i < 3; i++)
    infos[i] = program_info (programs[i]);
  g_assert_cmpuint (infos[0].stages[0], ==, infos[1].stages[0]);
  g_assert_cmpuint (infos[0].stages[1], !=, infos[1].stages[1]);
  for (int i = 0; i < 2; i++)
    g_assert_cmpuint (infos[0].stages[i], !=, infos[2].stages[i]);

  GthreeShaderCache *cache = gthree_renderer_get_shader_cache (fixture->renderer);
  const char *source = epoxy_is_desktop_gl () ? "#version 330\nvoid main() {}" :
                                               "#version 300 es\nvoid main() {}";
  GLuint vertex = gthree_shader_cache_get_shader (cache, GL_VERTEX_SHADER, source);
  GLuint fragment = gthree_shader_cache_get_shader (cache, GL_FRAGMENT_SHADER, source);
  g_assert_cmpuint (vertex, !=, fragment);
  g_assert_cmpuint (vertex, ==, gthree_shader_cache_get_shader (cache, GL_VERTEX_SHADER, source));
  gthree_renderer_unrealize (fixture->renderer);
  for (int i = 0; i < 3; i++)
    {
      for (int j = 0; j < 2; j++)
        g_assert_false (glIsShader (infos[i].stages[j]));
      g_object_unref (programs[i]);
    }
  g_assert_false (glIsShader (vertex));
  g_assert_false (glIsShader (fragment));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/shader-cache/shared-contexts", Fixture, GINT_TO_POINTER (TRUE), setup, cache_sharing, teardown);
  g_test_add ("/shader-cache/private-contexts", Fixture, GINT_TO_POINTER (FALSE), setup, cache_sharing, teardown);
  g_test_add ("/shader-cache/realization-holds", Fixture, NULL, setup, cache_holds, teardown);
  g_test_add ("/shader-cache/source-and-stage", Fixture, NULL, setup, cache_keys, teardown);
  return g_test_run ();
}
