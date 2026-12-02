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
shader_pixel (Fixture *fixture,
              const char *fragment,
              const char *define,
              GthreeTexture *lut,
              guint direct_lights,
              guint8 pixel[4])
{
  const char *vertex =
      "void main() { gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }";
  GthreeUniformsDefinition definitions[] = { { "testDFG", GTHREE_UNIFORM_TYPE_TEXTURE, NULL } };
  g_autoptr(GthreeUniforms) uniforms = gthree_uniforms_new_from_definitions (definitions, 1);
  if (lut)
    {
      g_autoptr(GthreeShader) standard = gthree_clone_shader_from_library ("standard");
      gthree_uniforms_merge (uniforms, gthree_shader_get_uniforms (standard));
    }
  gthree_uniforms_set_texture (uniforms, "testDFG", lut);
  g_autofree char *source =
      lut ? g_strconcat ("#define dfgLUT testDFG\n", fragment, NULL) : g_strdup (fragment);
  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, uniforms, vertex, source);
  if (define)
    gthree_shader_set_define (shader, define, "");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  gthree_shader_material_set_use_lights (material, lut != NULL);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_autoptr(GError) error = NULL;
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  if (lut)
    {
      graphene_vec3_t white;
      g_autoptr(GthreeAmbientLight) ambient =
                    gthree_ambient_light_new (graphene_vec3_init (&white, 1, 1, 1));
      gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (ambient));
      for (guint i = 0; i < direct_lights; i++)
        {
          g_autoptr(GthreeDirectionalLight) light =
                        gthree_directional_light_new (&white, 1.f / direct_lights);
          gthree_object_set_position_xyz (GTHREE_OBJECT (light), 0, 0, 2);
          gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
        }
    }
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
  shader_pixel (fixture, fragment, "USE_ANISOTROPY", NULL, 0, pixel);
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

static void
back_face_normals (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  gboolean flat = GPOINTER_TO_INT (data);
  const char *vertex_chunks[] = { "normal_pars_vertex", NULL };
  const char *fragment_chunks[] = { "common", "normal_pars_fragment", "normalmap_pars_fragment",
                                    NULL };
  g_autofree char *vertex =
      shader_chunks (vertex_chunks, "varying vec3 vViewPosition; varying vec2 vNormalMapUv;\n"
                                    "void main() {\n"
                                    "#include <beginnormal_vertex>\n"
                                    "#include <defaultnormal_vertex>\n"
                                    "#include <normal_vertex>\n"
                                    "vec4 mvPosition = modelViewMatrix * vec4(position, 1.0);\n"
                                    "vViewPosition = -mvPosition.xyz; vNormalMapUv = uv;\n"
                                    "gl_Position = projectionMatrix * mvPosition; }");
  g_autofree char *fragment =
      shader_chunks (fragment_chunks, "varying vec3 vViewPosition; varying vec2 vNormalMapUv;\n"
                                      "void main() {\n"
                                      "#include <normal_fragment_begin>\n"
                                      "vec3 mapped = normalize(tbn * vec3(0.6, 0.8, 1.0));\n"
                                      "gl_FragColor = vec4(mapped * 0.5 + 0.5, 1.0); }");
  g_autoptr(GthreeShader) shader = gthree_shader_new (NULL, NULL, vertex, fragment);
  gthree_shader_set_define (shader, "USE_NORMALMAP", "");
  gthree_shader_set_define (shader, "USE_NORMALMAP_TANGENTSPACE", "");
  gthree_shader_set_define (shader, flat ? "FLAT_SHADED" : "USE_TANGENT", "");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  gthree_material_set_side (GTHREE_MATERIAL (material),
                            flat ? GTHREE_SIDE_DOUBLE : GTHREE_SIDE_BACK);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (2, 2, 1, 1);
  g_autoptr(GthreeAttribute) tangent =
                gthree_attribute_new ("tangent", GTHREE_ATTRIBUTE_TYPE_FLOAT,
                                      gthree_geometry_get_position_count (geometry), 4, FALSE);
  for (int i = 0; i < gthree_attribute_get_count (tangent); i++)
    gthree_attribute_set_xyzw (tangent, i, 1, 0, 0, 1);
  gthree_geometry_add_attribute (geometry, "tangent", tangent);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  graphene_euler_t rotation;
  gthree_object_set_rotation (GTHREE_OBJECT (mesh), graphene_euler_init (&rotation, 0, 180, 0));
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (8, 8);
  g_autoptr(GError) error = NULL;
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, &error));
  gboolean rendered = gthree_renderer_render (fixture->renderer, scene, camera, &error);
  if (error)
    g_test_message ("%s", error->message);
  g_assert_true (rendered);
  guint8 pixel[4];
  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
  const guint8 expected[] = { flat ? 182 : 73, flat ? 55 : 200, 218, 255 };
  for (int i = 0; i < 4; i++)
    g_assert_cmpint (ABS (pixel[i] - expected[i]), <=, 1);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static char *
