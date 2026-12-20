#include <epoxy/gl.h>

#include "gthreegtkfpsprivate.h"

static const char vertex_shader[] = "out vec2 uv;\n"
                                    "void main() {\n"
                                    "  uv = vec2(gl_VertexID & 1, gl_VertexID >> 1);\n"
                                    "  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);\n"
                                    "}\n";

static const char fragment_shader[] =
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "uniform ivec4 digits;\n"
    "#define GLYPH(a,b,c,d,e) (a | b << 3 | c << 6 | d << 9 | e << 12)\n"
    "const int glyphs[15] = int[15](\n"
    "  GLYPH(7,5,5,5,7), GLYPH(2,6,2,2,7), GLYPH(7,1,7,4,7),\n"
    "  GLYPH(7,1,3,1,7), GLYPH(5,5,7,1,1), GLYPH(7,4,7,1,7),\n"
    "  GLYPH(7,4,7,5,7), GLYPH(7,1,1,1,1), GLYPH(7,5,7,5,7),\n"
    "  GLYPH(7,5,7,1,7), GLYPH(7,4,6,4,4), GLYPH(6,5,6,4,4),\n"
    "  GLYPH(7,4,7,1,7), GLYPH(0,0,7,0,0), 0);\n"
    "void main() {\n"
    "  ivec2 p = ivec2(vec2(uv.x, 1.0 - uv.y) * vec2(34.0, 9.0)) - ivec2(1, 2);\n"
    "  int glyph = p.x / 4;\n"
    "  int column = p.x % 4;\n"
    "  bool lit = false;\n"
    "  if (p.x >= 0 && glyph < 8 && column < 3 && p.y >= 0 && p.y < 5) {\n"
    "    int index = glyph < 4 ? digits[glyph] : glyph == 4 ? 14 : glyph + 5;\n"
    "    lit = ((glyphs[index] >> (p.y * 3 + 2 - column)) & 1) != 0;\n"
    "  }\n"
    "  color = vec4(vec3(lit ? 1.0 : 0.08), 1.0);\n"
    "}\n";

static GLuint
compile_shader (GLenum type, const char *source)
{
  const char *sources[] = {
    epoxy_is_desktop_gl () ? "#version 330 core\n"
                           : "#version 300 es\nprecision highp float;\nprecision highp int;\n",
    source,
  };
  GLuint shader = glCreateShader (type);

  glShaderSource (shader, G_N_ELEMENTS (sources), sources, NULL);
  glCompileShader (shader);
  return shader;
}

static void
init_meter (GthreeGtkFps *meter)
{
  GLuint vertex = compile_shader (GL_VERTEX_SHADER, vertex_shader);
  GLuint fragment = compile_shader (GL_FRAGMENT_SHADER, fragment_shader);
  GLuint program = glCreateProgram ();
  GLint linked;

  meter->initialized = TRUE;
  glAttachShader (program, vertex);
  glAttachShader (program, fragment);
  glLinkProgram (program);
  glDeleteShader (vertex);
  glDeleteShader (fragment);
  glGetProgramiv (program, GL_LINK_STATUS, &linked);
  if (!linked)
    {
      char log[1024] = { 0 };
      glGetProgramInfoLog (program, sizeof log, NULL, log);
      g_warning ("Could not link FPS meter shader: %s", log);
      glDeleteProgram (program);
      return;
    }

  meter->program = program;
  meter->digits_location = glGetUniformLocation (program, "digits");
  meter->drawn_fps = -2;
  glGenVertexArrays (1, &meter->vao);
}

void
gthree_gtk_fps_reset (GthreeGtkFps *meter)
{
  meter->sample_start = 0;
  meter->frames = 0;
  meter->fps = -1;
}

void
gthree_gtk_fps_clear (GthreeGtkFps *meter)
{
  if (meter->program)
    {
      glDeleteVertexArrays (1, &meter->vao);
      glDeleteProgram (meter->program);
    }
  *meter = (GthreeGtkFps){ 0 };
  gthree_gtk_fps_reset (meter);
}

static void
update_digits (GthreeGtkFps *meter)
{
  GLint digits[4] = { 14, 14, 14, 13 };

  if (meter->fps >= 0)
    {
      int fps = meter->fps;
      for (int i = 3; i >= 0; i--)
        {
          digits[i] = fps % 10;
          fps /= 10;
          if (fps == 0)
            break;
        }
    }
  glUniform4iv (meter->digits_location, 1, digits);
  meter->drawn_fps = meter->fps;
}

void
gthree_gtk_fps_draw (GthreeGtkFps *meter, int width, int height, int scale, gint64 now)
{
  const GLenum tests[] = {
    GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_SCISSOR_TEST, GL_STENCIL_TEST, GL_RASTERIZER_DISCARD,
  };
  int panel_width = 34 * 3 * scale;
  int panel_height = 9 * 3 * scale;
  int margin = 8 * scale;
  GLint program, vao, viewport[4];
  GLboolean color_mask[4];
  GLboolean enabled[G_N_ELEMENTS (tests)];
  gint64 elapsed = now - meter->sample_start;

  if (meter->sample_start == 0)
    meter->sample_start = now;
  else
    {
      meter->frames++;
      if (elapsed >= G_USEC_PER_SEC)
        {
          meter->fps = MIN (9999, (int) (meter->frames * (double) G_USEC_PER_SEC / elapsed + 0.5));
          meter->sample_start = now;
          meter->frames = 0;
        }
    }

  if (width < panel_width + margin || height < panel_height + margin)
    return;

  if (!meter->initialized)
    init_meter (meter);
  if (meter->program == 0)
    return;

  glGetIntegerv (GL_CURRENT_PROGRAM, &program);
  glGetIntegerv (GL_VERTEX_ARRAY_BINDING, &vao);
  glGetIntegerv (GL_VIEWPORT, viewport);
  glGetBooleanv (GL_COLOR_WRITEMASK, color_mask);
  for (guint i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      enabled[i] = glIsEnabled (tests[i]);
      if (enabled[i])
        glDisable (tests[i]);
    }

  glColorMask (GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glViewport (width - panel_width - margin, height - panel_height - margin, panel_width,
              panel_height);
  glUseProgram (meter->program);
  if (meter->fps != meter->drawn_fps)
    update_digits (meter);
  glBindVertexArray (meter->vao);
  glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);

  glBindVertexArray (vao);
  glUseProgram (program);
  glViewport (viewport[0], viewport[1], viewport[2], viewport[3]);
  glColorMask (color_mask[0], color_mask[1], color_mask[2], color_mask[3]);
  for (guint i = 0; i < G_N_ELEMENTS (tests); i++)
    if (enabled[i])
      glEnable (tests[i]);
}
