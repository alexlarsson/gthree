#ifndef __GTHREE_RENDERER_H__
#define __GTHREE_RENDERER_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreescene.h>
#include <gthree/gthreecamera.h>
#include <gthree/gthreematerial.h>
#include <gthree/gthreerendertarget.h>
#include <gthree/gthreepass.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RENDERER (gthree_renderer_get_type ())
#define GTHREE_RENDERER(inst)                                                                      \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RENDERER, GthreeRenderer))
#define GTHREE_IS_RENDERER(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RENDERER))

struct _GthreeRenderer {
  GObject parent;
};

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeRenderer, g_object_unref)

/**
 * GthreeRendererError:
 * @GTHREE_RENDERER_ERROR_CONTEXT: unsupported current context
 * @GTHREE_RENDERER_ERROR_SHADER: shader preprocessing or compilation failed
 * @GTHREE_RENDERER_ERROR_LINK: program linking failed
 * @GTHREE_RENDERER_ERROR_FRAMEBUFFER: invalid or incomplete target
 * @GTHREE_RENDERER_ERROR_READBACK: invalid or unsupported pixel download
 * @GTHREE_RENDERER_ERROR_INACTIVE: renderer has been unrealized
 * @GTHREE_RENDERER_ERROR_ALLOCATION: GL object or storage allocation failed
 *
 * Failures reported by checked renderer operations.
 */
typedef enum {
  GTHREE_RENDERER_ERROR_CONTEXT,
  GTHREE_RENDERER_ERROR_SHADER,
  GTHREE_RENDERER_ERROR_LINK,
  GTHREE_RENDERER_ERROR_FRAMEBUFFER,
  GTHREE_RENDERER_ERROR_READBACK,
  GTHREE_RENDERER_ERROR_INACTIVE,
  GTHREE_RENDERER_ERROR_ALLOCATION
} GthreeRendererError;

#define GTHREE_RENDERER_ERROR (gthree_renderer_error_quark ())

GTHREE_API
GQuark gthree_renderer_error_quark (void);

typedef struct {
  GObjectClass parent_class;

} GthreeRendererClass;

GTHREE_API
GthreeRenderer *gthree_renderer_new (GError **error);
GTHREE_API
GthreeRenderer *gthree_renderer_new_with_resource_group (GthreeResourceGroup *group,
                                                         GError **error);
