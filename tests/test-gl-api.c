#include "resource-test-utils.h"
#include <math.h>

static void
context_version (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  gboolean desktop = epoxy_is_desktop_gl ();
  g_assert_cmpint (desktop, ==, g_strcmp0 (g_getenv ("GTHREE_TEST_GL_API"), "gles") != 0);
  g_assert_cmpint (epoxy_gl_version (), >=, desktop ? 33 : 30);
  g_test_message ("GL: %s; GLSL: %s", glGetString (GL_VERSION),
                  glGetString (GL_SHADING_LANGUAGE_VERSION));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
lod_selection (Fixture *fixture, gconstpointer unused)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (45, 1, 0.1, 30));
  g_autoptr(GthreeLOD) lod = gthree_lod_new ();
  g_autoptr(GthreeGroup) parent = gthree_group_new ();
  gthree_object_set_position_xyz (GTHREE_OBJECT (parent), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (parent));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (lod));
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (4, 4, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) red = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMeshBasicMaterial) green = gthree_mesh_basic_material_new ();
  graphene_vec3_t color;
  gthree_mesh_basic_material_set_color (red, graphene_vec3_init (&color, 1, 0, 0));
  gthree_mesh_basic_material_set_color (green, graphene_vec3_init (&color, 0, 1, 0));
  g_autoptr(GthreeMesh) near_mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (red));
  g_autoptr(GthreeMesh) far_mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (green));
  g_assert_null (gthree_lod_get_object_for_distance (lod, 5));
  gthree_object_add_child (GTHREE_OBJECT (parent), GTHREE_OBJECT (far_mesh));
  gthree_lod_add_level (lod, GTHREE_OBJECT (far_mesh), -10, 0.2);
  gthree_lod_add_level (lod, GTHREE_OBJECT (near_mesh), 0, 0);
  float distance, hysteresis;
  g_assert_true (gthree_lod_get_level (lod, 1, &distance, &hysteresis) == GTHREE_OBJECT (far_mesh));
  g_assert_cmpfloat (distance, ==, 10);
  g_assert_cmpfloat (hysteresis, ==, 0.2f);

  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (16, 16);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  const struct {
    float distance, zoom;
    gboolean automatic;
    guint expected;
  } views[] = { { 5, 1, TRUE, 0 }, { 9, 1, TRUE, 0 },   { 10, 1, TRUE, 1 }, { 8, 1, TRUE, 1 },
                { 7, 1, TRUE, 0 }, { 12, 1, FALSE, 0 }, { 12, 1, TRUE, 1 }, { 12, 2, TRUE, 0 } };
  for (guint i = 0; i < G_N_ELEMENTS (views); i++)
    {
      gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, views[i].distance + 2);
      gthree_camera_set_zoom (camera, views[i].zoom);
      gthree_lod_set_auto_update (lod, views[i].automatic);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      g_assert_cmpuint (gthree_lod_get_current_level (lod), ==, views[i].expected);
      guint8 pixel[4];
      glReadPixels (8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpuint (pixel[views[i].expected], ==, 255);
      g_assert_cmpuint (pixel[1 - views[i].expected], ==, 0);
    }

  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_point3d_t origin = GRAPHENE_POINT3D_INIT (0.25, 0, 14);
  graphene_ray_t ray;
  graphene_ray_init (&ray, &origin, graphene_vec3_init (&color, 0, 0, -1));
  gthree_raycaster_set_ray (raycaster, &ray);
  g_autoptr(GPtrArray) hits =
                gthree_raycaster_intersect_object (raycaster, GTHREE_OBJECT (lod), FALSE, NULL);
  g_assert_cmpuint (hits->len, ==, 1);
  GthreeRayIntersection *hit = g_ptr_array_index (hits, 0);
  g_assert_true (hit->object == GTHREE_OBJECT (far_mesh));
  g_assert_true (gthree_lod_remove_level (lod, 10));
  g_assert_null (gthree_object_get_parent (GTHREE_OBJECT (far_mesh)));
  g_assert_false (gthree_lod_remove_level (lod, 10));
  g_assert_cmpuint (gthree_lod_get_n_levels (lod), ==, 1);
}

