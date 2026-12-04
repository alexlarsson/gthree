#ifndef __GTHREE_LOD_H__
#define __GTHREE_LOD_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreeobject.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_LOD (gthree_lod_get_type ())
#define GTHREE_LOD(inst) (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_LOD, GthreeLOD))
#define GTHREE_LOD_CLASS(klass) (G_TYPE_CHECK_CLASS_CAST ((klass), GTHREE_TYPE_LOD, GthreeLODClass))
#define GTHREE_IS_LOD(inst) (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_LOD))
#define GTHREE_IS_LOD_CLASS(klass) (G_TYPE_CHECK_CLASS_TYPE ((klass), GTHREE_TYPE_LOD))
#define GTHREE_LOD_GET_CLASS(obj)                                                                  \
  (G_TYPE_INSTANCE_GET_CLASS ((obj), GTHREE_TYPE_LOD, GthreeLODClass))

struct _GthreeLOD {
  GthreeObject parent;
};

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeLOD, g_object_unref)

typedef struct {
  GthreeObjectClass parent_class;

} GthreeLODClass;

GTHREE_API
GType gthree_lod_get_type (void) G_GNUC_CONST;

GTHREE_API
GthreeLOD *gthree_lod_new (void);

GTHREE_API
void gthree_lod_add_level (GthreeLOD *lod, GthreeObject *object, float distance, float hysteresis);
GTHREE_API
gboolean gthree_lod_remove_level (GthreeLOD *lod, float distance);
GTHREE_API
guint gthree_lod_get_n_levels (GthreeLOD *lod);
GTHREE_API
GthreeObject *
gthree_lod_get_level (GthreeLOD *lod, guint index, float *distance, float *hysteresis);
GTHREE_API
guint gthree_lod_get_current_level (GthreeLOD *lod);
GTHREE_API
GthreeObject *gthree_lod_get_object_for_distance (GthreeLOD *lod, float distance);
GTHREE_API
gboolean gthree_lod_get_auto_update (GthreeLOD *lod);
GTHREE_API
void gthree_lod_set_auto_update (GthreeLOD *lod, gboolean enabled);
GTHREE_API
void gthree_lod_update (GthreeLOD *lod, GthreeCamera *camera);

G_END_DECLS

#endif /* __GTHREE_LOD_H__ */
