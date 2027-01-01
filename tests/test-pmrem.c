#include "resource-test-utils.h"
#include <math.h>

static GthreeCubeTexture *
direction_cube (int size)
{
  GBytes *faces[6];
  GthreeCubeTexture *cube;

  for (int face = 0; face < 6; face++)
    {
      guint8 *pixels = g_malloc (size * size * 4);
      for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++)
          {
            float u = 2.f * (x + 0.5f) / size - 1;
            float v = 2.f * (y + 0.5f) / size - 1;
            float directions[6][3] = { { 1, -v, -u }, { -1, -v, u }, { u, 1, v },
                                       { u, -1, -v }, { u, -v, 1 },  { -u, -v, -1 } };
            float *d = directions[face];
            float length = sqrtf (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            for (int c = 0; c < 3; c++)
              pixels[4 * (y * size + x) + c] = roundf (255 * (0.5f + 0.25f * d[c] / length));
            pixels[4 * (y * size + x) + 3] = 255;
          }
      faces[face] = g_bytes_new_take (pixels, size * size * 4);
    }
  cube = gthree_cube_texture_new_from_bytes (faces, size, size * 4, GTHREE_MEMORY_FORMAT_R8G8B8A8);
  for (int face = 0; face < 6; face++)
    g_bytes_unref (faces[face]);
  gthree_texture_set_generate_mipmaps (GTHREE_TEXTURE (cube), FALSE);
  gthree_texture_set_min_filter (GTHREE_TEXTURE (cube), GTHREE_FILTER_LINEAR);
  return cube;
}