static void
material_passes (Fixture *fixture, gconstpointer unused)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (16, 16);
  gthree_render_target_set_stencil_buffer (target, TRUE);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_renderer_set_clear_alpha (fixture->renderer, 0);

  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMaterial) mask = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  g_object_set (mask, "color-write", FALSE, "depth-write", FALSE, "stencil-write", TRUE,
                "stencil-ref", 1, "stencil-z-pass", GTHREE_STENCIL_REPLACE, "allow-override", FALSE,
                NULL);
  g_autoptr(GthreeMesh) writer = gthree_mesh_new (plane, mask);
  gthree_object_set_scale_xyz (GTHREE_OBJECT (writer), -0.5, 1, 1);
  gthree_object_set_render_order (GTHREE_OBJECT (writer), -1);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (writer));

  g_autoptr(GthreeMeshBasicMaterial) original = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) reader = gthree_mesh_new (plane, GTHREE_MATERIAL (original));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (reader));
  graphene_vec3_t green;
  g_autoptr(GthreeMaterial) fill = GTHREE_MATERIAL (gthree_mesh_basic_material_new ());
  g_object_set (fill, "stencil-write", TRUE, "stencil-func", GTHREE_COMPARE_EQUAL, "stencil-ref", 1,
                "stencil-write-mask", 0u, "depth-func", GTHREE_COMPARE_ALWAYS, "blend-mode",
                GTHREE_BLEND_CUSTOM, "blend-src", (guint) GTHREE_BLEND_FACTOR_CONSTANT_COLOR,
                "blend-dst", (guint) GTHREE_BLEND_FACTOR_ZERO, "blend-color",
                graphene_vec3_init (&green, 0, 1, 0), "blend-src-alpha",
                GTHREE_BLEND_FACTOR_CONSTANT_ALPHA, "blend-alpha", 0.5, NULL);
  gthree_scene_set_override_material (scene, fill);

  guint8 pixel[4];
  const guint8 black[] = { 0, 0, 0, 0 };
  for (int pass = 0; pass < 2; pass++)
    {
      gthree_object_set_position_xyz (GTHREE_OBJECT (writer), pass ? 0.5 : -0.5, 0, 0);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glReadPixels (pass ? 12 : 4, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpuint (pixel[0], ==, 0);
      g_assert_cmpuint (pixel[1], ==, 255);
      g_assert_cmpuint (pixel[2], ==, 0);
      g_assert_cmpint (ABS ((int) pixel[3] - 128), <=, 1);
      glReadPixels (pass ? 4 : 12, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpmem (pixel, 4, black, 4);
    }

  gthree_scene_set_override_material (scene, NULL);
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (writer));
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (reader));
  const float vertices[] = { -1, -1, 0.5, 1, -1, 0.5, 0, 1, 0.5, -1, -1, 0, 0, 1, 0, 1, -1, 0 };
  g_autoptr(GthreeGeometry) layers = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", vertices, 6, 3);
  gthree_geometry_add_attribute (layers, "position", position);
  g_object_set (original, "side", GTHREE_SIDE_DOUBLE, "transparent", TRUE, "opacity", 0.5, NULL);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (layers, GTHREE_MATERIAL (original));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  for (int single = 0; single <= 1; single++)
    {
      gthree_material_set_force_single_pass (GTHREE_MATERIAL (original), single);
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glReadPixels (8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (ABS ((int) pixel[3] - (single ? 128 : 192)), <=, 1);
      g_assert_cmpint (gthree_material_get_side (GTHREE_MATERIAL (original)), ==,
                       GTHREE_SIDE_DOUBLE);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
count_render_callback (GthreeObject *object,
                       GthreeRenderer *renderer,
                       GthreeScene *scene,
                       GthreeCamera *camera,
                       gpointer data)
{
  (*(guint *) data)++;
}

static void
shader_errors (Fixture *fixture, gconstpointer unused)
{
  const char *vertex =
      "void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }";
  const char *fragments[] = {
    "void main() { invalid_shader; }", "#include <missing_chunk>\nvoid main() {}",
    "#include missing_delimiters\nvoid main() {}",
    "varying vec3 mismatch; void main() { gl_FragColor = vec4(mismatch, 1.0); }"
  };
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_autoptr(GError) error = NULL;
  guint callback_count = 0;
  guint8 pixel[4];
  const guint8 green[] = { 0, 255, 0, 255 };
  const guint8 red[] = { 255, 0, 0, 255 };

  if (!fixture->renderer)
    return;
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (guint i = 0; i <= G_N_ELEMENTS (fragments); i++)
    {
      g_autoptr(GthreeShader) shader = gthree_shader_new (
          NULL, NULL,
          i == G_N_ELEMENTS (fragments) ? "void main() { invalid_vertex; }"
          : i == 3
              ? "varying vec2 mismatch; void main() { mismatch = position.xy; gl_Position = vec4(position, 1.0); }"
              : vertex,
          i == G_N_ELEMENTS (fragments) ? "void main() { gl_FragColor = vec4(1.0); }"
                                        : fragments[i]);
      g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
      for (int pass = 0; pass < 2; pass++)
        {
          g_assert_false (gthree_renderer_render (fixture->renderer, scene, camera, &error));
          g_assert_error (error, GTHREE_RENDERER_ERROR,
                          (i == 3 ? GTHREE_RENDERER_ERROR_LINK : GTHREE_RENDERER_ERROR_SHADER));
          g_clear_error (&error);
          g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
        }
      gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
    }

  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, NULL, vertex,
      "#ifndef WORKING\ninvalid_fragment\n#endif\nvoid main() { gl_FragColor = vec4(1.0, 0.0, 0.0, 1.0); }");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_before_render_callback (GTHREE_OBJECT (mesh), count_render_callback,
                                            &callback_count, NULL);
  glClearColor (0, 1, 0, 1);
  glClear (GL_COLOR_BUFFER_BIT);
  g_assert_false (gthree_renderer_compile (fixture->renderer, scene, camera, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_SHADER);
  g_clear_error (&error);
  gthree_shader_set_define (shader, "WORKING", NULL);
  g_assert_true (gthree_renderer_compile (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (callback_count, ==, 0);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpmem (pixel, 4, green, 4);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (callback_count, ==, 1);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpmem (pixel, 4, red, 4);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  gthree_object_remove_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  const char *version = epoxy_is_desktop_gl () ? "#version 330 core\n" : "#version 300 es\n";
  g_autofree char *raw_vertex = g_strconcat (
      version, "uniform mat4 projectionMatrix, modelViewMatrix; in vec3 position;\n", vertex, NULL);
  g_autofree char *raw_fragment = g_strconcat (
      version,
      "precision highp float; out vec4 color; void main() { color = vec4(0, GREEN, 0, 1); }", NULL);
  g_autoptr(GthreeShader) raw = gthree_shader_new (NULL, NULL, raw_vertex, raw_fragment);
  gthree_shader_set_define (raw, "GREEN", "1.0");
  g_autoptr(GthreeRawShaderMaterial) raw_material = gthree_raw_shader_material_new (raw);
  gthree_mesh_set_material (mesh, 0, GTHREE_MATERIAL (raw_material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpmem (pixel, 4, green, 4);
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (gthree_renderer_compile (fixture->renderer, scene, camera, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_INACTIVE);
}

static void
framebuffer_errors (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeRenderTarget) good = gthree_render_target_new (8, 8);
  g_autoptr(GthreeRenderTarget) bad = gthree_render_target_new (0, 8);
  g_autoptr(GthreeRenderTarget) cube = gthree_render_target_new_cube (8);
  g_autoptr(GError) error = NULL;
  GLint original, restored;
  if (!fixture->renderer)
    return;
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, good, 0, 0, &error));
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &original);
  for (int pass = 0; pass < 4; pass++)
    {
      if (pass == 1)
        gthree_render_target_set_size (bad, -1, 8);
      if (pass == 2)
        gthree_render_target_set_texture_format (bad, GTHREE_MEMORY_FORMAT_R8G8B8);
      if (pass == 3)
        {
          GLint maximum;
          glGetIntegerv (GL_MAX_TEXTURE_SIZE, &maximum);
          gthree_render_target_set_size (bad, maximum + 1, 1);
        }
      g_assert_false (gthree_renderer_set_render_target (fixture->renderer, bad, 0, 0, &error));
      g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
      g_clear_error (&error);
      g_assert_false (gthree_resource_is_realized_for (GTHREE_RESOURCE (bad), fixture->renderer));
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == good);
      glGetIntegerv (GL_FRAMEBUFFER_BINDING, &restored);
      g_assert_cmpint (restored, ==, original);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  gthree_render_target_set_size (bad, 8, 8);
  gthree_render_target_set_texture_format (bad, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, bad, 0, 0, &error));
  g_assert_no_error (error);
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  g_assert_false (gthree_renderer_set_render_target (fixture->renderer, cube, 6, 0, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
  g_clear_error (&error);
  g_assert_false (gthree_renderer_set_render_target (fixture->renderer, bad, 0, 32, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
  g_clear_error (&error);
  g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == bad);

  gthree_texture_set_generate_mipmaps (gthree_render_target_get_texture (cube), TRUE);
  gthree_texture_set_min_filter (gthree_render_target_get_texture (cube),
                                 GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  for (int face = 0; face < 6; face++)
    for (int level = 0; level <= 3; level++)
      {
        g_assert_true (
            gthree_renderer_set_render_target (fixture->renderer, cube, face, level, &error));
        g_assert_no_error (error);
        g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, face);
        g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, level);
        g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
      }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
assert_target_mip (Fixture *fixture, GthreeRenderTarget *target, int face, const guint8 *expected)
{
  const cairo_rectangle_int_t area = { 0, 0, 1, 1 };
  guint8 pixel[4];

  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, face, 1, &area,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixel,
                                                   sizeof pixel, 0, FALSE, NULL));
  g_test_message ("Face %d mip 1: %u,%u,%u,%u; expected %u,%u,%u,%u", face, pixel[0], pixel[1],
                  pixel[2], pixel[3], expected[0], expected[1], expected[2], expected[3]);
  g_assert_cmpmem (pixel, sizeof pixel, expected, 4);
}

static void
mipmap_updates (Fixture *fixture, gconstpointer data)
{
  gboolean cube = GPOINTER_TO_INT (data);
  g_autoptr(GthreeRenderTarget) target =
                cube ? gthree_render_target_new_cube (8) : gthree_render_target_new (8, 8);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  const guint8 green[] = { 0, 255, 0, 255 };
  const guint8 red[] = { 255, 0, 0, 255 };
  const guint8 blue[] = { 0, 0, 255, 255 };
  graphene_vec3_t color;

  if (!fixture->renderer)
    return;

  g_assert_true (gthree_texture_get_mipmaps_auto_update (texture));
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  g_autoptr(GthreeRenderTarget) clone = gthree_render_target_clone (target);
  g_assert_false (
      gthree_texture_get_mipmaps_auto_update (gthree_render_target_get_texture (clone)));

  for (int face = 0; face < (cube ? 6 : 1); face++)
    {
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, face, 1, NULL));
      gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 0, 1, 0));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 1, 0, 0));
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, face, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      gthree_texture_load (texture, fixture->renderer, 0);
      assert_target_mip (fixture, target, face, green);
    }

  gthree_render_target_update_mipmap (target, fixture->renderer);
  for (int face = 0; face < (cube ? 6 : 1); face++)
    assert_target_mip (fixture, target, face, red);

  gthree_texture_set_mipmaps_auto_update (texture, TRUE);
  for (int face = 0; face < (cube ? 6 : 1); face++)
    {
      gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 0, 0, 1));
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, face, 1, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      assert_target_mip (fixture, target, face, blue);
      gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 0, 1, 0));
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, face, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      assert_target_mip (fixture, target, face, green);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
texture_mipmap_updates (Fixture *fixture, gconstpointer data)
{
  gboolean cube = GPOINTER_TO_INT (data);
  guint8 pixels[8 * 8 * 4];
  const guint8 red[] = { 255, 0, 0, 255 };
  const guint8 green[] = { 0, 255, 0, 255 };
  g_autoptr(GthreeTexture) texture = NULL;
  GLuint framebuffer;
  guint8 pixel[4];

  if (!fixture->renderer)
    return;

  for (guint i = 0; i < sizeof pixels; i += 4)
    memcpy (pixels + i, red, 4);
  g_autoptr(GBytes) bytes = g_bytes_new (pixels, sizeof pixels);
  if (cube)
    {
      GBytes *faces[6] = { bytes, bytes, bytes, bytes, bytes, bytes };
      texture = GTHREE_TEXTURE (
          gthree_cube_texture_new_from_bytes (faces, 8, 32, GTHREE_MEMORY_FORMAT_R8G8B8A8));
    }
  else
    texture = gthree_texture_new_from_bytes (bytes, 8, 8, 32, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  gthree_texture_load (texture, fixture->renderer, 0);
  glGenFramebuffers (1, &framebuffer);
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                          cube ? GL_TEXTURE_CUBE_MAP_POSITIVE_X : GL_TEXTURE_2D,
                          gthree_texture_get_gl_texture (texture, fixture->renderer), 1);
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  glClearColor (0, 1, 0, 1);
  glClear (GL_COLOR_BUFFER_BIT);

  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  gthree_texture_set_needs_update (texture);
  gthree_texture_load (texture, fixture->renderer, 0);
  glReadPixels (0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpmem (pixel, sizeof pixel, green, sizeof green);
  gthree_texture_set_mipmaps_auto_update (texture, TRUE);
  gthree_texture_load (texture, fixture->renderer, 0);
  glReadPixels (0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpmem (pixel, sizeof pixel, red, sizeof red);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  glDeleteFramebuffers (1, &framebuffer);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
cube_camera_mipmap_updates (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new_cube (8);
  g_autoptr(GthreeCubeCamera) camera = gthree_cube_camera_new (0.1, 10, target);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  GthreeTexture *texture = gthree_render_target_get_texture (target);
  const guint8 red[] = { 255, 0, 0, 255 };
  const guint8 green[] = { 0, 255, 0, 255 };
  graphene_vec3_t color;

  if (!fixture->renderer)
    return;

  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 1, 0, 0));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_texture_get_generate_mipmaps (texture));
  g_assert_true (gthree_texture_get_mipmaps_auto_update (texture));
  for (int face = 0; face < 6; face++)
    assert_target_mip (fixture, target, face, red);

  gthree_texture_set_mipmaps_auto_update (texture, FALSE);
  gthree_scene_set_background_color (scene, graphene_vec3_init (&color, 0, 1, 0));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_texture_get_generate_mipmaps (texture));
  g_assert_false (gthree_texture_get_mipmaps_auto_update (texture));
  for (int face = 0; face < 6; face++)
    assert_target_mip (fixture, target, face, red);
  gthree_render_target_update_mipmap (target, fixture->renderer);
  for (int face = 0; face < 6; face++)
    assert_target_mip (fixture, target, face, green);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
