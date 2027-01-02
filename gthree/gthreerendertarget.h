#ifndef __GTHREE_RENDER_TARGET_H__
#define __GTHREE_RENDER_TARGET_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gio/gio.h>
#include <cairo.h>
#include <graphene.h>
#include <gthree/gthreeenums.h>
#include <gthree/gthreetypes.h>
#include <gthree/gthreeresource.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_RENDER_TARGET (gthree_render_target_get_type ())
#define GTHREE_RENDER_TARGET(inst)                                                                 \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_RENDER_TARGET, GthreeRenderTarget))
#define GTHREE_RENDER_TARGET_CLASS(klass)                                                          \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_RENDER_TARGET, GthreeRenderTargetClass))
#define GTHREE_IS_RENDER_TARGET(inst)                                                              \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_RENDER_TARGET))
#define GTHREE_RENDER_TARGET_GET_CLASS(inst)                                                       \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_RENDER_TARGET, GthreeRenderTargetClass))

typedef struct {
  GthreeResource parent;
} GthreeRenderTarget;

typedef struct {
  GthreeResourceClass parent_class;

} GthreeRenderTargetClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeRenderTarget, g_object_unref)

GTHREE_API
GType gthree_render_target_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeRenderTarget *gthree_render_target_new (int width, int height);
GTHREE_API
GthreeRenderTarget *
gthree_render_target_new_with_color_attachments (int width,
                                                 int height,
                                                 const GthreeMemoryFormat *formats,
                                                 guint n_attachments);
GTHREE_API
GthreeRenderTarget *gthree_render_target_new_cube (int size);
GTHREE_API
GthreeRenderTarget *gthree_render_target_clone (GthreeRenderTarget *target);
GTHREE_API
gboolean gthree_render_target_get_is_cube (GthreeRenderTarget *target);

GTHREE_API
int gthree_render_target_get_width (GthreeRenderTarget *target);
GTHREE_API
int gthree_render_target_get_height (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_size (GthreeRenderTarget *target, int width, int height);
GTHREE_API
const graphene_rect_t *gthree_render_target_get_viewport (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_viewport (GthreeRenderTarget *target,
                                        float x,
                                        float y,
                                        float width,
                                        float height);
GTHREE_API
const graphene_rect_t *gthree_render_target_get_scissor (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_scissor (GthreeRenderTarget *target,
                                       float x,
                                       float y,
                                       float width,
                                       float height);
GTHREE_API
gboolean gthree_render_target_get_scissor_test (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_scissor_test (GthreeRenderTarget *target, gboolean scissor_test);
GTHREE_API
guint gthree_render_target_get_n_color_attachments (GthreeRenderTarget *target);
GTHREE_API
GthreeTexture *gthree_render_target_get_color_texture (GthreeRenderTarget *target,
                                                       guint attachment);
GTHREE_API
void gthree_render_target_set_color_texture_format (GthreeRenderTarget *target,
                                                    guint attachment,
                                                    GthreeMemoryFormat format);
GTHREE_API
GthreeTexture *gthree_render_target_get_texture (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_texture_format (GthreeRenderTarget *target,
                                              GthreeMemoryFormat format);
GTHREE_API
gboolean gthree_render_target_get_depth_buffer (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_depth_buffer (GthreeRenderTarget *target, gboolean depth_buffer);
GTHREE_API
gboolean gthree_render_target_get_stencil_buffer (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_stencil_buffer (GthreeRenderTarget *target, gboolean stencil_buffer);
GTHREE_API
int gthree_render_target_get_samples (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_samples (GthreeRenderTarget *target, int samples);
GTHREE_API
int gthree_render_target_get_effective_samples (GthreeRenderTarget *target, GthreeRenderer *renderer);
GTHREE_API
gboolean gthree_render_target_get_resolve_depth_buffer (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_resolve_depth_buffer (GthreeRenderTarget *target, gboolean resolve);
GTHREE_API
gboolean gthree_render_target_get_resolve_stencil_buffer (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_resolve_stencil_buffer (GthreeRenderTarget *target, gboolean resolve);
GTHREE_API
GthreeTexture *gthree_render_target_get_depth_texture (GthreeRenderTarget *target);
GTHREE_API
void gthree_render_target_set_depth_texture (GthreeRenderTarget *target, GthreeTexture *texture);
GTHREE_API
void gthree_render_target_update_mipmap (GthreeRenderTarget *target, GthreeRenderer *renderer);
GTHREE_API
gboolean gthree_render_target_read_color_pixels (GthreeRenderTarget *target,
                                                 GthreeRenderer *renderer,
                                                 guint attachment,
                                                 int face,
                                                 int level,
                                                 const cairo_rectangle_int_t *area,
                                                 GthreeMemoryFormat format,
                                                 guint8 *data,
                                                 gsize size,
                                                 gsize stride,
                                                 gboolean flip_y,
                                                 GError **error);
GTHREE_API
gboolean gthree_render_target_read_pixels (GthreeRenderTarget *target,
                                           GthreeRenderer *renderer,
                                           int face,
                                           int level,
                                           const cairo_rectangle_int_t *area,
                                           GthreeMemoryFormat format,
                                           guint8 *data,
                                           gsize size,
                                           gsize stride,
                                           gboolean flip_y,
                                           GError **error);

G_END_DECLS

#endif /* __GTHREE_RENDER_TARGET_H__ */
