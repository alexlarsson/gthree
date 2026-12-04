#ifndef __GTHREE_GL_STATE_PRIVATE_H__
#define __GTHREE_GL_STATE_PRIVATE_H__

#include <glib-object.h>
#include <graphene.h>
#include "gthreetypes.h"
#include "gthreeenums.h"

typedef struct {
  gboolean flip_sided;
  gboolean double_sided;
  gboolean depth_test;
  gboolean color_write;
  GthreeCompareFunc depth_func;
  gboolean stencil_write;
  guint stencil_write_mask;
  GthreeCompareFunc stencil_func;
  int stencil_ref;
  guint stencil_func_mask;
  GthreeStencilOp stencil_fail, stencil_z_fail, stencil_z_pass;
  gboolean depth_write;
  float line_width;
  gboolean polygon_offset;
  float polygon_offset_factor;
  float polygon_offset_units;
  GthreeBlendMode blending;
  gboolean premultiplied_alpha;
  guint blend_equation;
  guint blend_src;
  guint blend_dst;
  graphene_vec4_t clear_color;
  GthreeColorSpace clear_color_space;
  GthreeProgram *program;
  GthreeMaterial *material;
  GthreeCamera *camera;
  graphene_rect_t viewport;
  graphene_rect_t scissor;
  gboolean scissor_test;
  guint framebuffer;
  guint vao;
} GthreeGLState;

void gthree_gl_state_init (GthreeGLState *state, int texture_units);
void gthree_gl_state_set_side (GthreeGLState *state, GthreeSide side);
void gthree_gl_state_set_scissor_rect (GthreeGLState *state, const graphene_rect_t *rect);
void gthree_gl_state_set_scissor_test (GthreeGLState *state, gboolean enabled);
void gthree_gl_state_set_color_write (GthreeGLState *state, gboolean enabled);
void gthree_gl_state_set_stencil_mask (GthreeGLState *state, guint mask);
void gthree_gl_state_set_fragment_tests (GthreeGLState *state, GthreeMaterial *material);
void gthree_gl_state_set_depth_test (GthreeGLState *state, gboolean enabled);
void gthree_gl_state_set_depth_write (GthreeGLState *state, gboolean enabled);
void gthree_gl_state_set_line_width (GthreeGLState *state, float width);
void gthree_gl_state_set_polygon_offset (GthreeGLState *state,
                                         gboolean enabled,
                                         float factor,
                                         float units);
void gthree_gl_state_set_clear_color (GthreeGLState *state,
                                      const graphene_vec3_t *color,
                                      float alpha,
                                      GthreeColorSpace color_space);
void gthree_gl_state_set_blending (GthreeGLState *state,
                                   GthreeBlendMode mode,
                                   guint equation,
                                   guint src,
                                   guint dst,
                                   gboolean premultiplied_alpha);
void gthree_gl_state_use_program (GthreeGLState *state, GthreeProgram *program);
void gthree_gl_state_bind_vertex_array (GthreeGLState *state, guint vao);
void gthree_gl_state_bind_framebuffer (GthreeGLState *state, guint framebuffer);
void
gthree_gl_state_set_viewport (GthreeGLState *state, const graphene_rect_t *rect, int pixel_ratio);
void gthree_color_to_colorspace (graphene_vec4_t *color, GthreeColorSpace color_space);

#endif
