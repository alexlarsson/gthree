#ifndef __GTHREE_PASS_H__
#define __GTHREE_PASS_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gio/gio.h>
#include <gthree/gthreeenums.h>
#include <gthree/gthreemesh.h>
#include <gthree/gthreeobject.h>
#include <gthree/gthreerendertarget.h>
#include <gthree/gthreeshader.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_PASS (gthree_pass_get_type ())
#define GTHREE_PASS(inst) (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_PASS, GthreePass))
#define GTHREE_PASS_CLASS(klass)                                                                   \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreePassClass))
#define GTHREE_IS_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_PASS))
#define GTHREE_PASS_GET_CLASS(inst)                                                                \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_PASS, GthreePassClass))

typedef struct {
  GObject parent;

  // if set to true, the pass is processed by the composer
  gboolean enabled;

  // if set to true, the pass indicates to swap read and write buffer after rendering
  // default TRUE
  gboolean need_swap;

  // if set to true, the pass needs a texture to source from, i.e. it can't draw directly on the screen on
  // top the previous stage
  // default TRUE
  gboolean need_source_texture;

  // if the pass natively copies the source (FALSE for e.g. a draw geometry op)
  // default TRUE
  gboolean does_copy;

  // if set to false the composer will do a final copy to the screen
  // default TRUE
  gboolean can_render_to_screen;

  // if set to true, the pass clears its buffer before rendering
  // default FALSE
  gboolean clear;
} GthreePass;

typedef struct {
  GObjectClass parent_class;

  void (*set_size) (GthreePass *pass, int width, int height);
  void (*render) (GthreePass *pass,
                  GthreeRenderer *renderer,
                  GthreeRenderTarget *write_buffer,
                  GthreeRenderTarget *read_buffer,
                  float delta_time,
                  gboolean render_to_screen,
                  gboolean mask_active);

  gpointer padding[8];
} GthreePassClass;

GTHREE_API
GType gthree_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
void gthree_pass_set_enabled (GthreePass *pass, gboolean enabled);
GTHREE_API
void gthree_pass_set_clear (GthreePass *pass, gboolean clear);
GTHREE_API
void gthree_pass_resize (GthreePass *pass, int width, int height);
GTHREE_API
void gthree_pass_render (GthreePass *pass,
                         GthreeRenderer *renderer,
                         GthreeRenderTarget *write_buffer,
                         GthreeRenderTarget *read_buffer,
                         float delta_time,
                         gboolean render_to_screen,
                         gboolean mask_active);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreePass, g_object_unref)

typedef struct _GthreeFullscreenQuadPass GthreeFullscreenQuadPass;

#define GTHREE_TYPE_FULLSCREEN_QUAD_PASS (gthree_fullscreen_quad_pass_get_type ())
#define GTHREE_FULLSCREEN_QUAD_PASS(inst)                                                          \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_FULLSCREEN_QUAD_PASS, GthreeFullscreenQuadPass))
#define GTHREE_FULLSCREEN_QUAD_PASS_CLASS(klass)                                                   \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreeFullscreenQuadPassClass))
#define GTHREE_IS_FULLSCREEN_QUAD_PASS(inst)                                                       \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_FULLSCREEN_QUAD_PASS))
#define GTHREE_FULLSCREEN_QUAD_PASS_GET_CLASS(inst)                                                \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_FULLSCREEN_QUAD_PASS,                            \
                              GthreeFullscreenQuadPassClass))

GTHREE_API
GType gthree_fullscreen_quad_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreePass *gthree_fullscreen_quad_pass_new (GthreeMaterial *material);
GTHREE_API
void gthree_fullscreen_quad_pass_set_material (GthreeFullscreenQuadPass *pass,
                                               GthreeMaterial *material);

#define GTHREE_TYPE_EFFECT_COMPOSER (gthree_effect_composer_get_type ())
#define GTHREE_EFFECT_COMPOSER(inst)                                                               \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_EFFECT_COMPOSER, GthreeEffectComposer))
#define GTHREE_EFFECT_COMPOSER_CLASS(klass)                                                        \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_EFFECT_COMPOSER, GthreeEffectComposerClass))
#define GTHREE_IS_EFFECT_COMPOSER(inst)                                                            \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_EFFECT_COMPOSER))
#define GTHREE_EFFECT_COMPOSER_GET_CLASS(inst)                                                     \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_EFFECT_COMPOSER, GthreeEffectComposerClass))

