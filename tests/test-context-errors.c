#include <gthree/gthree.h>
#include <epoxy/egl.h>
#include <epoxy/gl.h>

static void
unsupported_context (void)
{
  gboolean gles = g_strcmp0 (g_getenv ("GTHREE_TEST_GL_API"), "gles") == 0;
  PFNEGLGETPLATFORMDISPLAYEXTPROC get_display =
      (PFNEGLGETPLATFORMDISPLAYEXTPROC) eglGetProcAddress ("eglGetPlatformDisplayEXT");
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLContext context = EGL_NO_CONTEXT;
  EGLSurface surface = EGL_NO_SURFACE;
  EGLConfig config;
  EGLint count;
  EGLint config_attrs[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                            gles ? EGL_OPENGL_ES2_BIT : EGL_OPENGL_BIT, EGL_NONE };
  const EGLint gl_attrs[] = { EGL_CONTEXT_MAJOR_VERSION,
                              3,
                              EGL_CONTEXT_MINOR_VERSION,
                              2,
                              EGL_CONTEXT_OPENGL_PROFILE_MASK,
                              EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                              EGL_NONE };
  const EGLint es_attrs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
  const EGLint surface_attrs[] = { EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE };

  if (!get_display ||
      (display = get_display (EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL)) == EGL_NO_DISPLAY ||
      !eglInitialize (display, NULL, NULL) ||
      !eglBindAPI (gles ? EGL_OPENGL_ES_API : EGL_OPENGL_API) ||
      !eglChooseConfig (display, config_attrs, &config, 1, &count) || count == 0)
    goto unavailable;
  context = eglCreateContext (display, config, EGL_NO_CONTEXT, gles ? es_attrs : gl_attrs);
  surface = eglCreatePbufferSurface (display, config, surface_attrs);
  if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE ||
      !eglMakeCurrent (display, surface, surface, context))
    goto unavailable;

  if (epoxy_gl_version () >= (gles ? 30 : 33))
    g_test_skip ("The driver did not provide a context below Gthree's minimum");
  else
    {
      g_autoptr(GError) error = NULL;
      g_autoptr(GthreeResourceGroup) group = gthree_resource_group_new ();
      g_assert_null (gthree_renderer_new (&error));
      g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_CONTEXT);
      g_clear_error (&error);
      g_assert_null (gthree_renderer_new_with_resource_group (group, &error));
      g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_CONTEXT);
    }
  goto out;

unavailable:
  g_test_skip ("An older surfaceless EGL context is unavailable");
out:
  if (display != EGL_NO_DISPLAY)
    {
      eglMakeCurrent (display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (surface != EGL_NO_SURFACE)
        eglDestroySurface (display, surface);
      if (context != EGL_NO_CONTEXT)
        eglDestroyContext (display, context);
      eglTerminate (display);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/context/unsupported", unsupported_context);
  return g_test_run ();
}
