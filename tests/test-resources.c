#include <epoxy/egl.h>
#include <epoxy/gl.h>

#include <gthree/gthree.h>
#include "gthree/gthreeprivate.h"

typedef struct {
  EGLDisplay display;
  EGLContext context;
  EGLSurface surface;
  GthreeRenderer *renderer;
} Fixture;

static void
setup (Fixture *fixture, gconstpointer data)
{
  PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;
  EGLConfig config;
  EGLint count;
  const EGLint config_attributes[] = {
    EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
    EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT,
    EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
    EGL_NONE
  };
  const EGLint surface_attributes[] = {
    EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE
  };

  fixture->display = EGL_NO_DISPLAY;
  fixture->context = EGL_NO_CONTEXT;
  fixture->surface = EGL_NO_SURFACE;

  if (!epoxy_has_egl ())
    goto unavailable;

  get_platform_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC) eglGetProcAddress ("eglGetPlatformDisplayEXT");
  if (get_platform_display == NULL)
    goto unavailable;

  fixture->display = get_platform_display (EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
  if (fixture->display == EGL_NO_DISPLAY ||
      !eglInitialize (fixture->display, NULL, NULL) ||
      !eglBindAPI (EGL_OPENGL_API) ||
      !eglChooseConfig (fixture->display, config_attributes, &config, 1, &count) || count == 0)
    goto unavailable;

  fixture->context = eglCreateContext (fixture->display, config, EGL_NO_CONTEXT, NULL);
  fixture->surface = eglCreatePbufferSurface (fixture->display, config, surface_attributes);
  if (fixture->context == EGL_NO_CONTEXT || fixture->surface == EGL_NO_SURFACE ||
      !eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context))
    goto unavailable;

  fixture->renderer = gthree_renderer_new ();
  return;

unavailable:
  g_test_skip ("Surfaceless EGL with desktop OpenGL is unavailable");
}

static void
teardown (Fixture *fixture, gconstpointer data)
{
  if (fixture->renderer)
    {
      eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context);
      gthree_renderer_unrealize (fixture->renderer);
      g_clear_object (&fixture->renderer);
    }

  if (fixture->display != EGL_NO_DISPLAY)
    {
      eglMakeCurrent (fixture->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (fixture->surface != EGL_NO_SURFACE)
        eglDestroySurface (fixture->display, fixture->surface);
      if (fixture->context != EGL_NO_CONTEXT)
        eglDestroyContext (fixture->display, fixture->context);
      eglTerminate (fixture->display);
    }
}

static GthreeProgram *
create_program (Fixture *fixture, GthreeProgramCache *cache)
{
  GthreeProgramParameters parameters = {0};
  GthreeShader *shader = gthree_clone_shader_from_library ("basic");
  GthreeProgram *program;

  if (cache)
    program = gthree_program_cache_get (cache, shader, &parameters, fixture->renderer);
  else
    program = gthree_program_new (shader, &parameters, fixture->renderer);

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

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);

  g_test_add ("/resources/program/renderer-first", Fixture, NULL, setup, program_renderer_first, teardown);
  g_test_add ("/resources/program/object-first", Fixture, NULL, setup, program_object_first, teardown);
  g_test_add ("/resources/program/current-dispose", Fixture, NULL, setup, program_current_dispose, teardown);
  g_test_add ("/resources/program/cache-ownership", Fixture, NULL, setup, program_cache_ownership, teardown);
  g_test_add ("/resources/program/cache-retained", Fixture, NULL, setup, program_cache_retained, teardown);

  return g_test_run ();
}