typedef struct _GthreeShaderPass GthreeShaderPass;

#define GTHREE_TYPE_SHADER_PASS (gthree_shader_pass_get_type ())
#define GTHREE_SHADER_PASS(inst)                                                                   \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_SHADER_PASS, GthreeShaderPass))
#define GTHREE_SHADER_PASS_CLASS(klass)                                                            \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreeShaderPassClass))
#define GTHREE_IS_SHADER_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_SHADER_PASS))
#define GTHREE_SHADER_PASS_GET_CLASS(inst)                                                         \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_SHADER_PASS, GthreeShaderPassClass))

GTHREE_API
GType gthree_shader_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreePass *gthree_shader_pass_new (GthreeShader *shader, const char *texture_id);

GTHREE_API
GthreePass *gthree_fxaa_pass_new (void);

typedef struct _GthreeBokehPass GthreeBokehPass;
#define GTHREE_TYPE_BOKEH_PASS (gthree_bokeh_pass_get_type ())
#define GTHREE_BOKEH_PASS(inst)                                                                    \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_BOKEH_PASS, GthreeBokehPass))
#define GTHREE_IS_BOKEH_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_BOKEH_PASS))
GTHREE_API
GType gthree_bokeh_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_bokeh_pass_new (GthreeScene *scene,
                                   GthreeCamera *camera,
                                   float focus,
                                   float aperture,
                                   float max_blur);
GTHREE_API
float gthree_bokeh_pass_get_focus (GthreeBokehPass *pass);
GTHREE_API
void gthree_bokeh_pass_set_focus (GthreeBokehPass *pass, float focus);
GTHREE_API
float gthree_bokeh_pass_get_aperture (GthreeBokehPass *pass);
GTHREE_API
void gthree_bokeh_pass_set_aperture (GthreeBokehPass *pass, float aperture);
GTHREE_API
float gthree_bokeh_pass_get_max_blur (GthreeBokehPass *pass);
GTHREE_API
void gthree_bokeh_pass_set_max_blur (GthreeBokehPass *pass, float max_blur);

typedef struct _GthreeSsrPass GthreeSsrPass;
#define GTHREE_TYPE_SSR_PASS (gthree_ssr_pass_get_type ())
#define GTHREE_SSR_PASS(inst)                                                                      \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_SSR_PASS, GthreeSsrPass))
#define GTHREE_IS_SSR_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_SSR_PASS))
GTHREE_API
GType gthree_ssr_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_ssr_pass_new (GthreeScene *scene, GthreeCamera *camera);
GTHREE_API
float gthree_ssr_pass_get_opacity (GthreeSsrPass *pass);
GTHREE_API
void gthree_ssr_pass_set_opacity (GthreeSsrPass *pass, float opacity);
GTHREE_API
float gthree_ssr_pass_get_max_distance (GthreeSsrPass *pass);
GTHREE_API
void gthree_ssr_pass_set_max_distance (GthreeSsrPass *pass, float distance);
GTHREE_API
float gthree_ssr_pass_get_thickness (GthreeSsrPass *pass);
GTHREE_API
void gthree_ssr_pass_set_thickness (GthreeSsrPass *pass, float thickness);
GTHREE_API
void gthree_ssr_pass_add_reflector (GthreeSsrPass *pass, GthreeMesh *mesh);
GTHREE_API
void gthree_ssr_pass_remove_reflector (GthreeSsrPass *pass, GthreeMesh *mesh);
GTHREE_API
void gthree_ssr_pass_clear_reflectors (GthreeSsrPass *pass);

typedef struct _GthreeLutPass GthreeLutPass;
#define GTHREE_TYPE_LUT_PASS (gthree_lut_pass_get_type ())
#define GTHREE_LUT_PASS(inst)                                                                      \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LUT_PASS, GthreeLutPass))
#define GTHREE_IS_LUT_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LUT_PASS))
GTHREE_API
GType gthree_lut_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_lut_pass_new (GthreeTexture *atlas, int size, float intensity);
GTHREE_API
GthreePass *gthree_lut_pass_new_from_cube (GBytes *data, float intensity, GError **error);
GTHREE_API
float gthree_lut_pass_get_intensity (GthreeLutPass *pass);
GTHREE_API
void gthree_lut_pass_set_intensity (GthreeLutPass *pass, float intensity);

