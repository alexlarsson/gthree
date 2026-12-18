#include "gthreestringkeyframetrack.h"
#include "gthreeprivate.h"

G_DEFINE_TYPE (GthreeStringKeyframeTrack, gthree_string_keyframe_track, GTHREE_TYPE_KEYFRAME_TRACK)

static void
gthree_string_keyframe_track_init (GthreeStringKeyframeTrack *track)
{
}

static void
gthree_string_keyframe_track_class_init (GthreeStringKeyframeTrackClass *klass)
{
  GthreeKeyframeTrackClass *track_class = GTHREE_KEYFRAME_TRACK_CLASS (klass);
  track_class->value_type = GTHREE_VALUE_TYPE_STRING;
  track_class->default_interpolation_mode = GTHREE_INTERPOLATION_MODE_DISCRETE;
}

/**
 * gthree_string_keyframe_track_new:
 * @name: the track name or property path
 * @times: (array length=n_times): key times in seconds, in nondecreasing order
 * @n_times: the number of key times, at least one
 * @values: (array length=n_values) (element-type utf8): the string at each key, which may be %NULL
 * @n_values: the number of values, equal to @n_times
 *
 * Creates a step track for a string property. The track copies both arrays and their strings.
 *
 * Returns: (transfer full) (nullable): the new track, or %NULL for invalid samples
 */
GthreeKeyframeTrack *
gthree_string_keyframe_track_new (const char *name,
                                  const float *times,
                                  guint n_times,
                                  char *const *values,
                                  guint n_values)
{
  if (!values || n_times != n_values ||
      !gthree_keyframe_track_validate_discrete_samples (name, times, n_times))
    return NULL;

  g_autoptr(GthreeAttributeArray) positions =
                gthree_attribute_array_new_from_float (times, n_times, 1);
  g_autoptr(GPtrArray) samples = g_ptr_array_new_full (n_values, g_free);
  for (guint i = 0; i < n_values; i++)
    g_ptr_array_add (samples, g_strdup (values[i]));

  return gthree_keyframe_track_create_strings (name, positions, samples);
}

/**
 * gthree_string_keyframe_track_get_value:
 * @track: a string track
 * @index: the zero-based key index
 *
 * Returns: (transfer none) (nullable): the string owned by the track
 */
const char *
gthree_string_keyframe_track_get_value (GthreeStringKeyframeTrack *track, guint index)
{
  return gthree_keyframe_track_get_string_value (GTHREE_KEYFRAME_TRACK (track), index);
}
