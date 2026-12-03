#include <stdlib.h>
#include <string.h>
#include <epoxy/gl.h>
#include <gthree/gthree.h>
#include "test-common.h"

#define MAX_TESTS 64

static TestCase tests[MAX_TESTS];
static int n_tests = 0;

void
register_test (const char *name, TestSetupFunc setup)
{
  tests[n_tests].name = name;
  tests[n_tests].setup = setup;
  tests[n_tests].renderer_setup = NULL;
  n_tests++;
}

void
register_test_full (const char *name, TestSetupFunc setup, TestRendererFunc renderer_setup)
{
  tests[n_tests].name = name;
  tests[n_tests].setup = setup;
  tests[n_tests].renderer_setup = renderer_setup;
  tests[n_tests].pre_render = NULL;
  n_tests++;
}

void
register_test_with_pre_render (const char *name,
                               TestSetupFunc setup,
                               TestRendererFunc renderer_setup,
                               TestPreRenderFunc pre_render)
{
  tests[n_tests].name = name;
  tests[n_tests].setup = setup;
  tests[n_tests].renderer_setup = renderer_setup;
  tests[n_tests].pre_render = pre_render;
  n_tests++;
}

GthreeTexture *
test_load_texture (const char *filename)
{
  g_autofree char *path = g_build_filename (SRCDIR, "textures", filename, NULL);
  g_autoptr(GError) error = NULL;
  g_autoptr(GdkPixbuf) pixbuf = gdk_pixbuf_new_from_file (path, &error);
  if (!pixbuf)
    {
      g_warning ("Failed to load %s: %s", path, error->message);
      return NULL;
    }
  GthreeTexture *texture = gthree_texture_new_from_pixbuf (pixbuf);
  gthree_texture_set_encoding (texture, GTHREE_ENCODING_FORMAT_SRGB);
  return texture;
}

GthreeGeometry *
test_geometry_box (void)
{
  return gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
}

GthreeGeometry *
test_geometry_sphere (void)
{
  return gthree_geometry_new_sphere (1.0, 32, 16);
}

GthreeGeometry *
test_geometry_plane (void)
{
  return gthree_geometry_new_plane (3, 3, 1, 1);
}

GthreeGeometry *
test_geometry_torus_knot (void)
{
  return gthree_geometry_new_torus_knot (0.6, 0.2, 128, 32, 2, 3);
}

static GBytes *
make_checker_bytes (int r, int g, int b, int size, int cell)
{
  guchar *pixels = g_malloc (size * size * 3);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      {
        guchar *p = pixels + y * size * 3 + x * 3;
        if (((x / cell) + (y / cell)) % 2)
          {
            p[0] = r;
            p[1] = g;
            p[2] = b;
          }
        else
          {
            p[0] = 0;
            p[1] = 0;
            p[2] = 0;
          }
      }
  return g_bytes_new_take (pixels, size * size * 3);
}

GthreeCubeTexture *
test_cube_texture_colored (void)
{
  int size = 256;
  int cell = 64;
  GBytes *face_bytes[6];
  face_bytes[0] = make_checker_bytes (255, 0, 0, size, cell);
  face_bytes[1] = make_checker_bytes (0, 255, 255, size, cell);
  face_bytes[2] = make_checker_bytes (0, 255, 0, size, cell);
  face_bytes[3] = make_checker_bytes (255, 0, 255, size, cell);
  face_bytes[4] = make_checker_bytes (0, 0, 255, size, cell);
  face_bytes[5] = make_checker_bytes (255, 255, 0, size, cell);

  GthreeCubeTexture *tex =
      gthree_cube_texture_new_from_bytes (face_bytes, size, size * 3, GTHREE_MEMORY_FORMAT_R8G8B8);
  gthree_texture_set_encoding (GTHREE_TEXTURE (tex), GTHREE_ENCODING_FORMAT_SRGB);
  for (int i = 0; i < 6; i++)
    g_bytes_unref (face_bytes[i]);

  return tex;
}