typedef struct _GthreeRenderPass GthreeRenderPass;

#define GTHREE_TYPE_RENDER_PASS (gthree_render_pass_get_type ())
#define GTHREE_RENDER_PASS(inst)                                                                   \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RENDER_PASS, GthreeRenderPass))
#define GTHREE_RENDER_PASS_CLASS(klass)                                                            \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreeRenderPassClass))
#define GTHREE_IS_RENDER_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RENDER_PASS))
#define GTHREE_RENDER_PASS_GET_CLASS(inst)                                                         \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_RENDER_PASS, GthreeRenderPassClass))

GTHREE_API
GType gthree_render_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreePass *gthree_render_pass_new (GthreeScene *scene,
                                    GthreeCamera *camera,
                                    GthreeMaterial *override_material);

GTHREE_API
void gthree_render_pass_set_clipping_planes (GthreeRenderPass *render_pass,
                                             GArray *clipping_planes);
GTHREE_API
void gthree_render_pass_set_clear_depth (GthreeRenderPass *render_pass, gboolean clear_depth);

typedef struct _GthreeClearPass GthreeClearPass;

#define GTHREE_TYPE_CLEAR_PASS (gthree_clear_pass_get_type ())
#define GTHREE_CLEAR_PASS(inst)                                                                    \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_CLEAR_PASS, GthreeClearPass))
#define GTHREE_CLEAR_PASS_CLASS(klass)                                                             \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreeClearPassClass))
#define GTHREE_IS_CLEAR_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_CLEAR_PASS))
#define GTHREE_CLEAR_PASS_GET_CLASS(inst)                                                          \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_CLEAR_PASS, GthreeClearPassClass))

GTHREE_API
GType gthree_clear_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreePass *gthree_clear_pass_new (const graphene_vec3_t *color);
GTHREE_API
void gthree_clear_pass_set_clear_depth (GthreeClearPass *clear_pass, gboolean clear_depth);

typedef struct _GthreeBloomPass GthreeBloomPass;

#define GTHREE_TYPE_BLOOM_PASS (gthree_bloom_pass_get_type ())
#define GTHREE_BLOOM_PASS(inst)                                                                    \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_BLOOM_PASS, GthreeBloomPass))
#define GTHREE_BLOOM_PASS_CLASS(klass)                                                             \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PASS, GthreeBloomPassClass))
#define GTHREE_IS_BLOOM_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_BLOOM_PASS))
#define GTHREE_BLOOM_PASS_GET_CLASS(inst)                                                          \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_BLOOM_PASS, GthreeBloomPassClass))

GTHREE_API
GType gthree_bloom_pass_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreePass *gthree_bloom_pass_new (float strength, float sigma, int resolution);

typedef struct _GthreeOutputPass GthreeOutputPass;

#define GTHREE_TYPE_OUTPUT_PASS (gthree_output_pass_get_type ())
#define GTHREE_OUTPUT_PASS(inst)                                                                   \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_OUTPUT_PASS, GthreeOutputPass))
#define GTHREE_IS_OUTPUT_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_OUTPUT_PASS))

GTHREE_API
GType gthree_output_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_output_pass_new (void);

typedef struct _GthreeUnrealBloomPass GthreeUnrealBloomPass;
#define GTHREE_TYPE_UNREAL_BLOOM_PASS (gthree_unreal_bloom_pass_get_type ())
#define GTHREE_UNREAL_BLOOM_PASS(inst)                                                             \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_UNREAL_BLOOM_PASS, GthreeUnrealBloomPass))
#define GTHREE_IS_UNREAL_BLOOM_PASS(inst)                                                          \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_UNREAL_BLOOM_PASS))
GTHREE_API
GType gthree_unreal_bloom_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_unreal_bloom_pass_new (float strength, float radius, float threshold);
GTHREE_API
float gthree_unreal_bloom_pass_get_strength (GthreeUnrealBloomPass *pass);
GTHREE_API
void gthree_unreal_bloom_pass_set_strength (GthreeUnrealBloomPass *pass, float strength);
GTHREE_API
float gthree_unreal_bloom_pass_get_radius (GthreeUnrealBloomPass *pass);
GTHREE_API
void gthree_unreal_bloom_pass_set_radius (GthreeUnrealBloomPass *pass, float radius);
GTHREE_API
float gthree_unreal_bloom_pass_get_threshold (GthreeUnrealBloomPass *pass);
GTHREE_API
void gthree_unreal_bloom_pass_set_threshold (GthreeUnrealBloomPass *pass, float threshold);