readback_validation (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (4, 4);
  g_autoptr(GError) error = NULL;
  guint8 pixels[64];
  cairo_rectangle_int_t region = { 0, 0, 4, 4 };
  if (!fixture->renderer)
    return;
  g_assert_false (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                    GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                    sizeof pixels, 0, FALSE, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK);
  g_clear_error (&error);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  for (int test = 0; test < 7; test++)
    {
      region.x = test == 0 ? -1 : test == 1 ? G_MAXINT : 0;
      region.width = test == 2 ? 5 : 4;
      g_assert_false (gthree_render_target_read_pixels (
          target, fixture->renderer, test == 3 ? 1 : 0, test == 4 ? 1 : 0, &region,
          GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels, test == 5 ? sizeof pixels - 1 : sizeof pixels,
          test == 6 ? 15 : 0, FALSE, &error));
      g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK);
      g_clear_error (&error);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  gthree_render_target_set_size (target, 2, 2);
  g_assert_false (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                    GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                    sizeof pixels, 0, FALSE, &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_READBACK);
  g_clear_error (&error);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  g_assert_true (gthree_render_target_read_pixels (target, fixture->renderer, 0, 0, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   sizeof pixels, 0, FALSE, &error));
  g_assert_no_error (error);
}

static void
readback_cube_mips (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeRenderTarget) cube = gthree_render_target_new_cube (8);
  g_autoptr(GthreeRenderTarget) other = gthree_render_target_new (8, 8);
  g_autoptr(GError) error = NULL;
  guint8 pixels[8 * 8 * 4];
  if (!fixture->renderer)
    return;
  GthreeTexture *texture = gthree_render_target_get_texture (cube);
  gthree_texture_set_generate_mipmaps (texture, TRUE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  for (int face = 0; face < 6; face++)
    {
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, cube, face, 0, &error));
      glClearColor (face / 5.0f, 1 - face / 5.0f, 0, 1);
      glClear (GL_COLOR_BUFFER_BIT);
    }
  gthree_render_target_update_mipmap (cube, fixture->renderer);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, cube, 4, 2, &error));
  for (int face = 0; face < 6; face++)
    for (int level = 0; level <= 3; level++)
      {
        GLint draw, read, restored;
        glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &draw);
        glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &read);
        g_assert_true (gthree_render_target_read_pixels (cube, fixture->renderer, face, level, NULL,
                                                         GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                         sizeof pixels, 0, FALSE, &error));
        g_assert_no_error (error);
        for (int i = 0; i < (8 >> level) * (8 >> level); i++)
          {
            g_assert_cmpint (ABS (pixels[4 * i] - face * 51), <=, 1);
            g_assert_cmpint (ABS (pixels[4 * i + 1] - (255 - face * 51)), <=, 1);
            g_assert_cmpint (pixels[4 * i + 3], ==, 255);
          }
        glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &restored);
        g_assert_cmpint (restored, ==, draw);
        glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &restored);
        g_assert_cmpint (restored, ==, read);
        g_assert_cmpint (gthree_renderer_get_active_cube_face (fixture->renderer), ==, 4);
        g_assert_cmpint (gthree_renderer_get_active_mipmap_level (fixture->renderer), ==, 2);
        GLint attachment_level;
        glGetFramebufferAttachmentParameteriv (GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                               GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL,
                                               &attachment_level);
        g_assert_cmpint (attachment_level, ==, 2);
      }
  gthree_texture_set_generate_mipmaps (gthree_render_target_get_texture (other), TRUE);
  gthree_texture_set_min_filter (gthree_render_target_get_texture (other),
                                 GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, other, 0, 1, &error));
  glClearColor (1, 0, 0, 1);
  glClear (GL_COLOR_BUFFER_BIT);
  g_assert_true (gthree_render_target_read_pixels (other, fixture->renderer, 0, 1, NULL,
                                                   GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                   sizeof pixels, 0, FALSE, &error));
  g_assert_cmpint (pixels[0], ==, 255);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