GTHREE_API
GthreeResourceGroup *gthree_renderer_get_resource_group (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_reset_state (GthreeRenderer *renderer);
GTHREE_API
const graphene_rect_t *gthree_renderer_get_viewport (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_viewport (GthreeRenderer *renderer,
                                   float x,
                                   float y,
                                   float width,
                                   float height);
GTHREE_API
const graphene_rect_t *gthree_renderer_get_scissor (GthreeRenderer *renderer);
GTHREE_API
void
gthree_renderer_set_scissor (GthreeRenderer *renderer, float x, float y, float width, float height);
GTHREE_API
gboolean gthree_renderer_get_scissor_test (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_scissor_test (GthreeRenderer *renderer, gboolean enabled);
GTHREE_API
GType gthree_renderer_get_type (void) G_GNUC_CONST;

GTHREE_API
void gthree_renderer_set_size (GthreeRenderer *renderer, int width, int height);
GTHREE_API
int gthree_renderer_get_width (GthreeRenderer *renderer);
GTHREE_API
int gthree_renderer_get_height (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_pixel_ratio (GthreeRenderer *renderer, int pixel_ratio);
GTHREE_API
int gthree_renderer_get_pixel_ratio (GthreeRenderer *renderer);
GTHREE_API
int gthree_renderer_get_drawing_buffer_width (GthreeRenderer *renderer);
GTHREE_API
int gthree_renderer_get_drawing_buffer_height (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_autoclear (GthreeRenderer *renderer, gboolean auto_clear);
GTHREE_API
gboolean gthree_renderer_get_autoclear (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_autoclear_color (GthreeRenderer *renderer, gboolean clear_color);
GTHREE_API
gboolean gthree_renderer_get_autoclear_color (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_autoclear_depth (GthreeRenderer *renderer, gboolean clear_depth);
GTHREE_API
gboolean gthree_renderer_get_autoclear_depth (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_autoclear_stencil (GthreeRenderer *renderer, gboolean clear_stencil);
GTHREE_API
gboolean gthree_renderer_get_autoclear_stencil (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_clear_color (GthreeRenderer *renderer, const graphene_vec3_t *color);
GTHREE_API
const graphene_vec3_t *gthree_renderer_get_clear_color (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_clear_alpha (GthreeRenderer *renderer, float alpha);
GTHREE_API
float gthree_renderer_get_clear_alpha (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_tone_mapping (GthreeRenderer *renderer, GthreeToneMapping tone_mapping);
GTHREE_API
GthreeToneMapping gthree_renderer_get_tone_mapping (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_tone_mapping_exposure (GthreeRenderer *renderer, float exposure);
GTHREE_API
float gthree_renderer_get_tone_mapping_exposure (GthreeRenderer *renderer);
GTHREE_API
GthreeOutputBufferType gthree_renderer_get_output_buffer_type (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_output_buffer_type (GthreeRenderer *renderer, GthreeOutputBufferType type);
GTHREE_API
int gthree_renderer_get_output_buffer_samples (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_output_buffer_samples (GthreeRenderer *renderer, int samples);
GTHREE_API
GPtrArray *gthree_renderer_get_effects (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_effects (GthreeRenderer *renderer, GPtrArray *effects);
GTHREE_API
gboolean gthree_renderer_get_shadow_map_enabled (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_shadow_map_enabled (GthreeRenderer *renderer, gboolean enabled);
GTHREE_API
GthreeShadowMapType gthree_renderer_get_shadow_map_type (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_shadow_map_type (GthreeRenderer *renderer, GthreeShadowMapType type);
GTHREE_API
gboolean gthree_renderer_get_shadow_map_auto_update (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_shadow_map_auto_update (GthreeRenderer *renderer, gboolean auto_update);
GTHREE_API
gboolean gthree_renderer_get_shadow_map_needs_update (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_shadow_map_needs_update (GthreeRenderer *renderer, gboolean needs_update);
GTHREE_API
gboolean gthree_renderer_get_local_clipping_enabled (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_local_clipping_enabled (GthreeRenderer *renderer, gboolean enabled);
GTHREE_API
int gthree_renderer_get_n_clipping_planes (GthreeRenderer *renderer);
GTHREE_API
const graphene_plane_t *gthree_renderer_get_clipping_plane (GthreeRenderer *renderer, int index);
GTHREE_API
GArray *gthree_renderer_get_clipping_planes (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_set_clipping_planes (GthreeRenderer *renderer, GArray *clipping_planes);
GTHREE_API
int gthree_renderer_set_clipping_plane (GthreeRenderer *renderer,
                                        int index,
                                        const graphene_plane_t *plane);
GTHREE_API
void gthree_renderer_remove_clipping_plane (GthreeRenderer *renderer, int index);
GTHREE_API
void gthree_renderer_remove_all_clipping_planes (GthreeRenderer *renderer);
GTHREE_API
gboolean gthree_renderer_set_render_target (GthreeRenderer *renderer,
                                            GthreeRenderTarget *render_target,
                                            int active_cube_target,
                                            int active_mipmap_level,
                                            GError **error);
GTHREE_API
GthreeRenderTarget *gthree_renderer_get_render_target (GthreeRenderer *renderer);
GTHREE_API
int gthree_renderer_get_active_cube_face (GthreeRenderer *renderer);
GTHREE_API
int gthree_renderer_get_active_mipmap_level (GthreeRenderer *renderer);
GTHREE_API
void
gthree_renderer_clear (GthreeRenderer *renderer, gboolean color, gboolean depth, gboolean stencil);
GTHREE_API
void gthree_renderer_clear_depth (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_clear_color (GthreeRenderer *renderer);
GTHREE_API
void gthree_renderer_clear_color_attachment (GthreeRenderer *renderer,
                                             guint attachment,
                                             const graphene_vec4_t *color);
GTHREE_API
gboolean gthree_renderer_render (GthreeRenderer *renderer,
                                 GthreeScene *scene,
                                 GthreeCamera *camera,
                                 GError **error);
GTHREE_API
gboolean gthree_renderer_compile (GthreeRenderer *renderer,
                                  GthreeScene *scene,
                                  GthreeCamera *camera,
                                  GError **error);
GTHREE_API
GthreeTexture *gthree_renderer_generate_pmrem (GthreeRenderer *renderer,
                                               GthreeTexture *texture,
                                               GError **error);
GTHREE_API
GthreeTexture *gthree_renderer_generate_pmrem_from_scene (GthreeRenderer *renderer,
                                                         GthreeScene *scene,
                                                         const graphene_vec3_t *position,
                                                         float near,
                                                         float far,
                                                         int size,
                                                         GError **error);
GTHREE_API
void gthree_renderer_unrealize (GthreeRenderer *renderer);

G_END_DECLS

#endif /* __GTHREE_RENDERER_H__ */
