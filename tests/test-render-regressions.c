#include "resource-test-utils.h"

static char *
shader_chunks (const char *const *names, const char *body)
{
  GString *source = g_string_new (NULL);
  for (int i = 0; names[i]; i++)
    {
      g_autofree char *path = g_strdup_printf ("/org/gnome/gthree/shader_chunks/%s.glsl", names[i]);
      g_autoptr(GBytes) bytes = g_resources_lookup_data (path, 0, NULL);
      g_assert_nonnull (bytes);
      g_string_append_len (source, g_bytes_get_data (bytes, NULL), g_bytes_get_size (bytes));
      g_string_append_c (source, '\n');
    }
  g_string_append (source, body);
  return g_string_free (source, FALSE);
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
      float influence = i * 0.75;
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
relative_morph (Fixture *f, gconstpointer data)
{
  if (!f->renderer)
    return;

  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position = NULL;
  g_autoptr(GthreeAttribute) morph = NULL;
  if (GPOINTER_TO_INT (data))
    {
      const guint16 vertices[] = { 0, 0, 0, 65535, 0, 0, 0, 65535, 0 };
      const gint8 offsets[] = { 127, 0, 0, 127, 0, 0, 127, 0, 0 };
      position = gthree_attribute_new ("position", GTHREE_ATTRIBUTE_TYPE_UINT16, 3, 3, TRUE);
      morph = gthree_attribute_new ("target", GTHREE_ATTRIBUTE_TYPE_INT8, 3, 3, TRUE);
      memcpy (gthree_attribute_peek_uint16 (position), vertices, sizeof vertices);
      memcpy (gthree_attribute_peek_int8 (morph), offsets, sizeof offsets);
    }
  else
    {
      const float vertices[] = { 0, 0, 0, 1, 0, 0, 0, 1, 0 };
      const float offsets[] = { 1, 0, 0, 1, 0, 0, 1, 0, 0 };
      position = gthree_attribute_new_from_float ("position", vertices, 3, 3);
      morph = gthree_attribute_new_from_float ("target", offsets, 3, 3);
    }
  const guint8 coords[] = { 0, 0, 255, 0, 0, 255 };
  g_autoptr(GthreeAttribute) uv =
                gthree_attribute_new ("uv", GTHREE_ATTRIBUTE_TYPE_UINT8, 3, 2, TRUE);
  memcpy (gthree_attribute_peek_uint8 (uv), coords, sizeof coords);
  gthree_geometry_add_attribute (geometry, "uv", uv);
  gthree_geometry_add_attribute (geometry, "position", position);
  gthree_geometry_add_morph_attribute (geometry, "position", morph);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), TRUE);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_array_index (gthree_mesh_get_morph_targets (mesh), float, 0) = 1;
  g_autoptr(GthreeInstancedMesh) instances =
                gthree_instanced_mesh_new (geometry, GTHREE_MATERIAL (material), 1);
  gthree_instanced_mesh_set_morph_at (instances, 0, mesh);
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (0, 2, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (f->renderer, target, 0, 0, NULL));
  g_autoptr(GthreeRaycaster) raycaster = gthree_raycaster_new ();
  graphene_point3d_t origin = { 1.25, 0.25, 2 };
  graphene_vec3_t direction;
  graphene_ray_t ray;
  graphene_ray_init (&ray, &origin, graphene_vec3_init (&direction, 0, 0, -1));
  gthree_raycaster_set_ray (raycaster, &ray);

  g_assert_false (gthree_geometry_get_morph_targets_relative (geometry));
  graphene_point3d_t max;
  graphene_box_get_max (gthree_geometry_get_bounding_box (geometry), &max);
  g_assert_cmpfloat (max.x, ==, 1);
  gthree_geometry_set_morph_targets_relative (geometry, TRUE);
  graphene_box_get_max (gthree_geometry_get_bounding_box (geometry), &max);
  g_assert_cmpfloat (max.x, ==, 2);
  g_assert_cmpfloat_with_epsilon (
      graphene_sphere_get_radius (gthree_geometry_get_bounding_sphere (geometry)), sqrtf (1.25),
      0.00001);

  GthreeObject *objects[] = { GTHREE_OBJECT (mesh), GTHREE_OBJECT (instances) };
  for (guint i = 0; i < G_N_ELEMENTS (objects); i++)
    {
      g_autoptr(GthreeScene) scene = gthree_scene_new ();
      gthree_object_add_child (GTHREE_OBJECT (scene), objects[i]);
      g_assert_true (gthree_renderer_render (f->renderer, scene, camera, NULL));
      guint8 pixel[4];
      glReadPixels (20, 20, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 255);
      glReadPixels (28, 28, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpint (pixel[0], ==, 0);
      g_autoptr(GPtrArray) hits =
                    gthree_raycaster_intersect_object (raycaster, objects[i], FALSE, NULL);
      g_assert_cmpuint (hits->len, ==, 1);
      GthreeRayIntersection *hit = g_ptr_array_index (hits, 0);
      g_assert_cmpfloat_with_epsilon (graphene_vec2_get_x (&hit->uv), 0.25, 0.00001);
      g_assert_cmpfloat_with_epsilon (graphene_vec2_get_y (&hit->uv), 0.25, 0.00001);
    }
}