readback_float (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (2, 2);
  g_autoptr(GError) error = NULL;
  float pixels[16];
  if (!fixture->renderer)
    return;
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  glClearColor (0.25, 0.5, 0.75, 1);
  glClear (GL_COLOR_BUFFER_BIT);
  g_assert_true (gthree_render_target_read_pixels (
      target, fixture->renderer, 0, 0, NULL, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) pixels, sizeof pixels, 0, TRUE, &error));
  g_assert_no_error (error);
  for (int i = 0; i < G_N_ELEMENTS (pixels); i++)
    g_assert_cmpfloat_with_epsilon (pixels[i], (i % 4 + 1) * 0.25, 0.00001);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
external_state_reset (Fixture *fixture, gconstpointer unused)
{
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  graphene_vec3_t color;
  GLint viewport[4], scissor[4], framebuffer;
  GLuint pack_buffer, sampler;
  const guint8 white[16] = { 255, 255, 255, 255, 255, 255, 255, 255,
                             255, 255, 255, 255, 255, 255, 255, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (white, sizeof white);
  g_autoptr(GthreeTexture) texture =
                gthree_texture_new_from_bytes (bytes, 2, 2, 8, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  guint8 pixel[4];

  if (!fixture->renderer)
    return;

  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_mesh_basic_material_set_map (material, texture);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  gthree_mesh_basic_material_set_color (material, graphene_vec3_init (&color, 1, 0, 0));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_renderer_set_viewport (fixture->renderer, 0, 0, 8, 8);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &framebuffer);
  glClearColor (0, 1, 0, 1);
  glClear (GL_COLOR_BUFFER_BIT);

  gthree_renderer_set_scissor (fixture->renderer, 0, 0, 4, 8);
  gthree_renderer_set_scissor_test (fixture->renderer, TRUE);
  glScissor (0, 0, 0, 0);
  glViewport (0, 0, 0, 0);
  glUseProgram (0);
  glBindVertexArray (0);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  glColorMask (GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
  glDepthMask (GL_FALSE);
  glDepthFunc (GL_GREATER);
  glEnable (GL_RASTERIZER_DISCARD);
  glEnable (GL_STENCIL_TEST);
  glEnable (GL_POLYGON_OFFSET_FILL);
  glPolygonOffset (100, 100);
  glBlendFunc (GL_ZERO, GL_ZERO);
  glGenBuffers (1, &pack_buffer);
  glBindBuffer (GL_PIXEL_PACK_BUFFER, pack_buffer);
  glBufferData (GL_PIXEL_PACK_BUFFER, 64, NULL, GL_STREAM_READ);
  glPixelStorei (GL_PACK_ROW_LENGTH, 7);
  glGenSamplers (1, &sampler);
  glSamplerParameteri (sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_NEAREST);
  glBindSampler (0, sampler);
  if (epoxy_is_desktop_gl ())
    {
      glPolygonMode (GL_FRONT_AND_BACK, GL_LINE);
      glDisable (GL_TEXTURE_CUBE_MAP_SEAMLESS);
      glPixelStorei (GL_PACK_SWAP_BYTES, GL_TRUE);
      glPixelStorei (GL_UNPACK_SWAP_BYTES, GL_TRUE);
    }

  gthree_renderer_reset_state (fixture->renderer);
  if (epoxy_is_desktop_gl ())
    g_assert_true (glIsEnabled (GL_TEXTURE_CUBE_MAP_SEAMLESS));
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &viewport[0]);
  g_assert_cmpint (viewport[0], ==, framebuffer);
  glGetIntegerv (GL_VIEWPORT, viewport);
  glGetIntegerv (GL_SCISSOR_BOX, scissor);
  const GLint expected_viewport[] = { 0, 0, 8, 8 };
  const GLint expected_scissor[] = { 0, 0, 4, 8 };
  g_assert_cmpmem (viewport, sizeof viewport, expected_viewport, sizeof expected_viewport);
  g_assert_cmpmem (scissor, sizeof scissor, expected_scissor, sizeof expected_scissor);
  g_assert_true (gthree_renderer_get_scissor_test (fixture->renderer));
  g_assert_cmpfloat (graphene_rect_get_width (gthree_renderer_get_viewport (fixture->renderer)), ==,
                     8);
  g_assert_cmpfloat (graphene_rect_get_width (gthree_renderer_get_scissor (fixture->renderer)), ==,
                     4);
  gthree_renderer_set_scissor_test (fixture->renderer, FALSE);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  const guint8 red[] = { 255, 0, 0, 255 };
  g_assert_cmpmem (pixel, sizeof pixel, red, sizeof red);
  glDeleteBuffers (1, &pack_buffer);
  glDeleteSamplers (1, &sampler);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
external_texture (Fixture *fixture, gconstpointer data)
{
  const guint8 colors[][4] = { { 255, 0, 0, 255 }, { 0, 0, 255, 255 }, { 0, 255, 0, 255 } };
  g_autoptr(GBytes) bytes = g_bytes_new_static (colors[0], 4);
  g_autoptr(GthreeTexture) texture =
                gthree_texture_new_from_bytes (bytes, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (4, 4);
  GLuint handles[2];
  guint8 pixel[4];

  if (!fixture->renderer)
    return;

  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  gthree_mesh_basic_material_set_map (material, texture);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  glGenTextures (2, handles);
  for (int i = 0; i < 2; i++)
    {
      glBindTexture (GL_TEXTURE_2D, handles[i]);
      glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, colors[1]);
    }

  for (int pass = 0; pass < 3; pass++)
    {
      if (pass != 1)
        gthree_texture_take_gl_texture (texture, fixture->renderer, handles[pass == 0 ? 0 : 1]);
      else
        {
          guint64 version = gthree_texture_get_image_version (texture, fixture->renderer);
          glBindTexture (GL_TEXTURE_2D, handles[0]);
          glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, colors[2]);
          gthree_texture_notify_gl_changed (texture, fixture->renderer);
          g_assert_cmpuint (gthree_texture_get_image_version (texture, fixture->renderer), >,
                            version);
        }
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      glReadPixels (2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpmem (pixel, 4, colors[pass == 1 ? 2 : 1], 4);
    }
  g_assert_false (glIsTexture (handles[0]));
  gthree_renderer_unrealize (fixture->renderer);
  g_assert_false (glIsTexture (handles[1]));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
target_download (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeRenderTarget) source = NULL;
  g_autoptr(GthreeRenderTarget) other = NULL;
  const cairo_rectangle_int_t area = { 1, 1, 2, 2 };
  graphene_vec3_t color;

  if (!fixture->renderer)
    return;

  source = gthree_render_target_new (4, 4);
  other = gthree_render_target_new (4, 4);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 1, 0, 0));
  gthree_renderer_clear (fixture->renderer, TRUE, FALSE, FALSE);
  gthree_render_target_set_scissor (source, 0, 2, 4, 2);
  gthree_render_target_set_scissor_test (source, TRUE);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, source, 0, 0, NULL));
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 0, 0, 1));
  gthree_renderer_clear (fixture->renderer, TRUE, FALSE, FALSE);
  gthree_render_target_set_scissor_test (source, FALSE);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, other, 0, 0, NULL));
  gthree_renderer_set_clear_color (fixture->renderer, graphene_vec3_init (&color, 0, 1, 0));
  gthree_renderer_clear (fixture->renderer, TRUE, FALSE, FALSE);

  for (int pass = 0; pass < 4; pass++)
    {
      int stride = pass < 2 ? 12 : 11;
      GthreeRenderTarget *current = pass == 0 ? other : NULL;
      GLint read_fbo, draw_fbo, restored;
      guint8 pixels[24];

      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, current, 0, 0, NULL));
      glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
      glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
      GLuint buffer;
      glGenBuffers (1, &buffer);
      glBindBuffer (GL_PIXEL_PACK_BUFFER, buffer);
      glBufferData (GL_PIXEL_PACK_BUFFER, 256, NULL, GL_STREAM_READ);
      glPixelStorei (GL_PACK_ALIGNMENT, 8);
      glPixelStorei (GL_PACK_ROW_LENGTH, 9);
      glPixelStorei (GL_PACK_SKIP_PIXELS, 2);
      glPixelStorei (GL_PACK_SKIP_ROWS, 3);
      if (epoxy_is_desktop_gl ())
        glPixelStorei (GL_PACK_SWAP_BYTES, GL_TRUE);
      memset (pixels, 0x5a, sizeof pixels);
      g_assert_true (gthree_render_target_read_pixels (source, fixture->renderer, 0, 0, &area,
                                                       GTHREE_MEMORY_FORMAT_R8G8B8A8, pixels,
                                                       stride + 8, stride, pass % 2 != 0, NULL));
      GLint pack;
      glGetIntegerv (GL_PIXEL_PACK_BUFFER_BINDING, &pack);
      g_assert_cmpuint (pack, ==, buffer);
      glGetIntegerv (GL_PACK_ALIGNMENT, &pack);
      g_assert_cmpint (pack, ==, 8);
      glGetIntegerv (GL_PACK_ROW_LENGTH, &pack);
      g_assert_cmpint (pack, ==, 9);
      glGetIntegerv (GL_PACK_SKIP_PIXELS, &pack);
      g_assert_cmpint (pack, ==, 2);
      glGetIntegerv (GL_PACK_SKIP_ROWS, &pack);
      g_assert_cmpint (pack, ==, 3);
      glBindBuffer (GL_PIXEL_PACK_BUFFER, 0);
      glDeleteBuffers (1, &buffer);
      glPixelStorei (GL_PACK_ALIGNMENT, 4);
      glPixelStorei (GL_PACK_ROW_LENGTH, 0);
      glPixelStorei (GL_PACK_SKIP_PIXELS, 0);
      glPixelStorei (GL_PACK_SKIP_ROWS, 0);
      if (epoxy_is_desktop_gl ())
        {
          glGetIntegerv (GL_PACK_SWAP_BYTES, &pack);
          g_assert_cmpint (pack, ==, GL_TRUE);
          glPixelStorei (GL_PACK_SWAP_BYTES, GL_FALSE);
        }
      for (int y = 0; y < 2; y++)
        {
          gboolean red = (y == 0) == (pass % 2 == 0);
          for (int x = 0; x < 2; x++)
            {
              guint8 *pixel = pixels + y * stride + x * 4;
              g_assert_cmpint (pixel[0], ==, red ? 255 : 0);
              g_assert_cmpint (pixel[1], ==, 0);
              g_assert_cmpint (pixel[2], ==, red ? 0 : 255);
              g_assert_cmpint (pixel[3], ==, 255);
            }
          for (int x = 8; x < stride; x++)
            g_assert_cmpint (pixels[y * stride + x], ==, 0x5a);
        }
      g_assert_true (gthree_renderer_get_render_target (fixture->renderer) == current);
      glGetIntegerv (GL_READ_FRAMEBUFFER_BINDING, &restored);
      g_assert_cmpint (restored, ==, read_fbo);
      glGetIntegerv (GL_DRAW_FRAMEBUFFER_BINDING, &restored);
      g_assert_cmpint (restored, ==, draw_fbo);
    }
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, other, 0, 0, NULL));
  guint8 pixel[4];
  glReadPixels (2, 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (pixel[0], ==, 0);
  g_assert_cmpint (pixel[1], ==, 255);
  g_assert_cmpint (pixel[2], ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
shader_variant (Fixture *fixture, gconstpointer data)
{
  const char *name = data;
  const char *library = "basic";
  GthreeProgramParameters parameters = { 0 };
  GthreeShader *shader;
  GthreeProgram *program;
  GLint handle, linked;

  if (!fixture->renderer)
    return;

  parameters.precision = GTHREE_PRECISION_HIGH;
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
  else if (g_str_equal (name, "shadow") || g_str_equal (name, "point-shadow"))
    {
      library = "phong";
      if (g_str_equal (name, "point-shadow"))
        parameters.num_point_lights = parameters.num_point_light_shadows = 1;
      else
        parameters.num_dir_lights = parameters.num_dir_light_shadows = 1;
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
  else if (g_str_equal (name, "iridescence") || g_str_equal (name, "standard-indirect") ||
           g_str_equal (name, "physical-indirect"))
    {
      library = g_str_equal (name, "standard-indirect") ? "standard" : "physical";
      parameters.iridescence = !g_str_equal (name, "standard-indirect");
      parameters.clearcoat = parameters.sheen = g_str_equal (name, "physical-indirect");
      parameters.env_map = TRUE;
      parameters.env_map_mode = GTHREE_MAPPING_CUBE_REFLECTION;
      parameters.envmap_pmrem = TRUE;
      parameters.envmap_max_lod = 5;
      parameters.num_dir_lights = g_str_equal (name, "iridescence") ? 1 : 0;
      parameters.num_hemi_lights = g_str_equal (name, "physical-indirect") ? 1 : 0;
    }
  else if (g_str_equal (name, "displacement"))
    parameters.displacement_map = TRUE;

  shader = gthree_clone_shader_from_library (library);
  program = gthree_program_new (shader, &parameters, fixture->renderer, NULL);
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
      texture =
          GTHREE_TEXTURE (gthree_cube_texture_new_from_bytes (faces, 4, 4 * channels, format));
    }
  else
    texture = gthree_texture_new_from_bytes (bytes, 4, 4, 4 * channels, format, 0);
  gthree_texture_set_encoding (texture,
                               srgb ? GTHREE_ENCODING_FORMAT_SRGB : GTHREE_ENCODING_FORMAT_LINEAR);
  uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  gthree_uniforms_set_texture (uniforms, "source", texture);
  shader = gthree_shader_new (
      NULL, uniforms, NULL,
      cube
          ? "uniform samplerCube source; void main() { gl_FragColor = textureCube(source, vec3(1.0, 0.0, 0.0)); }"
          : "uniform sampler2D source; void main() { gl_FragColor = texture2D(source, vec2(0.5)); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  for (int i = 0; i < 3; i++)
    {
      float c = color[i] / 255.f;
      int expected =
          srgb ? roundf (255 * (c <= 0.04045f ? c / 12.92f : powf ((c + 0.055f) / 1.055f, 2.4f)))
               : color[i];
      g_assert_cmpint (actual[i], >=, expected - 1);
      g_assert_cmpint (actual[i], <=, expected + 1);
    }
  g_object_unref (uniforms);
}

static void
texture_rgb_stride (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  const guint8 red[] = { 255, 0, 0, 255 };
  const guint8 green[] = { 0, 255, 0, 255 };
  GLuint framebuffer;
  glGenFramebuffers (1, &framebuffer);
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  for (int stride = 6; stride <= 9; stride++)
    {
      g_autofree guint8 *storage = g_malloc0 (21);
      guint8 *pixels = storage + 1;
      memcpy (pixels + 3, red, 3);
      memcpy (pixels + stride + 3, green, 3);
      g_autoptr(GthreeTexture) texture = gthree_texture_new_from_memory (
          pixels, 2, 2, stride, GTHREE_MEMORY_FORMAT_R8G8B8, 0, NULL, NULL);
      gthree_texture_set_generate_mipmaps (texture, FALSE);
      gthree_texture_load (texture, fixture->renderer, 0);
      glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                              gthree_texture_get_gl_texture (texture, fixture->renderer), 0);
      g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
      guint8 actual[2][4];
      g_test_message ("Unaligned RGB texture with %d-byte rows", stride);
      glReadPixels (1, 0, 1, 2, GL_RGBA, GL_UNSIGNED_BYTE, actual);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
      g_assert_cmpmem (actual[0], 4, red, 4);
      g_assert_cmpmem (actual[1], 4, green, 4);
    }
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  glDeleteFramebuffers (1, &framebuffer);
}

static void
background_color_encoding (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const guint8 color[4] = { 128, 64, 32, 255 };
  guint8 pixels[4 * 4 * 4];
  for (int i = 0; i < 16; i++)
    memcpy (pixels + 4 * i, color, 4);
  g_autoptr(GBytes) bytes = g_bytes_new (pixels, sizeof pixels);
  g_autoptr(GthreeTexture) texture = NULL;
  if (GPOINTER_TO_INT (data))
    {
      GBytes *faces[6] = { bytes, bytes, bytes, bytes, bytes, bytes };
      texture = GTHREE_TEXTURE (
          gthree_cube_texture_new_from_bytes (faces, 4, 16, GTHREE_MEMORY_FORMAT_R8G8B8A8));
    }
  else
    texture = gthree_texture_new_from_bytes (bytes, 4, 4, 16, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_LINEAR);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_scene_set_background_texture (scene, texture);
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 100));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  gthree_renderer_set_size (fixture->renderer, 8, 8);
  gthree_renderer_set_tone_mapping (fixture->renderer, GTHREE_TONE_MAPPING_REINHARD);
  gthree_renderer_set_tone_mapping_exposure (fixture->renderer, 2);
  for (int frame = 0; frame < 3; frame++)
    {
      gboolean srgb = frame != 1;
      gthree_texture_set_encoding (texture, srgb ? GTHREE_ENCODING_FORMAT_SRGB
                                                 : GTHREE_ENCODING_FORMAT_LINEAR);
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, NULL, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      guint8 actual[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
      for (int c = 0; c < 3; c++)
        {
          float value = color[c] / 255.f;
          float mapped = 2 * value / (1 + 2 * value);
          float expected = srgb ? value : 1.055f * powf (mapped, 1.f / 2.4f) - 0.055f;
          g_assert_cmpfloat_with_epsilon (actual[c] / 255.f, expected, 2.f / 255);
        }
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      float linear[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, linear);
      for (int c = 0; c < 3; c++)
        {
          float value = color[c] / 255.f;
          float expected = srgb ? powf ((value + 0.055f) / 1.055f, 2.4f) : value;
          g_assert_cmpfloat_with_epsilon (linear[c], expected, 0.002);
        }
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
sky_cube_faces (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeSky) sky = NULL;
  g_autoptr(GthreeCubeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_vec3_t sun;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  sky = gthree_sky_new ();
  gthree_sky_set_turbidity (sky, 0);
  gthree_sky_set_rayleigh (sky, 3);
  gthree_sky_set_mie_directional_g (sky, 0.7);
  gthree_sky_set_cloud_coverage (sky, 0);
  gthree_sky_set_sun_position (sky, graphene_vec3_init (&sun, -0.8, 0.19, 0.56));
  gthree_object_set_scale_uniform (GTHREE_OBJECT (sky), 450000);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (sky));
  target = gthree_render_target_new_cube (16);
  camera = gthree_cube_camera_new (1, 500000, target);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (camera));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  for (int face = 0; face < 6; face++)
    {
      guint8 pixel[4];
      g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, face, 0, NULL));
      glReadPixels (8, 8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_test_message ("face %d: %u %u %u", face, pixel[0], pixel[1], pixel[2]);
      g_assert_cmpint (pixel[0] + pixel[1] + pixel[2], >, 0);
    }

  gthree_render_target_set_size (target, 17, 17);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  gthree_sky_set_sun_position (sky, graphene_vec3_y_axis ());
  const cairo_rectangle_int_t center = { 8, 8, 1, 1 };
  float with_sun[4], without_sun[4];
  g_assert_true (gthree_sky_get_show_sun_disc (sky));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_render_target_read_pixels (
      target, fixture->renderer, 2, 0, &center, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) with_sun, sizeof with_sun, 0, FALSE, NULL));

  g_object_set (sky, "show-sun-disc", FALSE, NULL);
  g_assert_false (gthree_sky_get_show_sun_disc (sky));
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_render_target_read_pixels (
      target, fixture->renderer, 2, 0, &center, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) without_sun, sizeof without_sun, 0, FALSE, NULL));
  g_assert_cmpfloat (without_sun[0], >, 0);
  g_assert_cmpfloat (with_sun[0], >, 100 * without_sun[0]);

  gthree_sky_set_turbidity (sky, 10);
  gthree_sky_set_rayleigh (sky, 2);
  gthree_sky_set_sun_position (sky, graphene_vec3_init (&sun, -0.5, 0.8660254, 0));
  float clear[4], cloudy[4];
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_render_target_read_pixels (
      target, fixture->renderer, 2, 0, &center, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) clear, sizeof clear, 0, FALSE, NULL));

  gthree_sky_set_cloud_coverage (sky, 1);
  gthree_sky_set_cloud_density (sky, 1);
  gthree_cube_camera_update (camera, fixture->renderer, scene);
  g_assert_true (gthree_render_target_read_pixels (
      target, fixture->renderer, 2, 0, &center, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT,
      (guint8 *) cloudy, sizeof cloudy, 0, FALSE, NULL));
  g_assert_cmpfloat (cloudy[0], >, clear[0]);
  g_assert_cmpfloat (cloudy[0] * clear[2], >, clear[0] * cloudy[2]);
}