typedef struct _GthreeGtaoPass GthreeGtaoPass;
#define GTHREE_TYPE_GTAO_PASS (gthree_gtao_pass_get_type ())
#define GTHREE_GTAO_PASS(inst)                                                                     \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_GTAO_PASS, GthreeGtaoPass))
#define GTHREE_IS_GTAO_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_GTAO_PASS))
GTHREE_API
GType gthree_gtao_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_gtao_pass_new (GthreeScene *scene, GthreeCamera *camera);
GTHREE_API
float gthree_gtao_pass_get_radius (GthreeGtaoPass *pass);
GTHREE_API
void gthree_gtao_pass_set_radius (GthreeGtaoPass *pass, float radius);
GTHREE_API
float gthree_gtao_pass_get_blend_intensity (GthreeGtaoPass *pass);
GTHREE_API
void gthree_gtao_pass_set_blend_intensity (GthreeGtaoPass *pass, float intensity);
GTHREE_API
float gthree_gtao_pass_get_thickness (GthreeGtaoPass *pass);
GTHREE_API
void gthree_gtao_pass_set_thickness (GthreeGtaoPass *pass, float thickness);
GTHREE_API
float gthree_gtao_pass_get_denoise_radius (GthreeGtaoPass *pass);
GTHREE_API
void gthree_gtao_pass_set_denoise_radius (GthreeGtaoPass *pass, float radius);
GTHREE_API
GthreeGtaoOutput gthree_gtao_pass_get_output (GthreeGtaoPass *pass);
GTHREE_API
void gthree_gtao_pass_set_output (GthreeGtaoPass *pass, GthreeGtaoOutput output);

typedef struct _GthreeOutlinePass GthreeOutlinePass;
#define GTHREE_TYPE_OUTLINE_PASS (gthree_outline_pass_get_type ())
#define GTHREE_OUTLINE_PASS(inst)                                                                  \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_OUTLINE_PASS, GthreeOutlinePass))
#define GTHREE_IS_OUTLINE_PASS(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_OUTLINE_PASS))
GTHREE_API
GType gthree_outline_pass_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreePass *gthree_outline_pass_new (GthreeScene *scene, GthreeCamera *camera);
GTHREE_API
void gthree_outline_pass_add_selected_object (GthreeOutlinePass *pass, GthreeObject *object);
GTHREE_API
void gthree_outline_pass_remove_selected_object (GthreeOutlinePass *pass, GthreeObject *object);
GTHREE_API
void gthree_outline_pass_clear_selection (GthreeOutlinePass *pass);
GTHREE_API
const graphene_vec3_t *gthree_outline_pass_get_visible_edge_color (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_visible_edge_color (GthreeOutlinePass *pass,
                                                 const graphene_vec3_t *color);
GTHREE_API
const graphene_vec3_t *gthree_outline_pass_get_hidden_edge_color (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_hidden_edge_color (GthreeOutlinePass *pass,
                                                const graphene_vec3_t *color);
GTHREE_API
float gthree_outline_pass_get_edge_strength (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_edge_strength (GthreeOutlinePass *pass, float strength);
GTHREE_API
float gthree_outline_pass_get_edge_thickness (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_edge_thickness (GthreeOutlinePass *pass, float thickness);
GTHREE_API
float gthree_outline_pass_get_edge_glow (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_edge_glow (GthreeOutlinePass *pass, float glow);
GTHREE_API
float gthree_outline_pass_get_pulse_period (GthreeOutlinePass *pass);
GTHREE_API
void gthree_outline_pass_set_pulse_period (GthreeOutlinePass *pass, float seconds);

G_END_DECLS

#endif /* __GTHREE_PASS_H__ */
