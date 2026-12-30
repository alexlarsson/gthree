#ifndef __GTHREE_STEREO_CAMERA_H__
#define __GTHREE_STEREO_CAMERA_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreeperspectivecamera.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_STEREO_CAMERA (gthree_stereo_camera_get_type ())
GTHREE_API
G_DECLARE_FINAL_TYPE (GthreeStereoCamera, gthree_stereo_camera, GTHREE, STEREO_CAMERA, GObject)

GTHREE_API
GthreeStereoCamera *gthree_stereo_camera_new (void);
GTHREE_API
GthreePerspectiveCamera *gthree_stereo_camera_get_left (GthreeStereoCamera *stereo);
GTHREE_API
GthreePerspectiveCamera *gthree_stereo_camera_get_right (GthreeStereoCamera *stereo);
GTHREE_API
float gthree_stereo_camera_get_aspect (GthreeStereoCamera *stereo);
GTHREE_API
void gthree_stereo_camera_set_aspect (GthreeStereoCamera *stereo, float aspect);
GTHREE_API
float gthree_stereo_camera_get_eye_separation (GthreeStereoCamera *stereo);
GTHREE_API
void gthree_stereo_camera_set_eye_separation (GthreeStereoCamera *stereo, float separation);
GTHREE_API
float gthree_stereo_camera_get_focus (GthreeStereoCamera *stereo);
GTHREE_API
void gthree_stereo_camera_set_focus (GthreeStereoCamera *stereo, float focus);
GTHREE_API
void gthree_stereo_camera_update (GthreeStereoCamera *stereo, GthreePerspectiveCamera *camera);

G_END_DECLS

#endif