static void
sprite_center (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeSpriteMaterial) material = NULL;
  g_autoptr(GthreeSprite) sprite = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_vec3_t red;
  graphene_vec2_t center;

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  material = gthree_sprite_material_new ();
  gthree_sprite_material_set_color (material, graphene_vec3_init (&red, 1, 0, 0));
  sprite = gthree_sprite_new (GTHREE_MATERIAL (material));
  gthree_object_set_scale_uniform (GTHREE_OBJECT (sprite), 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (sprite));
  camera = GTHREE_CAMERA (gthree_orthographic_camera_new (-2, 2, 2, -2, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int i = 0; i < 2; i++)
    {
      guint8 pixel[4];
      gthree_sprite_set_center (sprite, graphene_vec2_init (&center, i, i));
      g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
      int inside = i ? 8 : 24, outside = i ? 24 : 8;
      glReadPixels (inside, inside, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 255);
      glReadPixels (outside, outside, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 0);
    }
}

static void
depth_texture_sampling (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeTexture) depth = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) output = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  g_autoptr(GthreeShaderMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  GthreeUniformsDefinition definition = { "source", GTHREE_UNIFORM_TYPE_TEXTURE, NULL };
  GthreeUniforms *uniforms;
  guint8 pixel[4];

  if (!fixture->renderer)
    return;

  target = gthree_render_target_new (8, 8);
  depth = gthree_texture_new_empty (0, 0, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  gthree_texture_set_min_filter (depth, GPOINTER_TO_INT (data));
  gthree_texture_set_mag_filter (depth, GTHREE_FILTER_LINEAR);
  gthree_render_target_set_depth_texture (target, depth);
  gthree_render_target_set_stencil_buffer (target, FALSE);
  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, NULL, 0, 0, NULL));
  gthree_texture_load (depth, fixture->renderer, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);

  uniforms = gthree_uniforms_new_from_definitions (&definition, 1);
  gthree_uniforms_set_texture (uniforms, "source", depth);
  shader = gthree_shader_new (
      NULL, uniforms, NULL,
      "uniform sampler2DShadow source; void main() { gl_FragColor = vec4(texture(source, vec3(0.5)), 0.0, 0.0, 1.0); }");
  material = gthree_shader_material_new (shader);
  geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  output = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, output, 0, 0, NULL));
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  g_assert_cmpint (pixel[0], ==, 255);
  g_object_unref (uniforms);
}