static void
face_boundaries (Fixture *fixture, gconstpointer data)
{
  g_autoptr(GthreeCubeTexture) source = NULL;
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeTexture) filtered = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  GthreeProgram *program;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeProgramParameters parameters = { 0 };
  int size = GPOINTER_TO_INT (data);
  int output_size = MAX (256, size);
  int max_mip = log2 (output_size) - 3;
  GLint handle, position, direction_location, mip_location;
  GLuint vao, buffer;
  const float triangle[] = { -1, -1, 0, 3, -1, 0, -1, 3, 0 };

  if (!fixture->renderer)
    return;

  source = direction_cube (size);
  filtered = gthree_renderer_generate_pmrem (fixture->renderer, GTHREE_TEXTURE (source), &error);
  g_assert_no_error (error);
  g_assert_nonnull (filtered);
  g_assert_true (gthree_texture_get_is_pmrem (filtered));
  g_assert_cmpint (gthree_texture_get_mapping (filtered), ==, GTHREE_MAPPING_CUBE_REFLECTION);
  g_assert_cmpint (gthree_texture_get_width (filtered), ==, output_size);
  g_assert_cmpint (gthree_texture_get_height (filtered), ==, output_size);
  g_assert_cmpint (gthree_texture_get_max_mip_level (filtered), ==, max_mip);
  g_assert_false (gthree_texture_get_generate_mipmaps (filtered));
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  shader = gthree_shader_new (
      NULL, NULL, "void main() { gl_Position = vec4(position, 1.0); }",
      "uniform samplerCube envMap;\nuniform vec3 direction;\nuniform float mip;\n"
      "void main() { gl_FragColor = vec4(textureLod(envMap, direction, mip).rgb, 1.0); }");
  parameters.precision = GTHREE_PRECISION_HIGH;
  parameters.env_map = TRUE;
  parameters.env_map_mode = GTHREE_MAPPING_CUBE_REFLECTION;
  parameters.envmap_pmrem = TRUE;
  parameters.envmap_max_lod = max_mip;
  program = gthree_program_new (shader, &parameters, fixture->renderer, NULL);
  gthree_program_use (program);
  glGetIntegerv (GL_CURRENT_PROGRAM, &handle);
  position = glGetAttribLocation (handle, "position");
  direction_location = glGetUniformLocation (handle, "direction");
  mip_location = glGetUniformLocation (handle, "mip");
  g_assert_cmpint (position, >=, 0);
  g_assert_cmpint (direction_location, >=, 0);
  g_assert_cmpint (mip_location, >=, 0);
  glUniform1i (glGetUniformLocation (handle, "envMap"), 0);
  target = gthree_render_target_new (8, 8);
  gthree_render_target_set_texture_format (target, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
  g_assert_true (gthree_renderer_set_render_target (fixture->renderer, target, 0, 0, NULL));
  gthree_texture_load (filtered, fixture->renderer, 0);
  GLint last_level;
  glGetTexParameteriv (GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAX_LEVEL, &last_level);
  g_assert_cmpint (last_level, ==, max_mip);
  if (epoxy_is_desktop_gl ())
    for (int face = 0; face < 6; face++)
      {
        GLint width, format;
        glGetTexLevelParameteriv (GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, max_mip, GL_TEXTURE_WIDTH,
                                  &width);
        glGetTexLevelParameteriv (GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, max_mip,
                                  GL_TEXTURE_INTERNAL_FORMAT, &format);
        g_assert_cmpint (width, ==, 8);
        g_assert_cmpint (format, ==, GL_RGBA16F);
        glGetTexLevelParameteriv (GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, max_mip + 1,
                                  GL_TEXTURE_WIDTH, &width);
        g_assert_cmpint (width, ==, 0);
      }
  glGenVertexArrays (1, &vao);
  glBindVertexArray (vao);
  glGenBuffers (1, &buffer);
  glBindBuffer (GL_ARRAY_BUFFER, buffer);
  glBufferData (GL_ARRAY_BUFFER, sizeof triangle, triangle, GL_STATIC_DRAW);
  glEnableVertexAttribArray (position);
  glVertexAttribPointer (position, 3, GL_FLOAT, FALSE, 0, NULL);
  glDisable (GL_DEPTH_TEST);

  for (int step = 0; step <= 2 * max_mip; step++)
    {
      float mip = 0.5f * step;
      float max_difference = 0;
      float max_deviation = 0;
      float response = 0;
      glUniform1f (mip_location, mip);
      /* Isotropic filtering attenuates this directional color field uniformly. */
      for (int axis = 0; axis < 3; axis++)
        {
          float d[3] = { 0 }, pixel[4];
          d[axis] = 1;
          glUniform3fv (direction_location, 1, d);
          glDrawArrays (GL_TRIANGLES, 0, 3);
          glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixel);
          response += (pixel[axis] - 0.5f) * (axis == 0 ? -1 : 1) / 3;
        }
      for (int axis = 0; axis < 3; axis++)
        for (int signs = 0; signs < 4; signs++)
          for (int position = -1; position <= 1; position++)
            {
              float pixels[2][4];
              for (int side = 0; side < 2; side++)
                {
                  float d[3];
                  d[axis] = (signs & 1 ? -1 : 1) * (side ? 1.001f : 0.999f);
                  d[(axis + 1) % 3] = signs & 2 ? -1 : 1;
                  d[(axis + 2) % 3] = position * 0.75f;
                  glUniform3fv (direction_location, 1, d);
                  glDrawArrays (GL_TRIANGLES, 0, 3);
                  glReadPixels (4, 4, 1, 1, GL_RGBA, GL_FLOAT, pixels[side]);
                  float length = sqrtf (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                  for (int c = 0; c < 3; c++)
                    {
                      float expected = 0.5f + response * d[c] / length * (c == 0 ? -1 : 1);
                      max_deviation = MAX (max_deviation, fabsf (pixels[side][c] - expected));
                    }
                }
              for (int c = 0; c < 3; c++)
                {
                  g_assert_true (isfinite (pixels[0][c]));
                  g_assert_true (isfinite (pixels[1][c]));
                  max_difference = MAX (max_difference, fabsf (pixels[0][c] - pixels[1][c]));
                }
            }
      g_test_message ("mip %g: maximum seam difference %g", mip, max_difference);
      g_test_message ("mip %g: response %g, maximum directional error %g", mip, response,
                      max_deviation);
      g_assert_cmpfloat (response, >, 0.05f);
      g_assert_cmpfloat (max_difference, <, 0.02f);
      g_assert_cmpfloat (max_deviation, <, 0.02f);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  glDeleteBuffers (1, &buffer);
  glDeleteVertexArrays (1, &vao);
  g_object_unref (program);
}

static void
constant_environment (Fixture *fixture, gconstpointer data)
{
  const int sizes[] = { 16, 512, 16 };
  const float color[] = { 4, 2, 0.5, 0.25 };
  g_autoptr(GError) error = NULL;
  GLuint framebuffer;

  if (!fixture->renderer)
    return;

  glGenFramebuffers (1, &framebuffer);
  for (guint pass = 0; pass < G_N_ELEMENTS (sizes); pass++)
    {
      int size = sizes[pass];
      g_autofree float *pixels = g_new (float, size * size * 4);
      for (int i = 0; i < size * size; i++)
        memcpy (pixels + 4 * i, color, sizeof color);
      g_autoptr(GBytes) bytes = g_bytes_new (pixels, size * size * sizeof color);
      GBytes *faces[6] = { bytes, bytes, bytes, bytes, bytes, bytes };
      g_autoptr(GthreeCubeTexture) source = gthree_cube_texture_new_from_bytes (
          faces, size, size * sizeof color, GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT);
      g_autoptr(GthreeTexture) filtered =
          gthree_renderer_generate_pmrem (fixture->renderer, GTHREE_TEXTURE (source), &error);
      g_assert_no_error (error);
      g_assert_nonnull (filtered);
      g_assert_cmpint (gthree_texture_get_width (filtered), ==, MAX (256, size));
      gthree_texture_load (filtered, fixture->renderer, 0);
      glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
      for (int face = 0; face < 6; face++)
        for (int lod = 0; lod <= gthree_texture_get_max_mip_level (filtered); lod++)
          {
            float pixel[4];
            glFramebufferTexture2D (
                GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
                gthree_texture_get_gl_texture (filtered, fixture->renderer), lod);
            g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==,
                             GL_FRAMEBUFFER_COMPLETE);
            glReadPixels (0, 0, 1, 1, GL_RGBA, GL_FLOAT, pixel);
            for (int c = 0; c < 3; c++)
              g_assert_cmpfloat_with_epsilon (pixel[c], color[c], 0.005);
            g_assert_cmpfloat (pixel[3], ==, 1);
          }
      glBindFramebuffer (GL_FRAMEBUFFER, 0);
    }
  glDeleteFramebuffers (1, &framebuffer);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
equirectangular_environment (Fixture *fixture, gconstpointer data)
{
  const float color[] = { 2, 1, 0.5, 1 };
  float pixels[8 * 4 * 4], pixel[4];
  g_autoptr(GError) error = NULL;
  g_autoptr(GthreeTexture) source = NULL;
  g_autoptr(GthreeTexture) filtered = NULL;
  g_autoptr(GthreeTexture) cached = NULL;
  GLuint framebuffer;
  GLint bound;

  if (!fixture->renderer)
    return;

  for (int i = 0; i < 8 * 4; i++)
    memcpy (pixels + 4 * i, color, sizeof color);
  g_autoptr(GBytes) bytes = g_bytes_new (pixels, sizeof pixels);
  source = gthree_texture_new_from_bytes (bytes, 8, 4, 8 * sizeof color,
                                         GTHREE_MEMORY_FORMAT_R32G32B32A32_FLOAT, 0);
  gthree_texture_set_min_filter (source, GTHREE_FILTER_NEAREST);
  gthree_texture_set_mag_filter (source, GTHREE_FILTER_NEAREST);
  gthree_texture_set_generate_mipmaps (source, FALSE);
  g_assert_null (gthree_renderer_generate_pmrem (fixture->renderer, source, &error));
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT);
  g_clear_error (&error);
  gthree_texture_set_mapping (source, GTHREE_MAPPING_EQUIRECTANGULAR_REFLECTION);

  glGenFramebuffers (1, &framebuffer);
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  filtered = gthree_renderer_generate_pmrem (fixture->renderer, source, &error);
  g_assert_no_error (error);
  g_assert_nonnull (filtered);
  cached = gthree_renderer_generate_pmrem (fixture->renderer, source, &error);
  g_assert_no_error (error);
  g_assert_true (cached == filtered);
  g_clear_object (&cached);
  gthree_texture_set_needs_update (source);
  cached = gthree_renderer_generate_pmrem (fixture->renderer, source, &error);
  g_assert_no_error (error);
  g_assert_nonnull (cached);
  g_assert_true (cached != filtered);
  g_clear_object (&source);

  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &bound);
  g_assert_cmpuint (bound, ==, framebuffer);
  g_assert_true (gthree_renderer_get_autoclear (fixture->renderer));
  glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X,
                          gthree_texture_get_gl_texture (filtered, fixture->renderer), 2);
  g_assert_cmphex (glCheckFramebufferStatus (GL_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
  glReadPixels (0, 0, 1, 1, GL_RGBA, GL_FLOAT, pixel);
  for (int c = 0; c < 4; c++)
    g_assert_cmpfloat_with_epsilon (pixel[c], color[c], 0.005);
  glBindFramebuffer (GL_FRAMEBUFFER, 0);
  gthree_renderer_update_window_framebuffer (fixture->renderer);
  glDeleteFramebuffers (1, &framebuffer);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

static void
scene_environment (Fixture *fixture, gconstpointer data)
{
  if (!fixture->renderer)
    return;

  GthreeRenderer *renderer = fixture->renderer;
  g_autoptr(GthreeScene) scene = gthree_scene_new ();
  g_autoptr(GthreeGeometry) geometry = gthree_geometry_new_box (1, 1, 1, 1, 1, 1);
  g_autoptr(GthreeShader) shader = gthree_shader_new (
      NULL, NULL, NULL,
      "#ifndef WORKING\ninvalid_fragment\n#endif\n"
      "void main() { gl_FragColor = vec4(0.25, 4.0, 0.125, 1.0); }");
  g_autoptr(GthreeShaderMaterial) material = gthree_shader_material_new (shader);
  g_autoptr(GthreeMesh) mesh = gthree_mesh_new (geometry, GTHREE_MATERIAL (material));
  g_autoptr(GthreeRenderTarget) saved = gthree_render_target_new_cube (16);
  g_autoptr(GError) error = NULL;
  graphene_vec3_t position, background;
  GLint saved_framebuffer, bound;
  GLuint framebuffer;

  gthree_object_set_position_xyz (GTHREE_OBJECT (mesh), 8, 0, -3);
  gthree_object_add_child (GTHREE_OBJECT (scene), GTHREE_OBJECT (mesh));
  graphene_vec3_init (&position, 8, 0, 0);
  graphene_vec3_init (&background, 4, 2, 1);
  gthree_renderer_set_clear_color (renderer, &background);
  gthree_renderer_set_tone_mapping (renderer, GTHREE_TONE_MAPPING_ACES_FILMIC);
  gthree_renderer_set_autoclear (renderer, FALSE);
  gthree_renderer_set_autoclear_color (renderer, FALSE);
  gthree_renderer_set_autoclear_depth (renderer, FALSE);
  gthree_renderer_set_autoclear_stencil (renderer, FALSE);

  GthreeTexture *saved_texture = gthree_render_target_get_texture (saved);
  gthree_texture_set_generate_mipmaps (saved_texture, TRUE);
  gthree_texture_set_min_filter (saved_texture, GTHREE_FILTER_LINEAR_MIPMAP_LINEAR);
  gthree_render_target_set_viewport (saved, 0, 0, 8, 8);
  g_assert_true (gthree_renderer_set_render_target (renderer, saved, 4, 1, &error));
  g_assert_no_error (error);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &saved_framebuffer);

  g_assert_null (gthree_renderer_generate_pmrem_from_scene (renderer, scene, &position, 0.1, 10, 0,
                                                            &error));
  g_assert_error (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_SHADER);
  g_clear_error (&error);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &bound);
  g_assert_cmpint (bound, ==, saved_framebuffer);
  g_assert_false (gthree_renderer_get_autoclear (renderer));

  gthree_shader_set_define (shader, "WORKING", NULL);
  g_autoptr(GthreeTexture) filtered =
      gthree_renderer_generate_pmrem_from_scene (renderer, scene, &position, 0.1, 10, 0, &error);
  g_assert_no_error (error);
  g_assert_nonnull (filtered);
  g_assert_true (gthree_texture_get_is_pmrem (filtered));
  g_assert_cmpint (gthree_texture_get_width (filtered), ==, 256);
  g_assert_true (gthree_renderer_get_render_target (renderer) == saved);
  g_assert_cmpint (gthree_renderer_get_active_cube_face (renderer), ==, 4);
  g_assert_cmpint (gthree_renderer_get_active_mipmap_level (renderer), ==, 1);
  glGetIntegerv (GL_FRAMEBUFFER_BINDING, &bound);
  g_assert_cmpint (bound, ==, saved_framebuffer);
  g_assert_false (gthree_renderer_get_autoclear (renderer));
  g_assert_false (gthree_renderer_get_autoclear_color (renderer));
  g_assert_false (gthree_renderer_get_autoclear_depth (renderer));
  g_assert_false (gthree_renderer_get_autoclear_stencil (renderer));

  glGenFramebuffers (1, &framebuffer);
  glBindFramebuffer (GL_READ_FRAMEBUFFER, framebuffer);
  for (int face = 0; face < 6; face++)
    {
      const float object_color[] = { 0.25, 4, 0.125 };
      const float background_color[] = { 4, 2, 1 };
      const float *expected = face == 5 ? object_color : background_color;
      float pixel[4];
      glFramebufferTexture2D (GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_TEXTURE_CUBE_MAP_POSITIVE_X + face,
                              gthree_texture_get_gl_texture (filtered, renderer), 0);
      g_assert_cmphex (glCheckFramebufferStatus (GL_READ_FRAMEBUFFER), ==, GL_FRAMEBUFFER_COMPLETE);
      glReadPixels (128, 128, 1, 1, GL_RGBA, GL_FLOAT, pixel);
      for (int c = 0; c < 3; c++)
        g_assert_cmpfloat_with_epsilon (pixel[c], expected[c], 0.005);
    }
  glBindFramebuffer (GL_READ_FRAMEBUFFER, saved_framebuffer);
  glDeleteFramebuffers (1, &framebuffer);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/pmrem/face-boundaries/64", Fixture, GINT_TO_POINTER (64), setup, face_boundaries,
              teardown);
  g_test_add ("/pmrem/face-boundaries/512", Fixture, GINT_TO_POINTER (512), setup, face_boundaries,
              teardown);
  g_test_add ("/pmrem/constant-environment", Fixture, NULL, setup, constant_environment, teardown);
  g_test_add ("/pmrem/equirectangular-environment", Fixture, NULL, setup,
              equirectangular_environment, teardown);
  g_test_add ("/pmrem/scene-environment", Fixture, NULL, setup, scene_environment, teardown);
  return g_test_run ();
}
