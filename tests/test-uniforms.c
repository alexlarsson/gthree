#include "resource-test-utils.h"

static GthreeUniforms *
new_light_uniforms (guint count, float first, float second)
{
  g_autoptr(GPtrArray) children = g_ptr_array_new_with_free_func (g_object_unref);
  GthreeUniformsDefinition definition = { "lights", GTHREE_UNIFORM_TYPE_UNIFORMS_ARRAY, NULL };
  GthreeUniforms *uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  float values[] = { first, second };

  for (guint i = 0; i < count; i++)
    {
      GthreeUniformsDefinition child = { "strength", GTHREE_UNIFORM_TYPE_FLOAT, &values[i] };
      g_ptr_array_add (children, gthree_uniforms_new_from_definitions (&child, 1));
    }
  gthree_uniforms_set_uarray (uniforms, "lights", children, FALSE);
  return uniforms;
}

static void
copy_lights (GthreeUniforms *uniforms, GthreeUniforms *source, gboolean copy_table)
{
  if (copy_table)
    gthree_uniforms_copy_values (uniforms, source);
  else
    gthree_uniform_copy_value (gthree_uniforms_lookup_from_string (uniforms, "lights"),
                               gthree_uniforms_lookup_from_string (source, "lights"));
}

static void
assert_strength (GLint program, guint index, float expected)
{
  g_autofree char *name = g_strdup_printf ("lights[%u].strength", index);
  GLint location = glGetUniformLocation (program, name);
  float actual;

  g_assert_cmpint (location, >=, 0);
  glGetUniformfv (program, location, &actual);
  g_assert_cmpfloat (actual, ==, expected);
}

static void
nested_copy_layout (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeUniforms) uniforms = NULL;
  g_autoptr(GthreeUniforms) payload = NULL;
  g_autoptr(GthreeUniforms) removed = NULL;
  g_autoptr(GthreeUniforms) bindings = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeMaterialProperties *properties;
  GthreeUniform *lights;
  guint64 version;
  GLint program;
  gboolean copy_table = GPOINTER_TO_INT (data);

  if (!fixture->renderer)
    return;

  uniforms = new_light_uniforms (2, 0.25, 0.5);
  gthree_uniforms_add (uniforms, gthree_uniform_newq (g_quark_from_static_string ("dummy"),
                                                      GTHREE_UNIFORM_TYPE_FLOAT));
  lights = gthree_uniforms_lookup_from_string (uniforms, "lights");
  removed = g_object_ref (g_ptr_array_index (gthree_uniform_get_uarray (lights), 1));
  shader = gthree_shader_new (
      NULL, uniforms, NULL,
      "struct Light { float strength; }; uniform Light lights[2];"
      "void main() { gl_FragColor = vec4(lights[0].strength + lights[1].strength); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  assert_strength (program, 0, 0.25);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  payload = new_light_uniforms (1, 0.375, 0);
  copy_lights (uniforms, payload, copy_table);
  gthree_uniforms_set_float (removed, "strength", 1);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_strength (program, 0, 0.375);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  g_set_object (&removed, g_ptr_array_index (gthree_uniform_get_uarray (lights), 0));
  g_clear_object (&payload);
  payload = new_light_uniforms (0, 0, 0);
  copy_lights (uniforms, payload, copy_table);
  gthree_uniforms_set_float (removed, "strength", 1);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_strength (program, 0, 0.375);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  g_clear_object (&payload);
  payload = new_light_uniforms (2, 0.125, 0.25);
  copy_lights (uniforms, payload, copy_table);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  assert_strength (program, 0, 0.125);
  assert_strength (program, 1, 0.25);

  properties =
      gthree_renderer_get_material_properties (fixture->renderer, GTHREE_MATERIAL (material));
  bindings = g_object_ref (properties->uniforms);
  version = gthree_uniforms_get_version (uniforms);
  GPtrArray *payload_lights =
      gthree_uniform_get_uarray (gthree_uniforms_lookup_from_string (payload, "lights"));
  gthree_uniforms_set_float (g_ptr_array_index (payload_lights, 0), "strength", 0.5);
  gthree_uniforms_set_float (g_ptr_array_index (payload_lights, 1), "strength", 0.75);
  copy_lights (uniforms, payload, copy_table);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), ==, version);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (properties->uniforms == bindings);
  assert_strength (program, 0, 0.5);
  assert_strength (program, 1, 0.75);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