static void
physical_environment_pixels (Fixture *fixture, gconstpointer data)
{
  const int size = 33;
  g_autoptr(GthreeCubeTexture) environment = NULL;
  g_autoptr(GthreeMeshPhysicalMaterial) material = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  g_autoptr(GthreeDirectionalLight) light = NULL;
  GBytes *faces[6];
  const float roughness[] = { 0, 0.01, 0.1, 0.5, 1 };
  graphene_vec3_t white;

  if (!fixture->renderer)
    return;

  for (int face = 0; face < 6; face++)
    {
      guint16 pixels[16 * 16 * 4];
      /* Half floats: RGB = 100, alpha = 1. */
      for (int i = 0; i < 16 * 16; i++)
        {
          pixels[4 * i] = pixels[4 * i + 1] = pixels[4 * i + 2] = 0x5640;
          pixels[4 * i + 3] = 0x3c00;
        }
      faces[face] = g_bytes_new (pixels, sizeof pixels);
    }
  environment = gthree_cube_texture_new_from_bytes (faces, 16, 16 * 8,
                                                    GTHREE_MEMORY_FORMAT_R16G16B16A16_FLOAT);
  for (int face = 0; face < 6; face++)
    g_bytes_unref (faces[face]);
  scene = gthree_scene_new ();
  gthree_scene_set_environment (scene, GTHREE_TEXTURE (environment));
  material = gthree_mesh_physical_material_new ();
  gthree_mesh_standard_material_set_color (GTHREE_MESH_STANDARD_MATERIAL (material),
                                           graphene_vec3_init (&white, 1, 1, 1));
  light = gthree_directional_light_new (&white, 100);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 0, 0, 3);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  geometry = gthree_geometry_new_sphere (1, 64, 32);
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  target = gthree_render_target_new (size, size);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  gthree_renderer_set_clear_alpha (fixture->renderer, 0);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int variant = 0; variant < 4; variant++)
    for (guint r = 0; r < G_N_ELEMENTS (roughness); r++)
      {
        float pixels[size * size * 4];
        int covered = 0;
        gthree_mesh_physical_material_set_clearcoat (material, variant & 2 ? 1 : 0);
        gthree_mesh_standard_material_set_metalness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                     variant & 1);
        gthree_mesh_standard_material_set_roughness (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                     roughness[r]);
        g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
        glReadPixels (0, 0, size, size, GL_RGBA, GL_FLOAT, pixels);
        g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
        for (int i = 0; i < size * size; i++)
          if (pixels[4 * i + 3] > 0.5)
            {
              covered++;
              for (int c = 0; c < 3; c++)
                {
                  g_assert_true (isfinite (pixels[4 * i + c]));
                  g_assert_cmpfloat (pixels[4 * i + c], >, 1);
                }
            }
        g_assert_cmpint (covered, >, 200);
      }
}