static void
mesh_primitive_modes (Fixture *f, gconstpointer data)
{
  if (!f->renderer)
    return;

  const float vertices[] = { -0.5, -0.5, 0, 0.5, -0.5, 0, 0.5, 0.5, 0, -0.5, 0.5, 0 };
  const guint16 indices[] = { 0, 1, 2, 3 };
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new ();
  g_autoptr(GthreeAttribute) position =
                gthree_attribute_new_from_float ("position", vertices, 4, 3);
  g_autoptr(GthreeAttribute) index = gthree_attribute_new_from_uint16 ("index", indices, 4, 1);
  gthree_geometry_add_attribute (geometry, "position", position);
  gthree_geometry_set_index (geometry, index);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  graphene_vec3_t color;
  gthree_mesh_standard_material_set_color (material, graphene_vec3_init (&color, 1, 0, 0));
  gthree_mesh_standard_material_set_emissive_color (material, graphene_vec3_init (&color, 0, 1, 0));
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (f->renderer, target, 0, 0, NULL));

  const GthreeDrawMode modes[] = { GTHREE_DRAW_MODE_POINTS, GTHREE_DRAW_MODE_LINES,
                                   GTHREE_DRAW_MODE_LINE_LOOP, GTHREE_DRAW_MODE_LINE_STRIP };
  const int expected[] = { 4, 32, 64, 48 };
  for (guint i = 0; i < G_N_ELEMENTS (modes); i++)
    {
      gthree_mesh_set_draw_mode (mesh, modes[i]);
      g_assert_true (gthree_renderer_render (f->renderer, scene, camera, NULL));
      guint8 pixels[32 * 32][4];
      glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
      int colored = 0;
      for (guint j = 0; j < G_N_ELEMENTS (pixels); j++)
        if (pixels[j][0] > 0)
          {
            g_assert_cmpuint (pixels[j][1], ==, 255);
            colored++;
          }
      g_assert_cmpint (abs (colored - expected[i]), <=, i == 0 ? 0 : 4);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
infinite_perspective (Fixture *f, gconstpointer data)
{
  if (!f->renderer)
    return;

  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (100000, 100000, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), 0, 0, -100000);
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 1, 10000));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (f->renderer, target, 0, 0, NULL));

  for (int infinite = 0; infinite < 2; infinite++)
    {
      if (infinite)
        gthree_camera_set_far (camera, INFINITY);
      g_assert_true (gthree_renderer_render (f->renderer, scene, camera, NULL));
      guint8 pixel[4];
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpuint (pixel[0], ==, infinite ? 255 : 0);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
}

