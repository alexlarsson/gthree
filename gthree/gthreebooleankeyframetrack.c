#include "gthreebooleankeyframetrack.h"
#include "gthreeprivate.h"

G_DEFINE_TYPE (GthreeBooleanKeyframeTrack,
               gthree_boolean_keyframe_track,
               GTHREE_TYPE_KEYFRAME_TRACK)

static void
gthree_boolean_keyframe_track_init (GthreeBooleanKeyframeTrack *track)
{
}

static void
gthree_boolean_keyframe_track_class_init (GthreeBooleanKeyframeTrackClass *klass)
{
  GthreeKeyframeTrackClass *track_class = GTHREE_KEYFRAME_TRACK_CLASS (klass);
  track_class->value_type = GTHREE_VALUE_TYPE_BOOLEAN;
  track_class->default_interpolation_mode = GTHREE_INTERPOLATION_MODE_DISCRETE;
}

/**
 * gthree_boolean_keyframe_track_new:
 * @name: the track name or property path
 * @times: (array length=n_times): key times in seconds, in nondecreasing order
 * @n_times: the number of key times, at least one
 * @values: (array length=n_values): the value at each key
 * @n_values: the number of values, equal to @n_times
 *
 * Creates a step track for a boolean property. The track copies both arrays.
 *
 * Returns: (transfer full) (nullable): the new track, or %NULL for invalid samples
 */
GthreeKeyframeTrack *
gthree_boolean_keyframe_track_new (const char *name,
                                   const float *times,
                                   guint n_times,
                                   const gboolean *values,
                                   guint n_values)
{
  if (!values || n_times != n_values ||
      !gthree_keyframe_track_validate_discrete_samples (name, times, n_times))
    return NULL;

  g_autoptr(GthreeAttributeArray) positions =
                gthree_attribute_array_new_from_float (times, n_times, 1);
  g_autoptr(GthreeAttributeArray) samples =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_UINT8, n_values, 1);
  guint8 *data = gthree_attribute_array_peek_uint8 (samples);
  for (guint i = 0; i < n_values; i++)
    data[i] = !!values[i];

  return gthree_keyframe_track_create (GTHREE_TYPE_BOOLEAN_KEYFRAME_TRACK, name, positions,
                                       samples);
}

/**
 * gthree_boolean_keyframe_track_get_value:
 * @track: a boolean track
 * @index: the zero-based key index
 *
 * Returns: the key's value
 */
gboolean
gthree_boolean_keyframe_track_get_value (GthreeBooleanKeyframeTrack *track, guint index)
{
  GthreeAttributeArray *values = gthree_keyframe_track_get_values (GTHREE_KEYFRAME_TRACK (track));
  g_return_val_if_fail (index < (guint) gthree_attribute_array_get_count (values), FALSE);
  return gthree_attribute_array_get_uint (values, index, 0) != 0;
}
