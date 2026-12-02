#include "resource-test-utils.h"

static void
vertex_layouts (Fixture *fixture, gconstpointer data)
{
  const struct {
    GthreeAttributeType type;
    int stride;
    int size;
    gboolean normalized;
  } layouts[] = { { GTHREE_ATTRIBUTE_TYPE_FLOAT, 3, 3, FALSE },
                  { GTHREE_ATTRIBUTE_TYPE_FLOAT, 6, 3, FALSE },
                  { GTHREE_ATTRIBUTE_TYPE_FLOAT, 4, 2, FALSE },
                  { GTHREE_ATTRIBUTE_TYPE_INT8, 3, 3, TRUE },
                  { GTHREE_ATTRIBUTE_TYPE_INT8, 3, 3, FALSE } };
  const float positions[3][3] = { { -1, -1, 0 }, { 1, -1, 0 }, { 0, 1, 0 } };
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeAttribute) small_index = NULL;
  g_autoptr(GthreeAttribute) large_index = NULL;
  graphene_vec3_t red;

  if (!fixture->renderer)
    return;

  geometry = gthree_geometry_new ();
  material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&red, 1, 0, 0));
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (mesh), FALSE);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 2, -2, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (16, 16);
  small_index = gthree_attribute_new ("index", GTHREE_ATTRIBUTE_TYPE_UINT16, 3, 1, FALSE);
  large_index = gthree_attribute_new ("index", GTHREE_ATTRIBUTE_TYPE_UINT32, 3, 1, FALSE);
  for (int i = 0; i < 3; i++)
    {
      gthree_attribute_set_uint (small_index, i, i);
      gthree_attribute_set_uint (large_index, i, i);
    }
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));

  for (guint i = 0; i < G_N_ELEMENTS (layouts); i++)
    {
      GthreeAttributeArray *array =
          gthree_attribute_array_new (layouts[i].type, 3, layouts[i].stride);
      g_autoptr(GthreeAttribute) attribute = gthree_attribute_new_with_array_interleaved (
          "position", array, layouts[i].normalized, layouts[i].size, 0, 3);
      for (int row = 0; row < 3; row++)
        for (int col = 0; col < layouts[i].size; col++)
          if (layouts[i].type == GTHREE_ATTRIBUTE_TYPE_FLOAT)
            gthree_attribute_array_peek_float (array)[row * layouts[i].stride + col] =
                positions[row][col];
          else
            gthree_attribute_array_peek_int8 (array)[row * layouts[i].stride + col] =
                positions[row][col] * (layouts[i].normalized ? 127 : 1);
      gthree_attribute_array_unref (array);
      gthree_geometry_add_attribute (geometry, "position", attribute);
      GthreeAttribute *index = i == 2 ? NULL : (i % 2 ? large_index : small_index);
      gthree_geometry_set_index (geometry, index);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      GLint program, location, value;
      guint8 pixel[4];
      glGetIntegerv (GL_CURRENT_PROGRAM, &program);
      location = glGetAttribLocation (program, "position");
      g_assert_cmpint (location, >=, 0);
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_SIZE, &value);
      g_assert_cmpint (value, ==, layouts[i].size);
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_STRIDE, &value);
      g_assert_cmpint (
          value, ==, layouts[i].stride * (layouts[i].type == GTHREE_ATTRIBUTE_TYPE_FLOAT ? 4 : 1));
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_TYPE, &value);
      g_assert_cmphex (value, ==,
                       layouts[i].type == GTHREE_ATTRIBUTE_TYPE_FLOAT ? GL_FLOAT : GL_BYTE);
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_NORMALIZED, &value);
      g_assert_cmpint (value, ==, layouts[i].normalized);
      glGetIntegerv (GL_ELEMENT_ARRAY_BUFFER_BINDING, &value);
      g_assert_cmpuint (value, ==,
                        index ? gthree_attribute_get_gl_buffer (index, fixture->renderer) : 0);
      glReadPixels (8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 255);
      g_assert_cmpint (pixel[1], ==, 0);
      g_assert_cmpint (pixel[2], ==, 0);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
