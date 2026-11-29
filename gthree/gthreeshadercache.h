#ifndef __GTHREE_SHADER_CACHE_H__
#define __GTHREE_SHADER_CACHE_H__

#if !defined (__GTHREE_H_INSIDE__) && !defined (GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <glib-object.h>
#include <gthree/gthreetypes.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_SHADER_CACHE (gthree_shader_cache_get_type ())
#define GTHREE_SHADER_CACHE(obj) (G_TYPE_CHECK_INSTANCE_CAST ((obj), GTHREE_TYPE_SHADER_CACHE, GthreeShaderCache))
#define GTHREE_IS_SHADER_CACHE(obj) (G_TYPE_CHECK_INSTANCE_TYPE ((obj), GTHREE_TYPE_SHADER_CACHE))

struct _GthreeShaderCache {
  GObject parent;
};

typedef struct {
  GObjectClass parent_class;
} GthreeShaderCacheClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeShaderCache, g_object_unref)

GTHREE_API
GType gthree_shader_cache_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeShaderCache *gthree_shader_cache_new (void);
GTHREE_API
void gthree_shader_cache_ref_realized (GthreeShaderCache *cache);
GTHREE_API
void gthree_shader_cache_unref_realized (GthreeShaderCache *cache);

G_END_DECLS

#endif
