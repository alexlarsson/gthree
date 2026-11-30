#ifndef __GTHREE_AREA_H__
#define __GTHREE_AREA_H__

#include <gtk/gtk.h>

#include <gthree/gthree.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_AREA      (gthree_area_get_type ())
#define GTHREE_AREA(inst)     (G_TYPE_CHECK_INSTANCE_CAST ((inst), \
                                                            GTHREE_TYPE_AREA, \
                                                            GthreeArea))
#define GTHREE_IS_AREA(inst)  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), \
                                                            GTHREE_TYPE_AREA))

typedef struct {
  GtkGLArea parent;
} GthreeArea;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeArea, g_object_unref)

typedef struct {
  GtkGLAreaClass parent_class;
} GthreeAreaClass;

GTHREE_API
GType gthree_area_get_type (void) G_GNUC_CONST;

GTHREE_API
GtkWidget *gthree_area_new (GthreeScene *scene,
                            GthreeCamera *camera);

GTHREE_API
GthreeScene *   gthree_area_get_scene    (GthreeArea   *area);
GTHREE_API
void            gthree_area_set_scene    (GthreeArea   *area,
                                          GthreeScene  *scene);
GTHREE_API
GthreeCamera *  gthree_area_get_camera   (GthreeArea   *area);
GTHREE_API
void            gthree_area_set_camera   (GthreeArea   *area,
                                          GthreeCamera *camera);
GTHREE_API
GthreeRenderer *gthree_area_get_renderer (GthreeArea   *area);
GTHREE_API
void gthree_area_set_resource_group (GthreeArea *area, GthreeResourceGroup *group);
GTHREE_API
GthreeResourceGroup *gthree_area_get_resource_group (GthreeArea *area);

G_END_DECLS

#endif /* __GTHREE_AREA_H__ */
