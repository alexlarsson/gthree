#include "resource-test-utils.h"

static char *
shader_chunks (const char *const *names, const char *body)
{
  GString *source = g_string_new (NULL);
  for (int i = 0; names[i]; i++)
    {
      g_autofree char *path =
          g_strdup_printf ("/org/gnome/gthree/shader_chunks/%s.glsl", names[i]);
      g_autoptr(GBytes) bytes = g_resources_lookup_data (path, 0, NULL);
      g_assert_nonnull (bytes);
      g_string_append_len (source, g_bytes_get_data (bytes, NULL), g_bytes_get_size (bytes));
      g_string_append_c (source, '\n');
    }
  g_string_append (source, body);
  return g_string_free (source, FALSE);
}

static void
shader_pixel (Fixture *fixture,
              const char *fragment,
              const char *define,
              guint8 pixel[4])
{
  const char *vertex =
      "void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }";
  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, NULL, vertex, fragment);
  if (define)
    gthree_shader_set_define (shader, define, "");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
      GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_autoptr(GError) error = NULL;
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  g_assert_no_error (error);
  gboolean rendered = gthree_renderer_render (fixture->renderer, scene, camera, &error);
  if (error)
    g_test_message ("%s", error->message);
  g_assert_true (rendered);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
anisotropy_grazing (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  const char *chunks[] = { "common", "bsdfs", "lights_physical_pars_fragment", NULL };
  const char *body =
      "void main() {\n"
      "float v = V_GGX_SmithCorrelated_Anisotropic(1.0, 1.0, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0);\n"
      "gl_FragColor = vec4(isinf(v) || isnan(v) ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0), 1.0);\n"
      "}";
  g_autofree char *fragment = shader_chunks (chunks, body);
  guint8 pixel[4];
  shader_pixel (fixture, fragment, "USE_ANISOTROPY", pixel);
  const guint8 expected[] = { 0, 255, 0, 255 };
  g_assert_cmpmem (pixel, sizeof pixel, expected, sizeof expected);
}

static void
morph_alpha (Fixture *f, gconstpointer data)
{
  if (!f->renderer)
    return;

  const float p[] = { -1, -1, 0, 1, -1, 0, 0, 1, 0 };
  const float c[] = { 1, 0, 0, 1, 0, 0, 1, 0, 0 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position = gthree_attribute_new_from_float ("position", p, 3, 3);
  g_autoptr(GthreeAttribute) color = gthree_attribute_new_from_float ("color", c, 3, 3);
  g_autoptr(GthreeAttribute) morph_position = gthree_attribute_new_from_float ("target", p, 3, 3);
  g_autoptr(GthreeAttribute) morph_color = gthree_attribute_new_from_float ("target", c, 3, 3);
  gthree_geometry_add_attribute (geometry, "position", position);
  gthree_geometry_add_attribute (geometry, "color", color);
  gthree_geometry_add_morph_attribute (geometry, "position", morph_position);
  gthree_geometry_add_morph_attribute (geometry, "color", morph_color);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  gthree_material_set_vertex_colors (GTHREE_MATERIAL (material), TRUE);
  gthree_material_set_is_transparent (GTHREE_MATERIAL (material), TRUE);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), TRUE);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  gthree_renderer_set_clear_alpha (f->renderer, 0);
  g_assert_true (gthree_renderer_set_render_target (f->renderer, target, 0, 0, NULL));
  GArray *influences = gthree_mesh_get_morph_targets (mesh);
  for (int i = 0; i < 3; i++)
    {
      float influence = i * 0.5;
      g_array_index (influences, float, 0) = influence;
      g_autoptr(GError) error = NULL;
      if (!gthree_renderer_render (f->renderer, scene, camera, &error))
        g_error ("%s", error->message);
      guint8 pixel[4];
      glReadPixels (16, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      const guint8 expected[] = { 255, 0, 0, 255 };
      g_assert_cmpmem (pixel, sizeof pixel, expected, sizeof expected);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
target_pixel_ratio (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  gthree_renderer_set_pixel_ratio (fixture->renderer, 2);
  for (int offscreen = 0; offscreen < 2; offscreen++)
    {
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer,
                                                        offscreen ? target : NULL, 0, 0, NULL));
      gthree_renderer_set_viewport (fixture->renderer, 1, 2, 8, 8);
      gthree_renderer_set_scissor (fixture->renderer, 1, 2, 8, 8);
      GLint viewport[4], scissor[4];
      glGetIntegerv (GL_VIEWPORT, viewport);
      glGetIntegerv (GL_SCISSOR_BOX, scissor);
      const GLint expected[] = { 1, 2, 8, 8 };
      for (int i = 0; i < 4; i++)
        {
          g_assert_cmpint (viewport[i], ==, expected[i] * (offscreen ? 1 : 2));
          g_assert_cmpint (scissor[i], ==, viewport[i]);
        }
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_autoptr(GthreeShader) library_shader = gthree_clone_shader_from_library ("basic");
  g_test_add ("/render-regressions/anisotropy-grazing", Fixture, NULL, setup, anisotropy_grazing,
              teardown);
  g_test_add ("/render-regressions/morph-alpha", Fixture, NULL, setup, morph_alpha, teardown);
  g_test_add ("/render-regressions/target-pixel-ratio", Fixture, NULL, setup, target_pixel_ratio,
              teardown);
  return g_test_run ();
}
