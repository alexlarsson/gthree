#include <math.h>
#include <epoxy/gl.h>

#include "gthreeglstateprivate.h"
#include "gthreecolor.h"
#include "gthreematerial.h"
#include "gthreeprogramprivate.h"

void
gthree_gl_state_init (GthreeGLState *state, int texture_units)
{
  *state = (GthreeGLState){ 0 };
  state->blending = -1;
  state->blend_equation = -1;
  state->blend_src = -1;
  state->blend_dst = -1;
  state->depth_write = TRUE;
  state->depth_test = TRUE;
  state->scissor_test = FALSE;

  glClearColor (0, 0, 0, 1);
  graphene_vec4_init (&state->clear_color, 0, 0, 0, 1);
  if (epoxy_is_desktop_gl ())
    glClearDepth (1);
  else
    glClearDepthf (1);
  glClearStencil (0);

  glScissor (0, 0, 0, 0);
  glDisable (GL_SCISSOR_TEST);
  glDisable (GL_POLYGON_OFFSET_FILL);
  glPolygonOffset (0, 0);
  glLineWidth (1);
  state->line_width = 1;
  state->color_write = TRUE;
  state->depth_func = GTHREE_COMPARE_LEQUAL;
  state->stencil_write_mask = state->stencil_func_mask = G_MAXUINT;
  state->stencil_func = GTHREE_COMPARE_ALWAYS;
  state->stencil_fail = state->stencil_z_fail = state->stencil_z_pass = GTHREE_STENCIL_KEEP;
  glStencilMask (G_MAXUINT);
  glStencilFunc (GL_ALWAYS, 0, G_MAXUINT);
  glStencilOp (GL_KEEP, GL_KEEP, GL_KEEP);
  glDisable (GL_STENCIL_TEST);
  glDisable (GL_RASTERIZER_DISCARD);
  glDisable (GL_SAMPLE_ALPHA_TO_COVERAGE);
  glDisable (GL_SAMPLE_COVERAGE);
  glColorMask (GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  glDepthMask (GL_TRUE);
  glUseProgram (0);
  glBindVertexArray (0);
  for (int unit = 0; unit < texture_units; unit++)
    glBindSampler (unit, 0);
  glBindBuffer (GL_PIXEL_PACK_BUFFER, 0);
  glBindBuffer (GL_PIXEL_UNPACK_BUFFER, 0);
  glPixelStorei (GL_PACK_ALIGNMENT, 4);
  glPixelStorei (GL_PACK_ROW_LENGTH, 0);
  glPixelStorei (GL_PACK_SKIP_ROWS, 0);
  glPixelStorei (GL_PACK_SKIP_PIXELS, 0);
  glPixelStorei (GL_UNPACK_ALIGNMENT, 4);
  glPixelStorei (GL_UNPACK_ROW_LENGTH, 0);
  glPixelStorei (GL_UNPACK_SKIP_ROWS, 0);
  glPixelStorei (GL_UNPACK_SKIP_PIXELS, 0);
  glPixelStorei (GL_UNPACK_IMAGE_HEIGHT, 0);
  glPixelStorei (GL_UNPACK_SKIP_IMAGES, 0);

  if (epoxy_is_desktop_gl ())
    {
      glEnable (GL_MULTISAMPLE);
      glPolygonMode (GL_FRONT_AND_BACK, GL_FILL);
      glPixelStorei (GL_PACK_SWAP_BYTES, GL_FALSE);
      glPixelStorei (GL_UNPACK_SWAP_BYTES, GL_FALSE);
      glEnable (GL_PROGRAM_POINT_SIZE);
      glEnable (GL_TEXTURE_CUBE_MAP_SEAMLESS);
      glDisable (GL_FRAMEBUFFER_SRGB);
      glDisable (GL_COLOR_LOGIC_OP);
      glDisable (GL_DEPTH_CLAMP);
      glDisable (GL_PRIMITIVE_RESTART);
      glDepthRange (0, 1);
    }
  else
    glDepthRangef (0, 1);

  glEnable (GL_DEPTH_TEST);
  glDepthFunc (GL_LEQUAL);

  glFrontFace (GL_CCW);
  glCullFace (GL_BACK);
  glEnable (GL_CULL_FACE);

  glEnable (GL_BLEND);
  glBlendColor (0, 0, 0, 0);
  glBlendEquation (GL_FUNC_ADD);
  glBlendFunc (GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void
gthree_gl_state_set_side (GthreeGLState *state, GthreeSide side, gboolean mirrored)
{
  gboolean double_sided = side == GTHREE_SIDE_DOUBLE;
  gboolean flip_sided = (side == GTHREE_SIDE_BACK) != mirrored;

  if (state->double_sided != double_sided)
    {
      if (double_sided)
        glDisable (GL_CULL_FACE);
      else
        glEnable (GL_CULL_FACE);

      state->double_sided = double_sided;
    }

  if (state->flip_sided != flip_sided)
    {
      if (flip_sided)
        glFrontFace (GL_CW);
      else
        glFrontFace (GL_CCW);

      state->flip_sided = flip_sided;
    }
}

void
gthree_gl_state_set_scissor_rect (GthreeGLState *state, const graphene_rect_t *rect)
{

  if (!graphene_rect_equal (rect, &state->scissor))
    {
      glScissor (graphene_rect_get_x (rect), graphene_rect_get_y (rect),
                 graphene_rect_get_width (rect), graphene_rect_get_height (rect));
      state->scissor = *rect;
    }
}

void
gthree_gl_state_set_scissor_test (GthreeGLState *state, gboolean scissor_test)
{

  if (state->scissor_test != scissor_test)
    {
      if (scissor_test)
        glEnable (GL_SCISSOR_TEST);
      else
        glDisable (GL_SCISSOR_TEST);

      state->scissor_test = scissor_test;
    }
}

void
gthree_gl_state_set_color_write (GthreeGLState *state, gboolean enabled)
{
  if (state->color_write != enabled)
    {
      glColorMask (enabled, enabled, enabled, enabled);
      state->color_write = enabled;
    }
}

void
gthree_gl_state_set_stencil_mask (GthreeGLState *state, guint mask)
{
  if (state->stencil_write_mask != mask)
    {
      glStencilMask (mask);
      state->stencil_write_mask = mask;
    }
}

void
gthree_gl_state_set_fragment_tests (GthreeGLState *state, GthreeMaterial *material)
{
  GthreeCompareFunc depth_func = gthree_material_get_depth_func (material);
  if (state->depth_func != depth_func)
    {
      glDepthFunc (depth_func);
      state->depth_func = depth_func;
    }

  gthree_gl_state_set_color_write (state, gthree_material_get_color_write (material));
  gboolean enabled = gthree_material_get_stencil_write (material);
  if (state->stencil_write != enabled)
    {
      if (enabled)
        glEnable (GL_STENCIL_TEST);
      else
        glDisable (GL_STENCIL_TEST);
      state->stencil_write = enabled;
    }
  if (!enabled)
    return;

  gthree_gl_state_set_stencil_mask (state, gthree_material_get_stencil_write_mask (material));
  GthreeCompareFunc func = gthree_material_get_stencil_func (material);
  int ref = gthree_material_get_stencil_ref (material);
  guint mask = gthree_material_get_stencil_func_mask (material);
  if (func != state->stencil_func || ref != state->stencil_ref || mask != state->stencil_func_mask)
    {
      glStencilFunc (func, ref, mask);
      state->stencil_func = func;
      state->stencil_ref = ref;
      state->stencil_func_mask = mask;
    }
  GthreeStencilOp fail = gthree_material_get_stencil_fail (material);
  GthreeStencilOp z_fail = gthree_material_get_stencil_z_fail (material);
  GthreeStencilOp z_pass = gthree_material_get_stencil_z_pass (material);
  if (fail != state->stencil_fail || z_fail != state->stencil_z_fail ||
      z_pass != state->stencil_z_pass)
    {
      glStencilOp (fail, z_fail, z_pass);
      state->stencil_fail = fail;
      state->stencil_z_fail = z_fail;
      state->stencil_z_pass = z_pass;
    }
}

void
gthree_gl_state_set_depth_test (GthreeGLState *state, gboolean depth_test)
{

  if (state->depth_test != depth_test)
    {
      if (depth_test)
        glEnable (GL_DEPTH_TEST);
      else
        glDisable (GL_DEPTH_TEST);

      state->depth_test = depth_test;
    }
}

void
gthree_gl_state_set_depth_write (GthreeGLState *state, gboolean depth_write)
{

  if (state->depth_write != depth_write)
    {
      glDepthMask (depth_write);
      state->depth_write = depth_write;
    }
}

void
gthree_gl_state_set_line_width (GthreeGLState *state, float line_width)
{

  if (state->line_width != line_width)
    {
      if (epoxy_is_desktop_gl () || line_width == 1.0f)
        glLineWidth (line_width);
      state->line_width = line_width;
    }
}

void
gthree_gl_state_set_polygon_offset (GthreeGLState *state,
                                    gboolean polygon_offset,
                                    float factor,
                                    float units)
{

  if (state->polygon_offset != polygon_offset)
    {
      if (polygon_offset)
        glEnable (GL_POLYGON_OFFSET_FILL);
      else
        glDisable (GL_POLYGON_OFFSET_FILL);

      state->polygon_offset = polygon_offset;
    }

  if (polygon_offset &&
      (state->polygon_offset_factor != factor || state->polygon_offset_units != units))
    {
      glPolygonOffset (factor, units);
      state->polygon_offset_factor = factor;
      state->polygon_offset_units = units;
    }
}

void
gthree_color_to_colorspace (graphene_vec4_t *color, GthreeColorSpace color_space)
{
  if (color_space == GTHREE_COLOR_SPACE_SRGB)
    {
      graphene_vec3_t rgb;
      graphene_vec4_get_xyz (color, &rgb);
      gthree_color_linear_to_srgb (&rgb, &rgb);
      graphene_vec4_init_from_vec3 (color, &rgb, graphene_vec4_get_w (color));
    }
}

void
gthree_gl_state_set_clear_color (GthreeGLState *state,
                                 const graphene_vec3_t *color,
                                 float alpha,
                                 GthreeColorSpace color_space)
{
  graphene_vec4_t c4;

  graphene_vec4_init_from_vec3 (&c4, color, alpha);
  if (!graphene_vec4_equal (&c4, &state->clear_color) || color_space != state->clear_color_space)
    {
      graphene_vec4_t converted = c4;
      gthree_color_to_colorspace (&converted, color_space);
      glClearColor (graphene_vec4_get_x (&converted), graphene_vec4_get_y (&converted),
                    graphene_vec4_get_z (&converted), graphene_vec4_get_w (&converted));
      state->clear_color = c4;
      state->clear_color_space = color_space;
    }
}

void
gthree_gl_state_set_blending (GthreeGLState *state, GthreeMaterial *material)
{

  guint blend_equation, blend_src, blend_dst;
  GthreeBlendMode blending =
      gthree_material_get_blend_mode (material, &blend_equation, &blend_src, &blend_dst);
  gboolean premultiplied_alpha = gthree_material_get_premultiplied_alpha (material);
  if (blending == GTHREE_BLEND_NORMAL && !gthree_material_get_is_transparent (material))
    blending = GTHREE_BLEND_NO;
  if (blending != state->blending || premultiplied_alpha != state->premultiplied_alpha)
    {
      switch (blending)
        {
        default:
        case GTHREE_BLEND_NO:
          glDisable (GL_BLEND);
          break;

        case GTHREE_BLEND_NORMAL:
          glEnable (GL_BLEND);
          glBlendEquationSeparate (GL_FUNC_ADD, GL_FUNC_ADD);
          glBlendFuncSeparate (premultiplied_alpha ? GL_ONE : GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                               GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
          break;

        case GTHREE_BLEND_ADDITIVE:
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          glBlendFuncSeparate (premultiplied_alpha ? GL_ONE : GL_SRC_ALPHA, GL_ONE, GL_ONE, GL_ONE);
          break;

        case GTHREE_BLEND_SUBTRACTIVE:
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          if (premultiplied_alpha)
            glBlendFuncSeparate (GL_ZERO, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE);
          else
            glBlendFunc (GL_ZERO, GL_ONE_MINUS_SRC_COLOR);
          break;

        case GTHREE_BLEND_MULTIPLY:
          glEnable (GL_BLEND);
          glBlendEquation (GL_FUNC_ADD);
          if (premultiplied_alpha)
            glBlendFuncSeparate (GL_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
          else
            glBlendFunc (GL_ZERO, GL_SRC_COLOR);
          break;

        case GTHREE_BLEND_CUSTOM:
          glEnable (GL_BLEND);
          break;
        }
      state->blending = blending;
      state->premultiplied_alpha = premultiplied_alpha;
    }

  if (blending == GTHREE_BLEND_CUSTOM)
    {
      GthreeBlendEquation alpha_eq = gthree_material_get_blend_equation_alpha (material);
      GthreeBlendFactor alpha_src = gthree_material_get_blend_src_alpha (material);
      GthreeBlendFactor alpha_dst = gthree_material_get_blend_dst_alpha (material);
      guint eq = alpha_eq == GTHREE_BLEND_EQUATION_INHERIT ? blend_equation : (guint) alpha_eq;
      guint src = alpha_src == GTHREE_BLEND_FACTOR_INHERIT ? blend_src : (guint) alpha_src;
      guint dst = alpha_dst == GTHREE_BLEND_FACTOR_INHERIT ? blend_dst : (guint) alpha_dst;
      const graphene_vec3_t *color = gthree_material_get_blend_color (material);
      float alpha = gthree_material_get_blend_alpha (material);
      if (!graphene_vec3_equal (color, &state->blend_color) || alpha != state->blend_alpha)
        {
          glBlendColor (graphene_vec3_get_x (color), graphene_vec3_get_y (color),
                        graphene_vec3_get_z (color), alpha);
          state->blend_color = *color;
          state->blend_alpha = alpha;
        }
      if (blend_equation != state->blend_equation || eq != state->blend_equation_alpha)
        {
          glBlendEquationSeparate (blend_equation, eq);
          state->blend_equation_alpha = eq;
          state->blend_equation = blend_equation;
        }

      if (blend_src != state->blend_src || blend_dst != state->blend_dst ||
          src != state->blend_src_alpha || dst != state->blend_dst_alpha)
        {
          glBlendFuncSeparate (blend_src, blend_dst, src, dst);
          state->blend_src_alpha = src;
          state->blend_dst_alpha = dst;

          state->blend_src = blend_src;
          state->blend_dst = blend_dst;
        }
    }
  else
    {
      state->blend_equation = -1;
      state->blend_src = -1;
      state->blend_dst = -1;
    }
}

void
gthree_gl_state_use_program (GthreeGLState *state, GthreeProgram *program)
{
  if (program)
    gthree_program_use (program);
  else
    glUseProgram (0);
  state->program = program;
}

void
gthree_gl_state_bind_vertex_array (GthreeGLState *state, guint vao)
{
  if (state->vao != vao)
    {
      glBindVertexArray (vao);
      state->vao = vao;
    }
}

void
gthree_gl_state_bind_framebuffer (GthreeGLState *state, guint framebuffer)
{
  glBindFramebuffer (GL_FRAMEBUFFER, framebuffer);
  state->framebuffer = framebuffer;
}

void
gthree_gl_state_set_viewport (GthreeGLState *state, const graphene_rect_t *rect, int pixel_ratio)
{
  graphene_rect_init (&state->viewport, graphene_rect_get_x (rect) * pixel_ratio,
                      graphene_rect_get_y (rect) * pixel_ratio,
                      graphene_rect_get_width (rect) * pixel_ratio,
                      graphene_rect_get_height (rect) * pixel_ratio);
  glViewport (graphene_rect_get_x (&state->viewport), graphene_rect_get_y (&state->viewport),
              graphene_rect_get_width (&state->viewport),
              graphene_rect_get_height (&state->viewport));
}
