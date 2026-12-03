#ifndef RESOURCE_TEST_UTILS_H
#define RESOURCE_TEST_UTILS_H

#include "test-egl.h"
#include "gthree/gthreeprivate.h"

typedef TestEGL Fixture;

static void
setup (Fixture *fixture, gconstpointer data)
{
  gboolean use_gles = g_strcmp0 (g_getenv ("GTHREE_TEST_GL_API"), "gles") == 0;
  g_autoptr(GError) error = NULL;
  if (!test_egl_open (fixture, 64, 64, 0, 0, use_gles, &error))
    {
      if (g_getenv ("GTHREE_TEST_REQUIRE_GL"))
        g_error ("%s", error->message);
      g_test_skip (error->message);
    }
}

static void
teardown (Fixture *fixture, gconstpointer data)
{
  test_egl_close (fixture);
}

#endif
