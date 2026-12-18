#include <math.h>

#include "gthreeanimationclip.h"
#include "gthreeattribute.h"
#include "gthreediscreteinterpolant.h"
#include "gthreelinearinterpolant.h"
#include "gthreecubicinterpolant.h"
#include "gthreeprivate.h"

/**
 * GthreeAnimationClip:
 *
 * A clip groups tracks that animate individual properties. The clip stores the keyframes and
 * duration. A #GthreeAnimationAction adds playback state when a #GthreeAnimationMixer
 * applies the clip to an object hierarchy.
 */

typedef struct {
  char *name;
  float time;
} ClipMarker;

typedef struct {
  char *name;
  float duration;
  GthreeAnimationBlendMode blend_mode;
  GPtrArray *tracks;
  GArray *markers;
} GthreeAnimationClipPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeAnimationClip, gthree_animation_clip, G_TYPE_OBJECT)

static void
clear_marker (gpointer data)
{
  ClipMarker *marker = data;
  g_free (marker->name);
}

static void
gthree_animation_clip_init (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  priv->tracks = g_ptr_array_new_with_free_func (g_object_unref);
  priv->markers = g_array_new (FALSE, FALSE, sizeof (ClipMarker));
  g_array_set_clear_func (priv->markers, clear_marker);
}

static void
gthree_animation_clip_finalize (GObject *obj)
{
  GthreeAnimationClip *clip = GTHREE_ANIMATION_CLIP (obj);
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  g_free (priv->name);
  g_ptr_array_unref (priv->tracks);
  g_array_unref (priv->markers);

  G_OBJECT_CLASS (gthree_animation_clip_parent_class)->finalize (obj);
}

static void
gthree_animation_clip_class_init (GthreeAnimationClipClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_animation_clip_finalize;
}

/**
 * gthree_animation_clip_new:
 * @name: (nullable): the clip name
 * @duration: the initial length in seconds
 *
 * Creates an empty clip. To calculate the duration from its tracks, add the tracks first and
 * then call gthree_animation_clip_reset_duration().
 *
 * Returns: (transfer full): a new #GthreeAnimationClip
 */
GthreeAnimationClip *
gthree_animation_clip_new (const char *name, float duration)
{
  GthreeAnimationClip *clip = g_object_new (GTHREE_TYPE_ANIMATION_CLIP, NULL);
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  priv->name = g_strdup (name);
  priv->duration = duration;

  return clip;
}

static GthreeKeyframeTrack *
find_reference_track (GthreeAnimationClipPrivate *reference, GthreeKeyframeTrack *track)
{
  const char *name = gthree_keyframe_track_get_name (track);
  GthreeValueType type = gthree_keyframe_track_get_value_type (track);
  int stride = gthree_keyframe_track_get_value_size (track);
  for (guint i = 0; i < reference->tracks->len; i++)
    {
      GthreeKeyframeTrack *candidate = g_ptr_array_index (reference->tracks, i);
      if (g_strcmp0 (gthree_keyframe_track_get_name (candidate), name) == 0 &&
          gthree_keyframe_track_get_value_type (candidate) == type &&
          gthree_keyframe_track_get_value_size (candidate) == stride)
        return candidate;
    }
  return track;
}

/**
 * gthree_animation_clip_new_additive:
 * @source: the clip to convert
 * @reference_clip: (nullable): the clip supplying the reference pose, or %NULL to use @source
 * @reference_time: the time in seconds at which to sample the reference pose
 * @error: (nullable): return location for an error
 *
 * Copies @source's tracks, duration and markers into a new additive clip.
 * Numeric key values become offsets from the reference pose. Rotations become
 * quaternion deltas. Boolean and string keys retain their values. Interpolation
 * and property bindings are preserved.
 *
 * Reference tracks match by name, value type and size. If there is no match,
 * the source track supplies its own reference value at @reference_time.
 *
 * Returns: (transfer full) (nullable): a new additive clip, or %NULL on error
 */
GthreeAnimationClip *
gthree_animation_clip_new_additive (GthreeAnimationClip *source,
                                    GthreeAnimationClip *reference_clip,
                                    float reference_time,
                                    GError **error)
{
  if (!isfinite (reference_time))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
                           "The additive reference time must be finite");
      return NULL;
    }

  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (source);
  GthreeAnimationClipPrivate *reference =
      reference_clip && reference_clip != source
          ? gthree_animation_clip_get_instance_private (reference_clip)
          : NULL;
  g_autoptr(GthreeAnimationClip) clip = gthree_animation_clip_new (priv->name, priv->duration);
  GthreeAnimationClipPrivate *copy = gthree_animation_clip_get_instance_private (clip);
  copy->blend_mode = GTHREE_ANIMATION_BLEND_MODE_ADDITIVE;

  for (guint i = 0; i < priv->tracks->len; i++)
    {
      GthreeKeyframeTrack *track = g_ptr_array_index (priv->tracks, i);
      GthreeKeyframeTrack *ref_track = reference ? find_reference_track (reference, track) : track;
      GthreeKeyframeTrack *delta =
          gthree_keyframe_track_new_additive (track, ref_track, reference_time, error);
      if (!delta)
        return NULL;
      g_ptr_array_add (copy->tracks, delta);
    }

  for (guint i = 0; i < priv->markers->len; i++)
    {
      ClipMarker *marker = &g_array_index (priv->markers, ClipMarker, i);
      ClipMarker cloned = { g_strdup (marker->name), marker->time };
      g_array_append_val (copy->markers, cloned);
    }

  return g_steal_pointer (&clip);
}

