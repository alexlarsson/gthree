#ifndef __GTHREE_PROPERTY_BINDING_H__
#define __GTHREE_PROPERTY_BINDING_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gio/gio.h>
#include <gthree/gthreetypes.h>
#include <gthree/gthreeenums.h>
#include <gthree/gthreeobject.h>
#include <gthree/gthreekeyframetrack.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_PROPERTY_BINDING (gthree_property_binding_get_type ())
#define GTHREE_PROPERTY_BINDING(inst)                                                              \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_PROPERTY_BINDING, GthreePropertyBinding))
#define GTHREE_PROPERTY_BINDING_CLASS(klass)                                                       \
  (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_PROPERTY_BINDING, GthreePropertyBindingClass))
#define GTHREE_IS_PROPERTY_BINDING(inst)                                                           \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_PROPERTY_BINDING))
#define GTHREE_PROPERTY_BINDING_GET_CLASS(inst)                                                    \
  (G_TYPE_INSTANCE_GET_CLASS ((inst), GTHREE_TYPE_PROPERTY_BINDING, GthreePropertyBindingClass))

typedef struct {
  GObject parent;
} GthreePropertyBinding;

typedef struct {
  GObjectClass parent_class;
} GthreePropertyBindingClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreePropertyBinding, g_object_unref)

GType gthree_property_binding_get_type (void) G_GNUC_CONST;

GthreePropertyBinding *gthree_property_binding_new (GthreeObject *root, const char *path);
GthreePropertyBinding *gthree_property_binding_new_for_property (GObject *object,
                                                                 GParamSpec *property);
GthreePropertyBinding *gthree_property_binding_new_for_discrete_path (GthreeObject *root,
                                                                      const char *path);
int gthree_property_binding_get_property_size (GParamSpec *property);
gboolean gthree_property_binding_matches_track (GthreePropertyBinding *binding,
                                                GthreeKeyframeTrack *track);

GthreeObject *gthree_property_binding_get_root (GthreePropertyBinding *binding);
const char *gthree_property_binding_get_path (GthreePropertyBinding *binding);
void ghtree_property_binding_get_value (GthreePropertyBinding *binding, float *buffer, int offset);
void ghtree_property_binding_set_value (GthreePropertyBinding *binding, float *buffer, int offset);
char *gthree_property_binding_dup_string_value (GthreePropertyBinding *binding);
void gthree_property_binding_set_string_value (GthreePropertyBinding *binding, const char *string);
void
gthree_property_binding_restore_value (GthreePropertyBinding *binding, float *buffer, int offset);

G_END_DECLS

#endif /* __GTHREE_PROPERTY_BINDING_H__ */