static TestCase *
find_test (const char *name)
{
  for (int i = 0; i < n_tests; i++)
    if (strcmp (tests[i].name, name) == 0)
      return &tests[i];
  return NULL;
}

static void
list_tests (void)
{
  g_print ("Available tests:\n");
  for (int i = 0; i < n_tests; i++)
    g_print ("  %s\n", tests[i].name);
}

gboolean
test_save_frame (const char *filename, int width, int height)
{
  g_autoptr(GdkPixbuf) pixels = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, width, height);
  glReadPixels (0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, gdk_pixbuf_get_pixels (pixels));
  GLenum status = glGetError ();
  if (status != GL_NO_ERROR)
    {
      g_warning ("GL error reading capture: 0x%x", status);
      return FALSE;
    }

  g_autoptr(GdkPixbuf) flipped = gdk_pixbuf_flip (pixels, FALSE);
  g_autoptr(GError) error = NULL;
  if (!gdk_pixbuf_save (flipped, filename, "png", &error, NULL))
    {
      g_warning ("Failed to save %s: %s", filename, error->message);
      return FALSE;
    }
  g_print ("Saved %s\n", filename);
  return TRUE;
}

extern void register_basic_tests (void);
extern void register_material_tests (void);
extern void register_light_tests (void);
extern void register_feature_tests (void);
extern void register_pbr_tests (void);
extern void register_advanced_tests (void);

int
test_main (int argc, char *argv[], gboolean windowed)
{
  gboolean do_list = FALSE;
  gboolean interactive = FALSE;
  const char *output_dir = NULL;
  int timeout_ms = 0;
  g_autoptr(GPtrArray) test_names = g_ptr_array_new ();

  register_basic_tests ();
  register_material_tests ();
  register_light_tests ();
  register_feature_tests ();
  register_pbr_tests ();
  register_advanced_tests ();

  for (int i = 1; i < argc; i++)
    {
      if (strcmp (argv[i], "--list") == 0)
        do_list = TRUE;
      else if (strcmp (argv[i], "--interactive") == 0 || strcmp (argv[i], "-i") == 0)
        interactive = TRUE;
      else if (strcmp (argv[i], "--timeout") == 0 || strcmp (argv[i], "-t") == 0)
        {
          if (i + 1 < argc)
            timeout_ms = atoi (argv[++i]);
        }
      else if (strcmp (argv[i], "--output-dir") == 0 || strcmp (argv[i], "-o") == 0)
        {
          if (i + 1 < argc)
            output_dir = argv[++i];
        }
      else if (strcmp (argv[i], "--all") == 0)
        {
          for (int j = 0; j < n_tests; j++)
            g_ptr_array_add (test_names, (gpointer) tests[j].name);
        }
      else
        g_ptr_array_add (test_names, argv[i]);
    }

  if (do_list)
    {
      list_tests ();
      return 0;
    }

  if (!windowed && (interactive || timeout_ms))
    {
      g_printerr ("Use the GTK visual runner for interactive or timed runs.\n");
      return 1;
    }

  if (test_names->len == 0)
    {
      g_print ("Usage: %s [--list] %s[-o DIR] [--all] TEST...\n", argv[0],
               windowed ? "[-i] [-t MS] " : "");
      return 1;
    }

  for (guint i = 0; i < test_names->len; i++)
    {
      const char *name = g_ptr_array_index (test_names, i);
      TestCase *tc = find_test (name);
      if (!tc)
        {
          g_warning ("Unknown test: %s", name);
          list_tests ();
          return 1;
        }

      g_autofree char *output_file = NULL;
      if (output_dir)
        output_file = g_strdup_printf ("%s/%s.png", output_dir, name);

      if (run_visual_test (tc, output_file, interactive, timeout_ms) != 0)
        return 1;
    }

  return 0;
}
