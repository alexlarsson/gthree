#include "resource-test-utils.h"
#include "gthree/gthreepmremgeneratorprivate.h"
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
            float directions[6][3] = {
              { 1, -v, -u }, { -1, -v, u }, { u, 1, v },
              { u, -1, -v }, { u, -v, 1 }, { -u, -v, -1 }
            };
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
  g_autoptr(GthreePMREMGenerator) generator = NULL;
  g_autoptr(GthreeTexture) filtered = NULL;
  g_autoptr(GthreeShader) shader = NULL;
  GthreeProgram *program;
  g_autoptr(GthreeRenderTarget) target = NULL;
  GthreeProgramParameters parameters = {0};
  int size = GPOINTER_TO_INT (data);
  int max_mip = log2 (size);
  GLint handle, position, direction_location, mip_location;
  GLuint vao, buffer;
  const float triangle[] = { -1, -1, 0, 3, -1, 0, -1, 3, 0 };

  if (!fixture->renderer)
    return;

  source = direction_cube (size);
  generator = gthree_pmrem_generator_new (fixture->renderer);
  filtered = gthree_pmrem_generator_from_cubemap (generator, GTHREE_TEXTURE (source), size);
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  shader = gthree_shader_new (NULL, NULL,
                              "void main() { gl_Position = vec4(position, 1.0); }",
                              "uniform sampler2D envMap;\nuniform vec3 direction;\nuniform float mip;\n"
                              "#include <cube_uv_reflection_fragment>\n"
                              "void main() { gl_FragColor = vec4(bilinearCubeUV(envMap, direction, mip), 1.0); }");
  parameters.precision = GTHREE_PRECISION_HIGH;
  parameters.env_map = TRUE;
  parameters.env_map_mode = GTHREE_MAPPING_CUBE_UV_REFLECTION;
  parameters.cubeuv_max_mip = max_mip;
  parameters.cubeuv_texel_width = 1.f / gthree_texture_get_width (filtered);
  parameters.cubeuv_texel_height = 1.f / gthree_texture_get_height (filtered);
  program = gthree_program_new (shader, &parameters, fixture->renderer);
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
  gthree_renderer_set_render_target (fixture->renderer, target, 0, 0);
  gthree_texture_load (filtered, fixture->renderer, 0);
  glGenVertexArrays (1, &vao);
  glBindVertexArray (vao);
  glGenBuffers (1, &buffer);
  glBindBuffer (GL_ARRAY_BUFFER, buffer);
  glBufferData (GL_ARRAY_BUFFER, sizeof triangle, triangle, GL_STATIC_DRAW);
  glEnableVertexAttribArray (position);
  glVertexAttribPointer (position, 3, GL_FLOAT, FALSE, 0, NULL);
  glDisable (GL_DEPTH_TEST);

  for (int mip = max_mip; mip >= -2; mip--)
    {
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
      g_test_message ("mip %d: maximum seam difference %g", mip, max_difference);
      g_test_message ("mip %d: response %g, maximum directional error %g", mip, response, max_deviation);
      g_assert_cmpfloat (response, >, 0.05f);
      g_assert_cmpfloat (max_difference, <, 0.02f);
      g_assert_cmpfloat (max_deviation, <, 0.02f);
    }
  g_assert_cmphex (glGetError (), ==, GL_NO_ERROR);
  glDeleteBuffers (1, &buffer);
  glDeleteVertexArrays (1, &vao);
  g_object_unref (program);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add ("/pmrem/face-boundaries/64", Fixture, GINT_TO_POINTER (64), setup, face_boundaries, teardown);
  g_test_add ("/pmrem/face-boundaries/512", Fixture, GINT_TO_POINTER (512), setup, face_boundaries, teardown);
  return g_test_run ();
}