static void
morph_tangents (Fixture *f, gconstpointer data)
{
  if (!f->renderer)
    return;

  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  const float tangents[] = { 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1 };
  const float turned[] = { 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1 };
  g_autoptr(GthreeAttribute) tangent = gthree_attribute_new_from_float ("tangent", tangents, 4, 4);
  g_autoptr(GthreeAttribute) morph_tangent =
                gthree_attribute_new_from_float ("target", turned, 4, 4);
  gthree_geometry_add_attribute (geometry, "tangent", tangent);
  gthree_geometry_add_morph_attribute (geometry, "position",
                                       gthree_geometry_get_position (geometry));
  gthree_geometry_add_morph_attribute (geometry, "tangent", morph_tangent);

  const guint8 normal[] = { 255, 128, 160, 255 };
  g_autoptr(GthreeTexture) normal_map = gthree_texture_new_from_memory (
      normal, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  gthree_mesh_standard_material_set_normal_map (material, normal_map);
  gthree_mesh_material_set_morph_targets (GTHREE_MESH_MATERIAL (material), TRUE);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  graphene_vec3_t white;
  g_autoptr(GthreeDirectionalLight) light =
                gthree_directional_light_new (graphene_vec3_init (&white, 1, 1, 1), 2);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 2, 0, 0);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (f->renderer, target, 0, 0, NULL));

  GArray *influences = gthree_mesh_get_morph_targets (mesh);
  guint8 pixels[2][4];
  for (int i = 0; i < 2; i++)
    {
      g_array_index (influences, float, 0) = i;
      g_assert_true (gthree_renderer_render (f->renderer, scene, camera, NULL));
      glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels[i]);
      g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
    }
  g_assert_cmpint ((int) pixels[0][0] - pixels[1][0], >, 40);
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

static void
texture_transform (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const guint8 pixels[] = { 255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 255 };
  g_autoptr(GthreeTexture) texture = gthree_texture_new_from_memory (
      pixels, 2, 2, 8, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0, NULL, NULL);
  gthree_texture_set_min_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (texture, GTHREE_FILTER_NEAREST);
  gthree_texture_set_generate_mipmaps (texture, FALSE);
  gthree_texture_set_channel (texture, 1);
  graphene_vec2_t repeat, offset;
  gthree_texture_set_repeat (texture, graphene_vec2_init (&repeat, 2, 3));
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  const float uv[] = { 0.2, 0.1, 0.2, 0.1, 0.2, 0.1, 0.2, 0.1 };
  g_autoptr(GthreeAttribute) uv1 = gthree_attribute_new_from_float ("uv1", uv, 4, 2);
  gthree_geometry_add_attribute (geometry, "uv1", uv1);
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  for (int type = 0; type < 3; type++)
    {
      g_autoptr(GthreeMaterial) material =
                    type == 0   ? GTHREE_MATERIAL (gthree_mesh_basic_material_new ())
                    : type == 1 ? GTHREE_MATERIAL (gthree_mesh_standard_material_new ())
                                : GTHREE_MATERIAL (gthree_mesh_physical_material_new ());
      if (type == 0)
        gthree_mesh_basic_material_set_map (GTHREE_MESH_BASIC_MATERIAL (material), texture);
      else
        {
          graphene_vec3_t white;
          gthree_mesh_standard_material_set_emissive_color (
              GTHREE_MESH_STANDARD_MATERIAL (material), graphene_vec3_init (&white, 1, 1, 1));
          gthree_mesh_standard_material_set_emissive_map (GTHREE_MESH_STANDARD_MATERIAL (material),
                                                          texture);
        }
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, material);
      g_autoptr(GthreeScene) scene = gthree_scene_new ();
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
      for (int rotated = 0; rotated < 2; rotated++)
        {
          gthree_texture_set_rotation (texture, rotated ? G_PI_2 : 0);
          gthree_texture_set_offset (
              texture, graphene_vec2_init (&offset, rotated ? 0.5 : 0, rotated ? 0.8 : 0));
          g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
          guint8 actual[4];
          const guint8 red[] = { 255, 0, 0, 255 }, green[] = { 0, 255, 0, 255 };
          glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, actual);
          g_assert_cmpmem (actual, 4, rotated ? green : red, 4);
          g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
        }
    }
}

