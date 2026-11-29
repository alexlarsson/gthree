#include "resource-test-utils.h"

static void
shader_variant (Fixture *fixture, gconstpointer data)
{
  const char *name = data;
  const char *library = "basic";
  GthreeProgramParameters parameters = {0};
  GthreeShader *shader;
  GthreeProgram *program;
  GLint handle, linked;

  if (!fixture->renderer)
    return;

  parameters.precision = GTHREE_PRECISION_HIGH;
  parameters.supports_vertex_textures = TRUE;
  if (g_str_equal (name, "morph") || g_str_equal (name, "instanced-morph"))
    {
      parameters.morph_targets = TRUE;
      parameters.morph_targets_count = 2;
      parameters.morph_texture_stride = 1;
      parameters.instancing = parameters.instancing_morph = g_str_equal (name, "instanced-morph");
    }
  else if (g_str_equal (name, "skinning"))
    {
      library = "phong";
      parameters.skinning = TRUE;
      parameters.num_dir_lights = 1;
    }
  else if (g_str_equal (name, "shadow"))
    {
      library = "phong";
      parameters.num_dir_lights = 1;
      parameters.num_dir_light_shadows = 1;
      parameters.shadow_map_enabled = TRUE;
      parameters.shadow_map_type = GTHREE_SHADOW_MAP_TYPE_PCF;
    }
  else if (g_str_equal (name, "normal-map"))
    {
      library = "phong";
      parameters.normal_map = parameters.normal_map_tangent_space = TRUE;
      parameters.map = TRUE;
      parameters.num_dir_lights = 1;
    }

  shader = gthree_clone_shader_from_library (library);
  program = gthree_program_new (shader, &parameters, fixture->renderer);
  gthree_program_use (program);
  glGetIntegerv (GL_CURRENT_PROGRAM, &handle);
  glGetProgramiv (handle, GL_LINK_STATUS, &linked);
  g_assert_true (linked);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_object_unref (program);
  g_object_unref (shader);
}

int
main (int argc, char **argv)
{
  const char *variants[] = { "basic", "morph", "instanced-morph", "skinning", "shadow", "normal-map" };
  g_test_init (&argc, &argv, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (variants); i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/shaders/%s", variants[i]);
      g_test_add (path, Fixture, variants[i], setup, shader_variant, teardown);
    }
  return g_test_run ();
}
