#ifndef RESOURCE_GROUP_TEST_UTILS_H
#define RESOURCE_GROUP_TEST_UTILS_H

#include <epoxy/gl.h>
#include <gthree/gthree.h>
#include "gthree/gthreeprivate.h"

typedef struct {
  GLuint program;
  GLuint stages[2];
} ProgramInfo;

static ProgramInfo
program_info (GthreeProgram *program)
{
  ProgramInfo info = { 0 };
  GLint previous, linked, handle;
  GLuint stages[2];
  GLsizei count;

  glGetIntegerv (GL_CURRENT_PROGRAM, &previous);
  gthree_program_use (program);
  glGetIntegerv (GL_CURRENT_PROGRAM, &handle);
  info.program = handle;
  glGetProgramiv (info.program, GL_LINK_STATUS, &linked);
  g_assert_true (linked);
  glGetAttachedShaders (info.program, 2, &count, stages);
  g_assert_cmpint (count, ==, 2);
  for (int i = 0; i < 2; i++)
    {
      GLint type;
      glGetShaderiv (stages[i], GL_SHADER_TYPE, &type);
      info.stages[type == GL_VERTEX_SHADER ? 0 : 1] = stages[i];
    }
  glUseProgram (previous);
  return info;
}

static GthreeProgram *
make_program (GthreeRenderer *renderer, GthreeShader *shader)
{
  GthreeProgramParameters parameters = { 0 };
  parameters.precision = GTHREE_PRECISION_HIGH;
  return gthree_program_new (shader, &parameters, renderer, NULL);
}

static GthreeShader *
make_shader (void)
{
  return gthree_shader_new (NULL, NULL, NULL,
                            "uniform float value; void main() { gl_FragColor = vec4(value); }");
}

#endif
