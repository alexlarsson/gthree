#ifndef TEST_EGL_H
#define TEST_EGL_H

#include <epoxy/egl.h>
#include <epoxy/gl.h>
#include <gthree/gthree.h>

typedef struct {
  EGLDisplay display;
  EGLContext context;
  EGLSurface surface;
  GthreeRenderer *renderer;
} TestEGL;

static gboolean
test_egl_open (TestEGL *fixture,
               int width,
               int height,
               int alpha_bits,
               int depth_bits,
               gboolean use_gles,
               GError **error)
{
  PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;
  EGLConfig config;
  EGLint count;
  const EGLint config_attributes[] = { EGL_SURFACE_TYPE,
                                       EGL_PBUFFER_BIT,
                                       EGL_RENDERABLE_TYPE,
                                       use_gles ? EGL_OPENGL_ES3_BIT : EGL_OPENGL_BIT,
                                       EGL_RED_SIZE,
                                       8,
                                       EGL_GREEN_SIZE,
                                       8,
                                       EGL_BLUE_SIZE,
                                       8,
                                       EGL_ALPHA_SIZE,
                                       alpha_bits,
                                       EGL_DEPTH_SIZE,
                                       depth_bits,
                                       EGL_NONE };
  const EGLint surface_attributes[] = { EGL_WIDTH, width, EGL_HEIGHT, height, EGL_NONE };

  const EGLint context_attributes[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 0,
                                        EGL_NONE };
  const EGLint desktop_context_attributes[] = { EGL_CONTEXT_MAJOR_VERSION,
                                                3,
                                                EGL_CONTEXT_MINOR_VERSION,
                                                3,
                                                EGL_CONTEXT_OPENGL_PROFILE_MASK,
                                                EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                                                EGL_NONE };

  fixture->display = EGL_NO_DISPLAY;
  fixture->context = EGL_NO_CONTEXT;
  fixture->surface = EGL_NO_SURFACE;

  if (!epoxy_has_egl ())
    {
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_CONTEXT,
                           "EGL is unavailable");
      return FALSE;
    }

  get_platform_display =
      (PFNEGLGETPLATFORMDISPLAYEXTPROC) eglGetProcAddress ("eglGetPlatformDisplayEXT");
  if (get_platform_display == NULL)
    goto unavailable;

  fixture->display =
      get_platform_display (EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
  if (fixture->display == EGL_NO_DISPLAY || !eglInitialize (fixture->display, NULL, NULL) ||
      !eglBindAPI (use_gles ? EGL_OPENGL_ES_API : EGL_OPENGL_API) ||
      !eglChooseConfig (fixture->display, config_attributes, &config, 1, &count) || count == 0)
    goto unavailable;

  fixture->context = eglCreateContext (fixture->display, config, EGL_NO_CONTEXT,
                                       use_gles ? context_attributes : desktop_context_attributes);
  fixture->surface = eglCreatePbufferSurface (fixture->display, config, surface_attributes);
  if (fixture->context == EGL_NO_CONTEXT || fixture->surface == EGL_NO_SURFACE ||
      !eglMakeCurrent (fixture->display, fixture->surface, fixture->surface, fixture->context))
    goto unavailable;

  fixture->renderer = gthree_renderer_new (error);
  return fixture->renderer != NULL;

unavailable:
  g_set_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_CONTEXT,
               "Cannot create a surfaceless EGL %s context and %dx%d pbuffer (EGL error 0x%x)",
               use_gles ? "GLES 3" : "desktop OpenGL", width, height, eglGetError ());
  return FALSE;
}

static void
test_egl_close (TestEGL *fixture)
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

#endif