static void
tone_mapping_pixels (Fixture *fixture, gconstpointer data)
{
  GthreeToneMapping mapping = GPOINTER_TO_INT (data);
  g_autoptr(GthreeScene) scene = NULL;
  g_autoptr(GthreeCamera) camera = NULL;
  g_autoptr(GthreeGeometry) geometry = NULL;
  g_autoptr(GthreeMeshBasicMaterial) material = NULL;
  g_autoptr(GthreeMesh) mesh = NULL;
  g_autoptr(GthreeRenderTarget) target = NULL;
  graphene_vec3_t color;
  const float source[] = { 0.5, 0.25, 0.125 };
  float pixel[4];

  if (!fixture->renderer)
    return;

  scene = gthree_scene_new ();
  camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 3);
  geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  material = gthree_mesh_basic_material_new ();
  gthree_mesh_basic_material_set_color (
      material, graphene_vec3_init (&color, source[0], source[1], source[2]));
  mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_renderer_set_tone_mapping (fixture->renderer, mapping);
  gthree_renderer_set_tone_mapping_exposure (fixture->renderer, 1.5);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  for (int c = 0; c < 3; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], source[c], 0.0001);
  g_autoptr(GthreeRenderTarget) output = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (output, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_autoptr(GthreePass) pass = gthree_output_pass_new ();
  gthree_pass_render (pass, fixture->renderer, output, target, 0, FALSE, FALSE);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  for (int c = 0; c < 3; c++)
    {
      g_assert_true (isfinite (pixel[c]));
      g_assert_cmpfloat (pixel[c], >, 0);
      g_assert_cmpfloat (pixel[c], <, 1);
      if (mapping == GTHREE_TONE_MAPPING_CINEON)
        {
          float x = source[c] * 1.5f - 0.004f;
          float expected = powf ((x * (6.2f * x + 0.5f)) / (x * (6.2f * x + 1.7f) + 0.06f), 2.2f);
          expected = expected <= 0.0031308f ? 12.92f * expected
                                            : 1.055f * powf (expected, 1.f / 2.4f) - 0.055f;
          g_assert_cmpfloat_with_epsilon (pixel[c], expected, 0.0002f);
        }
    }
}

