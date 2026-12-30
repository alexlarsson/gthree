#ifndef __GTHREE_ARRAY_CAMERA_H__
#define __GTHREE_ARRAY_CAMERA_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreeperspectivecamera.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_ARRAY_CAMERA (gthree_array_camera_get_type ())
GTHREE_API
G_DECLARE_FINAL_TYPE (GthreeArrayCamera,
                      gthree_array_camera,
                      GTHREE,
                      ARRAY_CAMERA,
                      GthreePerspectiveCamera)

GTHREE_API
GthreeArrayCamera *gthree_array_camera_new (void);
GTHREE_API
guint gthree_array_camera_get_n_cameras (GthreeArrayCamera *array_camera);
GTHREE_API
GthreePerspectiveCamera *gthree_array_camera_get_camera (GthreeArrayCamera *array_camera,
                                                         guint index);
GTHREE_API
const graphene_rect_t *gthree_array_camera_get_viewport (GthreeArrayCamera *array_camera,
                                                         guint index);
GTHREE_API
void gthree_array_camera_add_camera (GthreeArrayCamera *array_camera,
                                     GthreePerspectiveCamera *camera,
                                     const graphene_rect_t *viewport);
GTHREE_API
void gthree_array_camera_set_viewport (GthreeArrayCamera *array_camera,
                                       guint index,
                                       const graphene_rect_t *viewport);
GTHREE_API
void gthree_array_camera_remove_camera (GthreeArrayCamera *array_camera, guint index);

G_END_DECLS

#endif
