#ifndef __GTHREE_LOADER_H__
#define __GTHREE_LOADER_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gio/gio.h>
#include <gthree/gthreegeometry.h>
#include <gthree/gthreematerial.h>
#include <gthree/gthreeanimationclip.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LOADER (gthree_loader_get_type ())
#define GTHREE_LOADER(inst) (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LOADER, GthreeLoader))
#define GTHREE_IS_LOADER(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LOADER))

typedef struct {
  GObject parent;
} GthreeLoader;

typedef struct {
  GObjectClass parent_class;

} GthreeLoaderClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLoader, g_object_unref)

typedef struct _GthreeLoaderOptions GthreeLoaderOptions;

/**
 * GthreeLoaderAnimationPointerResolver:
 * @pointer: the glTF JSON Pointer
 * @user_data: (closure): user data for the resolver
 *
 * Maps an application-specific pointer to a track name. The loader calls the
 * resolver for pointers it does not handle. The resulting track is played when
 * the application registers a property with gthree_animation_mixer_bind_property().
 *
 * Returns: (transfer full) (nullable): an allocated track name, or `NULL` to skip this pointer
 */
typedef char *(*GthreeLoaderAnimationPointerResolver) (const char *pointer, gpointer user_data);

#define GTHREE_TYPE_LOADER_OPTIONS (gthree_loader_options_get_type ())

GTHREE_API
GType gthree_loader_options_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeLoaderOptions *gthree_loader_options_new (void);
GTHREE_API
GthreeLoaderOptions *gthree_loader_options_copy (const GthreeLoaderOptions *options);
GTHREE_API
void gthree_loader_options_free (GthreeLoaderOptions *options);
GTHREE_API
gboolean gthree_loader_options_get_ignore_optional_extensions (const GthreeLoaderOptions *options);
GTHREE_API
void gthree_loader_options_set_ignore_optional_extensions (GthreeLoaderOptions *options,
                                                           gboolean ignore);
GTHREE_API
void
gthree_loader_options_set_animation_pointer_resolver (GthreeLoaderOptions *options,
                                                      GthreeLoaderAnimationPointerResolver resolver,
                                                      gpointer user_data,
                                                      GDestroyNotify destroy);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLoaderOptions, gthree_loader_options_free)

/**
 * GthreeLoaderError:
 * @GTHREE_LOADER_ERROR_FAIL: A generic loader failure.
 * @GTHREE_LOADER_ERROR_INVALID_JSON: The input cannot be parsed as JSON.
 * @GTHREE_LOADER_ERROR_INVALID_GLB: The binary container is malformed or truncated.
 * @GTHREE_LOADER_ERROR_INVALID_DATA: Asset data or a reference is invalid.
 * @GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION: The asset or container version is unsupported.
 * @GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION: A required extension is unsupported.
 * @GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE: A feature of the asset is unsupported.
 * @GTHREE_LOADER_ERROR_RESOURCE: A referenced resource could not be read or decoded.
 */
typedef enum {
  GTHREE_LOADER_ERROR_FAIL,
  GTHREE_LOADER_ERROR_INVALID_JSON,
  GTHREE_LOADER_ERROR_INVALID_GLB,
  GTHREE_LOADER_ERROR_INVALID_DATA,
  GTHREE_LOADER_ERROR_UNSUPPORTED_VERSION,
  GTHREE_LOADER_ERROR_UNSUPPORTED_EXTENSION,
  GTHREE_LOADER_ERROR_UNSUPPORTED_FEATURE,
  GTHREE_LOADER_ERROR_RESOURCE,
} GthreeLoaderError;

#define GTHREE_LOADER_ERROR (gthree_loader_error_quark ())

GTHREE_API
GQuark gthree_loader_error_quark (void);
GTHREE_API
GType gthree_loader_get_type (void) G_GNUC_CONST;

GTHREE_API
const char *gthree_loader_get_asset_version (GthreeLoader *loader);
GTHREE_API
const char *gthree_loader_get_asset_generator (GthreeLoader *loader);
GTHREE_API
const char *gthree_loader_get_asset_copyright (GthreeLoader *loader);
GTHREE_API
const char *const *gthree_loader_get_extensions_used (GthreeLoader *loader);
GTHREE_API
const char *const *gthree_loader_get_extensions_required (GthreeLoader *loader);
GTHREE_API
int gthree_loader_get_default_scene_index (GthreeLoader *loader);

GTHREE_API
int gthree_loader_get_n_scenes (GthreeLoader *loader);
GTHREE_API
GthreeScene *gthree_loader_get_scene (GthreeLoader *loader, int index);
GTHREE_API
int gthree_loader_get_n_materials (GthreeLoader *loader);
GTHREE_API
GthreeMaterial *gthree_loader_get_material (GthreeLoader *loader, int index);
GTHREE_API
int gthree_loader_get_n_animations (GthreeLoader *loader);
GTHREE_API
GthreeAnimationClip *gthree_loader_get_animation (GthreeLoader *loader, int index);

GTHREE_API
GthreeLoader *gthree_loader_parse_gltf (GBytes *data,
                                        GFile *base_path,
                                        const GthreeLoaderOptions *options,
                                        GError **error);
GTHREE_API
GthreeTexture *gthree_loader_parse_hdr (GBytes *data, GError **error);

GTHREE_API
GthreeGeometry *gthree_load_geometry_from_json (const char *data, GError **error);
G_END_DECLS

#endif /* __GTHREE_LOADER_H__ */