int
main (int argc, char **argv)
{
  const char *variants[] = { "basic",
                             "morph",
                             "instanced-morph",
                             "skinning",
                             "shadow",
                             "point-shadow",
                             "normal-map",
                             "displacement",
                             "iridescence",
                             "standard-indirect",
                             "physical-indirect" };
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/gl-api/readback-validation", Fixture, NULL, setup, readback_validation, teardown);
  g_test_add ("/gl-api/readback-cube-mips", Fixture, NULL, setup, readback_cube_mips, teardown);
  g_test_add ("/gl-api/readback-float", Fixture, NULL, setup, readback_float, teardown);
  g_test_add ("/gl-api/framebuffer-errors", Fixture, NULL, setup, framebuffer_errors, teardown);
  g_test_add ("/gl-api/shader-errors", Fixture, NULL, setup, shader_errors, teardown);
  g_test_add ("/gl-api/lod", Fixture, NULL, setup, lod_selection, teardown);
  g_test_add ("/gl-api/material-passes", Fixture, NULL, setup, material_passes, teardown);
  g_test_add ("/gl-api/context-version", Fixture, NULL, setup, context_version, teardown);
  g_test_add ("/gl-api/mipmap-updates/2d", Fixture, GINT_TO_POINTER (FALSE), setup, mipmap_updates,
              teardown);
  g_test_add ("/gl-api/mipmap-updates/cube", Fixture, GINT_TO_POINTER (TRUE), setup, mipmap_updates,
              teardown);
  g_test_add ("/gl-api/mipmap-updates/upload-2d", Fixture, GINT_TO_POINTER (FALSE), setup,
              texture_mipmap_updates, teardown);
  g_test_add ("/gl-api/mipmap-updates/upload-cube", Fixture, GINT_TO_POINTER (TRUE), setup,
              texture_mipmap_updates, teardown);
  g_test_add ("/gl-api/mipmap-updates/cube-camera", Fixture, NULL, setup,
              cube_camera_mipmap_updates, teardown);
  g_test_add ("/gl-api/target-download", Fixture, NULL, setup, target_download, teardown);
  g_test_add ("/gl-api/external-texture", Fixture, NULL, setup, external_texture, teardown);
  g_test_add ("/gl-api/external-state-reset", Fixture, NULL, setup, external_state_reset, teardown);
  for (guint i = 0; i < G_N_ELEMENTS (variants); i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/shaders/%s", variants[i]);
      g_test_add (path, Fixture, variants[i], setup, shader_variant, teardown);
    }
  for (int i = 0; i < 8; i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/textures/%s-%s-%s", i & 1 ? "cube" : "2d",
                                               i & 2 ? "srgb" : "linear", i & 4 ? "rgba" : "rgb");
      g_test_add (path, Fixture, GINT_TO_POINTER (i), setup, texture_pixels, teardown);
    }
  g_test_add ("/gl-api/textures/rgb-stride", Fixture, NULL, setup, texture_rgb_stride, teardown);
  g_test_add ("/gl-api/sky-cube-faces", Fixture, NULL, setup, sky_cube_faces, teardown);
  g_test_add ("/gl-api/sprite-center", Fixture, NULL, setup, sprite_center, teardown);
  for (int i = GTHREE_FILTER_NEAREST; i <= GTHREE_FILTER_LINEAR_MIPMAP_LINEAR; i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/depth-texture-sampling/%d", i);
      g_test_add (path, Fixture, GINT_TO_POINTER (i), setup, depth_texture_sampling, teardown);
    }
  g_test_add ("/gl-api/physical-environment", Fixture, NULL, setup, physical_environment_pixels,
              teardown);
  for (int i = GTHREE_TONE_MAPPING_LINEAR; i <= GTHREE_TONE_MAPPING_NEUTRAL; i++)
    {
      g_autofree char *path = g_strdup_printf ("/gl-api/tone-mapping/%d", i);
      g_test_add (path, Fixture, GINT_TO_POINTER (i), setup, tone_mapping_pixels, teardown);
    }
  g_test_add ("/gl-api/background/2d-color-space", Fixture, GINT_TO_POINTER (FALSE), setup,
              background_color_encoding, teardown);
  g_test_add ("/gl-api/background/cube-color-space", Fixture, GINT_TO_POINTER (TRUE), setup,
              background_color_encoding, teardown);
  return g_test_run ();
}
