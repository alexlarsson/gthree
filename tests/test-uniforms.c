#include "resource-test-utils.h"

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeUniforms, g_object_unref)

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
  shader = gthree_shader_new (NULL, uniforms, NULL,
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
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_renderer_render (fixture->renderer, scene, camera);
  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  assert_strength (program, 0, 0.25);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  payload = new_light_uniforms (1, 0.375, 0);
  copy_lights (uniforms, payload, copy_table);
  gthree_uniforms_set_float (removed, "strength", 1);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  gthree_renderer_render (fixture->renderer, scene, camera);
  assert_strength (program, 0, 0.375);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  g_set_object (&removed, g_ptr_array_index (gthree_uniform_get_uarray (lights), 0));
  g_clear_object (&payload);
  payload = new_light_uniforms (0, 0, 0);
  copy_lights (uniforms, payload, copy_table);
  gthree_uniforms_set_float (removed, "strength", 1);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  gthree_renderer_render (fixture->renderer, scene, camera);
  assert_strength (program, 0, 0.375);
  assert_strength (program, 1, 0.5);

  version = gthree_uniforms_get_version (uniforms);
  g_clear_object (&payload);
  payload = new_light_uniforms (2, 0.125, 0.25);
  copy_lights (uniforms, payload, copy_table);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), >, version);
  gthree_renderer_render (fixture->renderer, scene, camera);
  assert_strength (program, 0, 0.125);
  assert_strength (program, 1, 0.25);

  properties = gthree_renderer_get_material_properties (fixture->renderer, GTHREE_MATERIAL (material));
  bindings = g_object_ref (properties->uniforms);
  version = gthree_uniforms_get_version (uniforms);
  GPtrArray *payload_lights = gthree_uniform_get_uarray (gthree_uniforms_lookup_from_string (payload, "lights"));
  gthree_uniforms_set_float (g_ptr_array_index (payload_lights, 0), "strength", 0.5);
  gthree_uniforms_set_float (g_ptr_array_index (payload_lights, 1), "strength", 0.75);
  copy_lights (uniforms, payload, copy_table);
  g_assert_cmpuint (gthree_uniforms_get_version (uniforms), ==, version);
  gthree_renderer_render (fixture->renderer, scene, camera);
  g_assert_true (properties->uniforms == bindings);
  assert_strength (program, 0, 0.5);
  assert_strength (program, 1, 0.75);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/uniforms/copy-value-layout", Fixture, GINT_TO_POINTER (FALSE), setup, nested_copy_layout, teardown);
  g_test_add ("/uniforms/copy-values-layout", Fixture, GINT_TO_POINTER (TRUE), setup, nested_copy_layout, teardown);
  return g_test_run ();
}