texture_array_upload (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeUniforms) uniforms = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GPtrArray) textures = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr(GPtrArray) values = g_ptr_array_new ();
  GthreeUniformsDefinition definition = { "sources", GTHREE_UNIFORM_TYPE_TEXTURE_ARRAY, NULL };
  const guint8 pixels[][4] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 } };
  const int indices[][3] = { { 0, -1, 2 }, { -1, 1, -1 }, { 0, 1, 2 }, { -1, -1, -1 } };
  const guint8 expected[][4] = {
    { 255, 0, 255, 255 }, { 0, 255, 0, 255 }, { 255, 255, 255, 255 }, { 0, 0, 0, 255 }
  };

  if (!fixture->renderer)
    return;

  for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
    {
      GthreeTexture *texture = gthree_texture_new_from_memory (
          pixels[i], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
      gthree_texture_set_generate_mipmaps (texture, FALSE);
      gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
      gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
      g_ptr_array_add (textures, texture);
    }
  uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  shader = gthree_shader_new (NULL, uniforms, NULL,
                              "uniform sampler2D sources[3]; void main() {"
                              "gl_FragColor = vec4(texture2D(sources[0], vec2(0.0)).r,"
                              "texture2D(sources[1], vec2(0.0)).g,"
                              "texture2D(sources[2], vec2(0.0)).b, 1.0); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  for (guint iteration = 0; iteration < G_N_ELEMENTS (indices); iteration++)
    {
      GLint program, units[3];
      guint8 actual[4];

      g_ptr_array_set_size (values, 0);
      for (guint i = 0; i < 3; i++)
        g_ptr_array_add (values, indices[iteration][i] < 0
                                     ? NULL
                                     : g_ptr_array_index (textures, indices[iteration][i]));
      gthree_uniforms_set_texture_array (uniforms, "sources", values);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glGetIntegerv (GL_CURRENT_PROGRAM, &program);
      for (guint i = 0; i < 3; i++)
        {
          g_autofree char *name = g_strdup_printf ("sources[%u]", i);
          GLint location = glGetUniformLocation (program, name);
          GLint binding;
          GthreeTexture *texture = g_ptr_array_index (values, i);

          g_assert_cmpint (location, >=, 0);
          glGetUniformiv (program, location, &units[i]);
          g_assert_cmpint (units[i], >=, 0);
          glActiveTexture (GL_TEXTURE0 + units[i]);
          glGetIntegerv (GL_TEXTURE_BINDING_2D, &binding);
          g_assert_cmpuint (binding, ==,
                            texture ? gthree_texture_get_gl_texture (texture, fixture->renderer)
                                    : 0);
          if (!texture)
            {
              glGetIntegerv (GL_TEXTURE_BINDING_CUBE_MAP, &binding);
              g_assert_cmpint (binding, ==, 0);
            }
        }
      g_assert_cmpint (units[0], !=, units[1]);
      g_assert_cmpint (units[0], !=, units[2]);
      g_assert_cmpint (units[1], !=, units[2]);
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
      g_assert_cmpmem (actual, sizeof actual, expected[iteration], sizeof expected[iteration]);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
single_texture_upload (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeUniforms) uniforms = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GPtrArray) textures = g_ptr_array_new_with_free_func (g_object_unref);
  GthreeUniformsDefinition definition = { "source", GTHREE_UNIFORM_TYPE_TEXTURE, NULL };
  const guint8 pixels[][4] = { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 } };
  const int indices[] = { 0, 2, -1, 0 };
  const guint8 expected[][4] = {
    { 255, 0, 0, 255 }, { 0, 0, 255, 255 }, { 0, 0, 0, 255 }, { 255, 0, 0, 255 }
  };

  if (!fixture->renderer)
    return;

  for (guint i = 0; i < G_N_ELEMENTS (pixels); i++)
    {
      GthreeTexture *texture = gthree_texture_new_from_memory (
          pixels[i], 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
      gthree_texture_set_generate_mipmaps (texture, FALSE);
      gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
      gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
      g_ptr_array_add (textures, texture);
    }
  uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  shader = gthree_shader_new (NULL, uniforms, NULL,
                              "uniform sampler2D source; void main() {"
                              "gl_FragColor = texture2D(source, vec2(0.0)); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  for (guint i = 0; i < G_N_ELEMENTS (indices); i++)
    {
      GthreeTexture *texture = indices[i] < 0 ? NULL : g_ptr_array_index (textures, indices[i]);
      guint8 actual[4];
      gthree_uniforms_set_texture (uniforms, "source", texture);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
      g_assert_cmpmem (actual, sizeof actual, expected[i], sizeof expected[i]);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/uniforms/copy-value-layout", Fixture, GINT_TO_POINTER (FALSE), setup,
              nested_copy_layout, teardown);
  g_test_add ("/uniforms/copy-values-layout", Fixture, GINT_TO_POINTER (TRUE), setup,
              nested_copy_layout, teardown);
  g_test_add ("/uniforms/texture-array-upload", Fixture, NULL, setup, texture_array_upload,
              teardown);
  g_test_add ("/uniforms/single-texture-upload", Fixture, NULL, setup, single_texture_upload,
              teardown);
  return g_test_run ();
}