static void
point_shadows (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  const float directions[][3] = { { 1, 0.15, -0.2 },  { -1, -0.2, 0.15 }, { 0.15, 1, -0.2 },
                                  { -0.2, -1, 0.15 }, { -0.2, 0.15, 1 },  { 0.15, -0.2, -1 } };
  const float light_position[] = { 1, 2, -1 };
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  graphene_vec3_t white;
  g_autoptr(GthreePointLight) light =
                gthree_point_light_new (graphene_vec3_init (&white, 1, 1, 1), 1, 10);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 1, 2, -1);
  gthree_object_set_cast_shadow (GTHREE_OBJECT (light), TRUE);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  GthreeLightShadow *shadow = gthree_light_get_shadow (GTHREE_LIGHT (light));
  gthree_light_shadow_set_map_size (shadow, 64, 32);
  gthree_light_shadow_set_radius (shadow, 0);
  g_autoptr(GthreeGeometry) box = gthree_geometry_new_box (0.5, 0.5, 0.5, 1, 1, 1);
  g_autoptr(GthreeMeshBasicMaterial) caster_material = gthree_mesh_basic_material_new ();
  g_autoptr(GPtrArray) casters = g_ptr_array_new_with_free_func (g_object_unref);
  for (int i = 0; i < 6; i++)
    {
      GthreeMesh *caster = gthree_mesh_new (box, GTHREE_MATERIAL (caster_material));
      gthree_object_set_position_xyz (
          GTHREE_OBJECT (caster), light_position[0] + directions[i][0] * 2,
          light_position[1] + directions[i][1] * 2, light_position[2] + directions[i][2] * 2);
      gthree_object_set_cast_shadow (GTHREE_OBJECT (caster), TRUE);
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (caster));
      g_ptr_array_add (casters, caster);
    }

  const char *vertex = "void main() { gl_Position = vec4(position.xy, 0.0, 1.0); }";
  const char *chunks[] = { "common", "shadowmap_pars_fragment", NULL };
  const char *body =
      "uniform vec3 probeCoord; void main() { PointLightShadow s = pointLightShadows[0];"
      "float v = getPointShadow(pointShadowMap[0], s.shadowMapSize, s.shadowIntensity,"
      "s.shadowBias, s.shadowRadius, vec4(probeCoord, 1.0), s.shadowCameraNear, s.shadowCameraFar);"
      "gl_FragColor = vec4(vec3(v), 1.0); }";
  g_autofree char *fragment = shader_chunks (chunks, body);
  g_autoptr(GthreeShader) standard = gthree_clone_shader_from_library ("standard");
  GthreeUniforms *uniforms = gthree_shader_get_uniforms (standard);
  gthree_uniforms_add (uniforms, gthree_uniform_newq (g_quark_from_static_string ("probeCoord"),
                                                      GTHREE_UNIFORM_TYPE_VECTOR3));
  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, uniforms, vertex, fragment);
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  gthree_shader_material_set_use_lights (material, TRUE);
  gthree_material_set_depth_test (GTHREE_MATERIAL (material), FALSE);
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) probe = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
  gthree_object_set_receive_shadow (GTHREE_OBJECT (probe), TRUE);
  gthree_object_set_is_frustum_culled (GTHREE_OBJECT (probe), FALSE);
  gthree_object_set_render_order (GTHREE_OBJECT (probe), 100);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (probe));
  g_autoptr(GthreeCamera) camera = GTHREE_CAMERA (gthree_perspective_camera_new (60, 1, 0.1, 100));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 10);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_renderer_set_shadow_map_enabled (fixture->renderer, TRUE);
  gthree_renderer_set_shadow_map_type (fixture->renderer, GPOINTER_TO_INT (data));
  for (int iteration = 0; iteration < 3; iteration++)
    {
      if (iteration == 1)
        gthree_light_shadow_set_map_size (shadow, 32, 16);
      if (iteration == 2)
        for (guint i = 0; i < casters->len; i++)
          gthree_object_set_cast_shadow (g_ptr_array_index (casters, i), FALSE);
      for (int face = 0; face < 6; face++)
        for (int behind = 0; behind < 2; behind++)
          {
            graphene_vec3_t coordinate;
            graphene_vec3_init_from_float (&coordinate, directions[face]);
            graphene_vec3_scale (&coordinate, behind ? 3 : 1, &coordinate);
            gthree_uniforms_set_vec3 (uniforms, "probeCoord", &coordinate);
            g_autoptr(GError) error = NULL;
            gboolean rendered = gthree_renderer_render (fixture->renderer, scene, camera, &error);
            if (error)
              g_test_message ("%s", error->message);
            g_assert_true (rendered);
            guint8 pixel[4];
            glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
            g_test_message ("iteration %d face %d behind %d: %u", iteration, face, behind,
                            pixel[0]);
            g_assert_cmpint (pixel[0], ==, behind && iteration != 2 ? 0 : 255);
            g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
          }
      GthreeRenderTarget *map = gthree_light_shadow_get_map (shadow);
      g_assert_true (gthree_render_target_get_is_cube (map));
      g_assert_cmpint (gthree_render_target_get_width (map), ==, iteration == 0 ? 64 : 32);
      g_assert_cmpint (gthree_render_target_get_height (map), ==,
                       gthree_render_target_get_width (map));
      g_assert_cmpfloat (gthree_camera_get_far (gthree_light_shadow_get_camera (shadow)), ==, 10);
    }

  g_autoptr(GthreeShader) discard_shader =
                gthree_shader_new (NULL, NULL, vertex, "void main() { discard; }");
  g_autoptr(GthreeShaderMaterial) discard = gthree_shader_material_new (discard_shader);
  GthreeObject *caster = g_ptr_array_index (casters, 0);
  gthree_object_set_cast_shadow (caster, TRUE);
  gthree_object_set_custom_distance_material (caster, GTHREE_MATERIAL (discard));
  graphene_vec3_t coordinate;
  graphene_vec3_init_from_float (&coordinate, directions[0]);
  graphene_vec3_scale (&coordinate, 3, &coordinate);
  gthree_uniforms_set_vec3 (uniforms, "probeCoord", &coordinate);
  guint8 pixel[4];
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (pixel[0], ==, 255);

  gthree_object_set_custom_distance_material (caster, NULL);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, &error));
  g_assert_no_error (error);
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  g_assert_cmpint (pixel[0], ==, 0);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
target_regions (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;
  GthreeRenderer *renderer = fixture->renderer;
  gthree_renderer_set_pixel_ratio (renderer, 2);
  gthree_renderer_set_viewport (renderer, 1, 2, 20, 16);
  gthree_renderer_set_scissor (renderer, 3, 4, 8, 7);
  gthree_renderer_set_scissor_test (renderer, TRUE);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 24);
  g_autoptr(GthreeRenderTarget) cube = gthree_render_target_new_cube (16);
  g_autoptr(GthreeRenderTarget) bad = gthree_render_target_new (0, 8);
  gthree_render_target_set_samples (target, 4);
  gthree_render_target_set_viewport (target, 2, 3, 12, 10);
  gthree_render_target_set_scissor (target, 4, 5, 6, 7);
  gthree_render_target_set_viewport (cube, 1, 2, 8, 9);
  gthree_render_target_set_scissor (cube, 2, 3, 5, 6);
  gthree_render_target_set_scissor_test (cube, TRUE);
  GthreeRenderTarget *targets[] = { target, cube, target, NULL };
  const GLint viewports[][4] = {
    { 2, 3, 12, 10 }, { 1, 2, 8, 9 }, { 2, 3, 12, 10 }, { 2, 4, 40, 32 }
  };
  const GLint scissors[][4] = { { 4, 5, 6, 7 }, { 2, 3, 5, 6 }, { 4, 5, 6, 7 }, { 6, 8, 16, 14 } };
  for (int pass = 0; pass < 2; pass++)
    for (guint i = 0; i < G_N_ELEMENTS (targets); i++)
      {
        g_assert_true (gthree_renderer_set_render_target (renderer, targets[i],
                                                          targets[i] == cube ? 4 : 0, 0, NULL));
        for (int failure = 0; failure < 2; failure++)
          {
            if (failure)
              {
                g_autoptr(GError) error = NULL;
                g_assert_false (gthree_renderer_set_render_target (renderer, bad, 0, 0, &error));
                g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_FRAMEBUFFER);
              }
            GLint actual[4];
            glGetIntegerv (GL_VIEWPORT, actual);
            g_assert_cmpmem (actual, sizeof actual, viewports[i], sizeof actual);
            glGetIntegerv (GL_SCISSOR_BOX, actual);
            g_assert_cmpmem (actual, sizeof actual, scissors[i], sizeof actual);
            g_assert_cmpint (glIsEnabled (GL_SCISSOR_TEST), ==, targets[i] != target);
            g_assert_true (gthree_renderer_get_render_target (renderer) == targets[i]);
            g_assert_cmpfloat (graphene_rect_get_x (gthree_renderer_get_viewport (renderer)), ==,
                               1);
            g_assert_cmpfloat (graphene_rect_get_width (gthree_renderer_get_viewport (renderer)),
                               ==, 20);
            g_assert_cmpfloat (graphene_rect_get_x (gthree_renderer_get_scissor (renderer)), ==, 3);
            g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
          }
      }
}