/**
 * gthree_animation_clip_set_blend_mode:
 * @clip: an animation clip
 * @blend_mode: the default blend mode for new actions using @clip
 *
 * Sets the default for actions created after this call. Use additive mode for
 * hand-authored tracks that already contain offsets and quaternion deltas.
 * To convert a clip with absolute key values, use gthree_animation_clip_new_additive().
 */
void
gthree_animation_clip_set_blend_mode (GthreeAnimationClip *clip,
                                      GthreeAnimationBlendMode blend_mode)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  g_return_if_fail (blend_mode == GTHREE_ANIMATION_BLEND_MODE_NORMAL ||
                    blend_mode == GTHREE_ANIMATION_BLEND_MODE_ADDITIVE);
  priv->blend_mode = blend_mode;
}

GthreeAnimationBlendMode
gthree_animation_clip_get_blend_mode (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  return priv->blend_mode;
}

/**
 * gthree_animation_clip_add_track:
 * @clip: an animation clip
 * @track: the keyframe track to add
 *
 * Appends @track and takes a reference to it. Adding tracks leaves the clip duration
 * unchanged.
 */
void
gthree_animation_clip_add_track (GthreeAnimationClip *clip, GthreeKeyframeTrack *track)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  g_ptr_array_add (priv->tracks, g_object_ref (track));
}

/**
 * gthree_animation_clip_add_marker:
 * @clip: an animation clip
 * @name: the marker name
 * @time: a finite, nonnegative clip time in seconds
 *
 * Adds a marker without changing the duration. Call
 * gthree_animation_clip_reset_duration() to include it in the duration.
 * The mixer emits GthreeAnimationMixer::marker when playback crosses it.
 */
void
gthree_animation_clip_add_marker (GthreeAnimationClip *clip, const char *name, float time)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  g_return_if_fail (name && *name);
  g_return_if_fail (isfinite (time) && time >= 0);

  guint i = priv->markers->len;
  while (i > 0 && g_array_index (priv->markers, ClipMarker, i - 1).time > time)
    i--;
  ClipMarker marker = { g_strdup (name), time };
  g_array_insert_val (priv->markers, i, marker);
}

/**
 * gthree_animation_clip_get_n_markers:
 * @clip: an animation clip
 *
 * Returns: the number of markers in the clip
 */
guint
gthree_animation_clip_get_n_markers (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  return priv->markers->len;
}

/**
 * gthree_animation_clip_get_marker:
 * @clip: an animation clip
 * @index: a zero-based index in ascending time order
 * @time: (out) (optional): return location for the marker time
 *
 * Returns: (transfer none): the marker name owned by @clip
 */
const char *
gthree_animation_clip_get_marker (GthreeAnimationClip *clip, guint index, float *time)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  g_return_val_if_fail (index < priv->markers->len, NULL);

  ClipMarker *marker = &g_array_index (priv->markers, ClipMarker, index);
  if (time)
    *time = marker->time;
  return marker->name;
}

/**
 * gthree_animation_clip_reset_duration:
 * @clip: an animation clip
 *
 * Sets the duration to the latest keyframe or marker time, or zero when the clip is empty.
 */
void
gthree_animation_clip_reset_duration (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  int i;
  float duration = 0;

  for (i = 0; i < priv->tracks->len; i++)
    {
      GthreeKeyframeTrack *track = g_ptr_array_index (priv->tracks, i);
      float track_time = gthree_keyframe_track_get_end_time (track);
      duration = MAX (duration, track_time);
    }

  if (priv->markers->len)
    duration =
        MAX (duration, g_array_index (priv->markers, ClipMarker, priv->markers->len - 1).time);
  priv->duration = duration;
}

/**
 * gthree_animation_clip_optimize:
 * @clip: an animation clip
 *
 * Removes redundant keys from each track. Call before creating actions for @clip.
 */
void
gthree_animation_clip_optimize (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  int i;

  for (i = 0; i < priv->tracks->len; i++)
    {
      GthreeKeyframeTrack *track = g_ptr_array_index (priv->tracks, i);
      gthree_keyframe_track_optimize (track);
    }
}

/**
 * gthree_animation_clip_trim:
 * @clip: an animation clip
 *
 * Trims every track to the current clip duration and removes markers beyond it.
 */
void
gthree_animation_clip_trim (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);
  int i;

  for (i = 0; i < priv->tracks->len; i++)
    {
      GthreeKeyframeTrack *track = g_ptr_array_index (priv->tracks, i);
      gthree_keyframe_track_trim (track, 0, priv->duration);
    }

  guint count = priv->markers->len;
  while (count > 0 && g_array_index (priv->markers, ClipMarker, count - 1).time > priv->duration)
    count--;
  g_array_set_size (priv->markers, count);
}

const char *
gthree_animation_clip_get_name (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  return priv->name;
}

/**
 * gthree_animation_clip_get_duration:
 * @clip: an animation clip
 *
 * Returns: the clip's duration in seconds
 */
float
gthree_animation_clip_get_duration (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  return priv->duration;
}

int
gthree_animation_clip_get_n_tracks (GthreeAnimationClip *clip)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  return priv->tracks->len;
}

/**
 * gthree_animation_clip_get_track:
 * @clip: an animation clip
 * @i: a zero-based track index less than the number of tracks
 *
 * Gets one track by index. Use gthree_animation_clip_get_n_tracks() to find the valid range.
 *
 * Returns: (transfer none): the requested keyframe track
 */
GthreeKeyframeTrack *
gthree_animation_clip_get_track (GthreeAnimationClip *clip, int i)
{
  GthreeAnimationClipPrivate *priv = gthree_animation_clip_get_instance_private (clip);

  return g_ptr_array_index (priv->tracks, i);
}