physical_fragment (const char *material, const char *output)
{
  const char *headers[] = { "common", "bsdfs", "lights_pars_begin", "lights_physical_pars_fragment",
                            NULL };
  const char *lighting[] = { "lights_fragment_begin", "lights_fragment_end", NULL };
  g_autofree char *header = shader_chunks (headers, "");
  g_autofree char *light = shader_chunks (lighting, "");
  return g_strconcat (
      "#define STANDARD\n", header,
      "void main() {\n"
      "vec3 normal = vec3(0.0, 0.0, 1.0); vec3 vViewPosition = normal;\n"
      "PhysicalMaterial material;\n"
      "ReflectedLight reflectedLight = ReflectedLight(vec3(0.0), vec3(0.0), vec3(0.0), vec3(0.0));\n",
      material, light, output, "}\n", NULL);
}

static void
direct_multiscattering (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  guint lights = GPOINTER_TO_UINT (data);
  g_autofree char *fragment = physical_fragment (
      "material.specularColor = vec3(1.0); material.specularColorBlended = vec3(1.0);\n"
      "material.specularF90 = 1.0; material.roughness = 1.0; material.diffuseContribution = vec3(0.0);\n"
      "material.diffuseColor = vec3(0.0); material.metalness = 0.0;\n",
      "gl_FragColor = vec4(reflectedLight.directSpecular * PI, 1.0);\n");
  const guint8 lut_data[] = { 32, 32, 0, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (lut_data, sizeof lut_data);
  g_autoptr(GthreeTexture) lut =
                gthree_texture_new_from_bytes (bytes, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  guint8 pixel[4];
  shader_pixel (fixture, fragment, NULL, lut, lights, pixel);
  for (int i = 0; i < 3; i++)
    g_assert_cmpint (ABS (pixel[i] - 254), <=, 1);
}

static void
diffuse_energy (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autofree char *fragment = physical_fragment (
      "material.specularColor = vec3(1.0); material.specularColorBlended = vec3(1.0);\n"
      "material.specularF90 = 1.0; material.roughness = 1.0; material.diffuseContribution = vec3(1.0);\n"
      "material.diffuseColor = vec3(1.0); material.metalness = 0.0;\n"
      "material.sheenColor = vec3(1.0); material.sheenRoughness = 0.5;\n",
      "gl_FragColor = vec4(reflectedLight.directDiffuse.r + reflectedLight.indirectDiffuse.r,\n"
      "sheenSpecularIndirect.r > 0.0 ? 1.0 : 0.0, 0.0, 1.0);\n");
  const guint8 lut_data[] = { 128, 127, 0, 255 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (lut_data, sizeof lut_data);
  g_autoptr(GthreeTexture) lut =
                gthree_texture_new_from_bytes (bytes, 1, 1, 4, GTHREE_MEMORY_FORMAT_R8G8B8A8, 0);
  guint8 pixel[4];
  shader_pixel (fixture, fragment, "USE_SHEEN", lut, GPOINTER_TO_UINT (data), pixel);
  const guint8 expected[] = { 0, 255, 0, 255 };
  g_assert_cmpmem (pixel, sizeof pixel, expected, sizeof expected);
}

static void
wireframe_bump_map (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeCamera) camera =
                GTHREE_CAMERA (gthree_orthographic_camera_new (-1, 1, 1, -1, 0.1, 10));
  gthree_object_set_position_xyz (GTHREE_OBJECT (camera), 0, 0, 2);
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_plane (1.5, 1.5, 2, 2);
  g_autoptr(GthreeMeshStandardMaterial) material = gthree_mesh_standard_material_new ();
  gthree_mesh_material_set_is_wireframe (GTHREE_MESH_MATERIAL (material), TRUE);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  graphene_vec3_t white;
  g_autoptr(GthreeDirectionalLight) light =
                gthree_directional_light_new (graphene_vec3_init (&white, 1, 1, 1), 1);
  gthree_object_set_position_xyz (GTHREE_OBJECT (light), 0, 0, 2);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (light));
  const guint8 heights[] = { 0, 255, 255, 0 };
  g_autoptr(GBytes) bytes = g_bytes_new_static (heights, sizeof heights);
  g_autoptr(GthreeTexture) bump =
                gthree_texture_new_from_bytes (bytes, 2, 2, 2, GTHREE_MEMORY_FORMAT_R8, 0);
  g_autoptr(GthreeRenderTarget) target = gthree_render_target_new (32, 32);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  guint8 expected[32 * 32 * 4], actual[sizeof expected];
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, expected);
  gboolean lit = FALSE;
  for (guint i = 0; i < sizeof expected; i += 4)
    lit |= expected[i] > 0;
  g_assert_true (lit);
  gthree_mesh_standard_material_set_bump_map (material, bump);
  g_assert_true (gthree_renderer_render (fixture->renderer, scene, camera, NULL));
  glReadPixels (0, 0, 32, 32, GL_RGBA, GL_UNSIGNED_BYTE, actual);
  g_assert_cmpmem (actual, sizeof actual, expected, sizeof expected);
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

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_autoptr(GthreeShader) library_shader = gthree_clone_shader_from_library ("basic");
  g_test_add ("/render-regressions/anisotropy-grazing", Fixture, NULL, setup, anisotropy_grazing,
              teardown);
  g_test_add ("/render-regressions/direct-multiscattering", Fixture, GUINT_TO_POINTER (1), setup,
              direct_multiscattering, teardown);
  g_test_add ("/render-regressions/direct-multiscattering-multiple-lights", Fixture,
              GUINT_TO_POINTER (3), setup, direct_multiscattering, teardown);
  g_test_add ("/render-regressions/diffuse-energy", Fixture, GUINT_TO_POINTER (1), setup,
              diffuse_energy, teardown);
  g_test_add ("/render-regressions/diffuse-energy-ambient-only", Fixture, GUINT_TO_POINTER (0),
              setup, diffuse_energy, teardown);
  g_test_add ("/render-regressions/wireframe-bump-map", Fixture, NULL, setup, wireframe_bump_map,
              teardown);
  g_test_add ("/render-regressions/back-face-tangents", Fixture, GINT_TO_POINTER (FALSE), setup,
              back_face_normals, teardown);
  g_test_add ("/render-regressions/back-face-flat-normals", Fixture, GINT_TO_POINTER (TRUE), setup,
              back_face_normals, teardown);
  g_test_add ("/render-regressions/morph-alpha", Fixture, NULL, setup, morph_alpha, teardown);
  g_test_add ("/render-regressions/target-pixel-ratio", Fixture, NULL, setup, target_pixel_ratio,
              teardown);
  g_test_add ("/render-regressions/texture-transform", Fixture, NULL, setup, texture_transform,
              teardown);
  g_test_add ("/render-regressions/point-shadows", Fixture, NULL, setup, point_shadows, teardown);
  g_test_add ("/render-regressions/target-regions", Fixture, NULL, setup, target_regions, teardown);
  return g_test_run ();
}