static void
array_camera_views (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  GthreeRenderer *renderer = fixture->renderer;
  gboolean offscreen = GPOINTER_TO_INT (data) == 1;
  gboolean managed = GPOINTER_TO_INT (data) == 2;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeArrayCamera) array = gthree_array_camera_new ();
  g_autoptr(GthreeGeometry) plane = gthree_geometry_new_plane (1.5, 1.5, 1, 1);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (64, 64);
  int scale = offscreen ? 1 : 2;

  gthree_renderer_set_pixel_ratio (renderer, 2);
  gthree_renderer_set_viewport (renderer, 0, 0, 32, 32);
  if (offscreen)
    g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, NULL));
  if (managed)
    gthree_renderer_set_output_buffer_samples (renderer, 4);
  else
    gthree_renderer_set_output_buffer_type (renderer, GTHREE_OUTPUT_BUFFER_TYPE_UNSIGNED_BYTE);

  for (int i = 0; i < 2; i++)
    {
      float x = i == 0 ? -3 : 3;
      g_autoptr(GthreeMeshBasicMaterial) material = gthree_mesh_basic_material_new ();
      graphene_vec3_t color;
      gthree_mesh_basic_material_set_color (material,
                                            graphene_vec3_init (&color, i == 0, i == 1, 0));
      g_autoptr(GthreeMesh) mesh = gthree_mesh_new (plane, GTHREE_MATERIAL (material));
      gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), x, 0, 0);
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));

      g_autoptr(GthreePerspectiveCamera) eye = gthree_perspective_camera_new (50, 1, 0.1, 10);
      gthree_object_set_position_xyz (GTHREE_OBJECT (eye), x, 0, 2);
      graphene_rect_t viewport =
          GRAPHENE_RECT_INIT ((4 + 32 * i) / scale, 4 / scale, 24 / scale, 24 / scale);
      gthree_array_camera_add_camera (array, eye, &viewport);
    }

  gthree_renderer_set_clear_color (renderer, graphene_vec3_z_axis ());
  gthree_renderer_clear (renderer, TRUE, TRUE, TRUE);
  gthree_renderer_set_clear_color (renderer, graphene_vec3_zero ());
  if (offscreen)
    {
      gthree_render_target_set_scissor (target, 6, 4, 50, 24);
      gthree_render_target_set_scissor_test (target, TRUE);
      g_assert_true (gthree_renderer_set_render_target (renderer, target, 0, 0, NULL));
    }
  else
    {
      gthree_renderer_set_scissor (renderer, 3, 2, 25, 12);
      gthree_renderer_set_scissor_test (renderer, TRUE);
    }

  g_autoptr(GError) error = NULL;
  gboolean rendered = gthree_renderer_render (renderer, scene, GTHREE_CAMERA (array), &error);
  g_assert_no_error (error);
  g_assert_true (rendered);

  const int samples[] = { 16, 48, 32, 5, 58 };
  const guint8 expected[][3] = {
    { 255, 0, 0 }, { 0, 255, 0 }, { 0, 0, 255 }, { 0, 0, 255 }, { 0, 0, 255 }
  };
  for (guint i = 0; i < G_N_ELEMENTS (samples); i++)
    {
      guint8 pixel[4];
      glReadPixels (samples[i], 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
      g_assert_cmpmem (pixel, 3, expected[i], 3);
    }

  GLint viewport[4], scissor[4];
  const GLint expected_viewport[] = { 0, 0, 64, 64 };
  const GLint expected_scissor[] = { 6, 4, 50, 24 };
  glGetIntegerv (GL_VIEWPORT, viewport);
  glGetIntegerv (GL_SCISSOR_BOX, scissor);
  g_assert_cmpmem (viewport, sizeof viewport, expected_viewport, sizeof expected_viewport);
  g_assert_cmpmem (scissor, sizeof scissor, expected_scissor, sizeof expected_scissor);
  g_assert_true (glIsEnabled (GL_SCISSOR_TEST));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_autoptr(GthreeShader) library_shader = gthree_clone_shader_from_library ("basic");
  g_test_add ("/render-regressions/morph-alpha", Fixture, NULL, setup, morph_alpha, teardown);
  g_test_add ("/render-regressions/relative-morph", Fixture, NULL, setup, relative_morph, teardown);
  g_test_add ("/render-regressions/quantized-morph", Fixture, GINT_TO_POINTER (TRUE), setup,
              relative_morph, teardown);
  g_test_add ("/render-regressions/morph-tangents", Fixture, NULL, setup, morph_tangents, teardown);
  g_test_add ("/render-regressions/mesh-primitive-modes", Fixture, NULL, setup,
              mesh_primitive_modes, teardown);
  g_test_add ("/render-regressions/infinite-perspective", Fixture, NULL, setup,
              infinite_perspective, teardown);
  g_test_add ("/render-regressions/target-pixel-ratio", Fixture, NULL, setup, target_pixel_ratio,
              teardown);
  g_test_add ("/render-regressions/texture-transform", Fixture, NULL, setup, texture_transform,
              teardown);
  g_test_add ("/render-regressions/point-shadows/pcf", Fixture,
              GINT_TO_POINTER (GTHREE_SHADOW_MAP_TYPE_PCF), setup, point_shadows, teardown);
  g_test_add ("/render-regressions/point-shadows/basic", Fixture,
              GINT_TO_POINTER (GTHREE_SHADOW_MAP_TYPE_BASIC), setup, point_shadows, teardown);
  g_test_add ("/render-regressions/target-regions", Fixture, NULL, setup, target_regions, teardown);
  g_test_add ("/render-regressions/array-camera/window", Fixture, GINT_TO_POINTER (0), setup,
              array_camera_views, teardown);
  g_test_add ("/render-regressions/array-camera/target", Fixture, GINT_TO_POINTER (1), setup,
              array_camera_views, teardown);
  g_test_add ("/render-regressions/array-camera/managed", Fixture, GINT_TO_POINTER (2), setup,
              array_camera_views, teardown);
  return g_test_run ();
}