instanced_bindings (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeInstancedMesh) first = NULL;
  g_autoptr(GthreeInstancedMesh) second = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_matrix_t identity;
  graphene_vec3_t color;

  if (!fixture->renderer)
    return;

  geometry = gthree_geometry_new_plane (1, 1, 1, 1);
  material = gthree_mesh_basic_material_new ();
  first = gthree_instanced_mesh_new (geometry, GTHREE_MATERIAL (material), 1);
  second = gthree_instanced_mesh_new (geometry, GTHREE_MATERIAL (material), 1);
  graphene_matrix_init_identity (&identity);
  gthree_instanced_mesh_set_matrix_at (first, 0, &identity);
  gthree_instanced_mesh_set_matrix_at (second, 0, &identity);
  gthree_instanced_mesh_set_color_at (first, 0, graphene_vec3_init (&color, 1, 0, 0));
  gthree_instanced_mesh_set_color_at (second, 0, graphene_vec3_init (&color, 0, 0, 1));
  gthree_object_set_position_xyz (GTHREE_OBJECT (first), -0.5, 0, 0);
  gthree_object_set_position_xyz (GTHREE_OBJECT (second), 0.5, 0, 0);
  gthree_object_set_render_order (GTHREE_OBJECT (second), 1);
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (first));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (second));
  camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 2, -2, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int pass = 0; pass < 3; pass++)
    {
      GthreeInstancedMesh *selected = pass == 1 ? first : second;
      guint8 pixel[4];
      GLint program, location, value;
      gthree_object_set_visible (GTHREE_OBJECT (second), pass != 1);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glReadPixels (12, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 255);
      g_assert_cmpint (pixel[2], ==, 0);
      glReadPixels (20, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[2], ==, pass == 1 ? 0 : 255);
      glGetIntegerv (GL_CURRENT_PROGRAM, &program);
      location = glGetAttribLocation (program, "instanceMatrix");
      g_assert_cmpint (location, >=, 0);
      for (int column = 0; column < 4; column++)
        {
          glGetVertexAttribiv (location + column, GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &value);
          g_assert_cmpint (value, ==, 1);
          glGetVertexAttribiv (location + column, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &value);
          g_assert_cmpuint (
              value, ==,
              gthree_attribute_get_gl_buffer (gthree_instanced_mesh_get_instance_matrix (selected),
                                              fixture->renderer));
        }
      location = glGetAttribLocation (program, "instanceColor");
      g_assert_cmpint (location, >=, 0);
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_DIVISOR, &value);
      g_assert_cmpint (value, ==, 1);
      glGetVertexAttribiv (location, GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING, &value);
      g_assert_cmpuint (
          value, ==,
          gthree_attribute_get_gl_buffer (gthree_instanced_mesh_get_instance_color (selected),
                                          fixture->renderer));
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
instanced_geometry (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 5);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (0.25, 0.25, 1, 1);
  float matrices[32];
  for (int i = 0; i < 2; i++)
    {
      graphene_matrix_t matrix;
      graphene_point3d_t offset = { i ? 0.5 : -0.5, 0, 0 };
      graphene_matrix_init_translate (&matrix, &offset);
      graphene_matrix_to_float (&matrix, matrices + i * 16);
    }
  g_autoptr(GthreeAttribute) offsets = gthree_attribute_new_from_float ("offset", matrices, 2, 16);
  gthree_attribute_set_divisor (offsets, 2);
  gthree_geometry_add_attribute (geometry, "offset", offsets);
  gthree_geometry_set_instance_count (geometry, 4);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, NULL,
      "attribute mat4 offset; void main() { gl_Position = projectionMatrix * modelViewMatrix * offset * vec4(position, 1.0); }",
      "void main() { gl_FragColor = vec4(1.0); }");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (256, 128);
  guint8 pixels[256 * 128 * 4];
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, 256, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpint (pixels[(64 * 256 + 64) * 4], ==, 255);
  g_assert_cmpint (pixels[(64 * 256 + 192) * 4], ==, 255);
  gthree_attribute_set_divisor (offsets, 1);
  gthree_geometry_set_instance_count (geometry, 1);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, 256, 128, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpint (pixels[(64 * 256 + 64) * 4], ==, 255);
  g_assert_cmpint (pixels[(64 * 256 + 192) * 4], ==, 0);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/bindings/layout-and-index", Fixture, NULL, setup, vertex_layouts, teardown);
  g_test_add ("/bindings/instanced-geometry", Fixture, NULL, setup, instanced_geometry, teardown);
  g_test_add ("/bindings/instanced-objects", Fixture, NULL, setup, instanced_bindings, teardown);
  return g_test_run ();
}
