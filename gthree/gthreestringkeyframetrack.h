#ifndef __GTHREE_STRING_KEYFRAME_TRACK_H__
#define __GTHREE_STRING_KEYFRAME_TRACK_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <gthree/gthreekeyframetrack.h>

G_BEGIN_DECLS

#define GTHREE_TYPE_STRING_KEYFRAME_TRACK (gthree_string_keyframe_track_get_type ())
#define GTHREE_STRING_KEYFRAME_TRACK(inst)                                                         \
  (G_TYPE_CHECK_INSTANCE_CAST ((inst), GTHREE_TYPE_STRING_KEYFRAME_TRACK,                          \
                               GthreeStringKeyframeTrack))
#define GTHREE_IS_STRING_KEYFRAME_TRACK(inst)                                                      \
  (G_TYPE_CHECK_INSTANCE_TYPE ((inst), GTHREE_TYPE_STRING_KEYFRAME_TRACK))

typedef struct {
  GthreeKeyframeTrack parent;
} GthreeStringKeyframeTrack;

typedef struct {
  GthreeKeyframeTrackClass parent_class;
} GthreeStringKeyframeTrackClass;

G_DEFINE_AUTOPTR_CLEANUP_FUNC (GthreeStringKeyframeTrack, g_object_unref)

GTHREE_API
GType gthree_string_keyframe_track_get_type (void) G_GNUC_CONST;
GTHREE_API
GthreeKeyframeTrack *gthree_string_keyframe_track_new (const char *name,
                                                       const float *times,
                                                       guint n_times,
                                                       char *const *values,
                                                       guint n_values);
GTHREE_API
const char *gthree_string_keyframe_track_get_value (GthreeStringKeyframeTrack *track, guint index);

G_END_DECLS

#endif /* __GTHREE_STRING_KEYFRAME_TRACK_H__ */
