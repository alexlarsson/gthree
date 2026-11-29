#include "resource-test-utils.h"
#include <math.h>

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

static void
texture_pixels (Fixture *fixture, gconstpointer data)
{
  gboolean cube = GPOINTER_TO_INT (data) & 1;
  gboolean srgb = GPOINTER_TO_INT (data) & 2;
  gboolean rgba = GPOINTER_TO_INT (data) & 4;
  int channels = rgba ? 4 : 3;
  guint8 pixels[4 * 4 * 4];
  GthreeUniformsDefinition definition = { "source", GTHREE_UNIFORM_TYPE_TEXTURE, NULL };
  GthreeUniforms *uniforms;
  g_autoptr(GthreeTexture) texture = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  guint8 actual[4];
  const guint8 color[4] = { 128, 64, 32, 255 };

  if (!fixture->renderer)
    return;

  for (int i = 0; i < 16; i++)
    memcpy (pixels + i * channels, color, channels);
  g_autoptr(GBytes) bytes = g_bytes_new (pixels, 16 * channels);
  GthreeMemoryFormat format = rgba ? GTHREE_MEMORY_FORMAT_R8G8B8A8 : GTHREE_MEMORY_FORMAT_R8G8B8;
  if (cube)
    {
      GBytes *faces[6] = { bytes, bytes, bytes, bytes, bytes, bytes };
      texture = GTHREE_TEXTURE (gthree_cube_texture_new_from_bytes (faces, 4, 4 * channels, format));
    }
  else
    texture = gthree_texture_new_from_bytes (bytes, 4, 4, 4 * channels, format, 0);
  gthree_texture_set_encoding (texture, srgb ? GTHREE_ENCODING_FORMAT_SRGB : GTHREE_ENCODING_FORMAT_LINEAR);
  uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  gthree_uniforms_set_texture (uniforms, "source", texture);
  shader = gthree_shader_new (NULL, uniforms, NULL,
                              cube ? "uniform samplerCube source; void main() { gl_FragColor = textureCube(source, vec3(1.0, 0.0, 0.0)); }" :
                                     "uniform sampler2D source; void main() { gl_FragColor = texture2D(source, vec2(0.5)); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_renderer_render (fixture->renderer, scene, camera);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  for (int i = 0; i < 3; i++)
    {
      float c = color[i] / 255.f;
      int expected = srgb ? roundf (255 * (c <= 0.04045f ? c / 12.92f : powf ((c + 0.055f) / 1.055f, 2.4f))) : color[i];
      g_assert_cmpint (actual[i], >=, expected - 1);
      g_assert_cmpint (actual[i], <=, expected + 1);
    }
  g_object_unref (uniforms);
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
  for (int i = 0; i < 8; i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/textures/%s-%s-%s", i & 1 ? "cube" : "2d", i & 2 ? "srgb" : "linear", i & 4 ? "rgba" : "rgb");
      g_test_add (path, Fixture, GINT_TO_POINTER (i), setup, texture_pixels, teardown);
    }
  return g_test_run ();
}
