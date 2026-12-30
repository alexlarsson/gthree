#include <math.h>

#include "gthreekeyframetrack.h"
#include "gthreeattribute.h"
#include "gthreediscreteinterpolant.h"
#include "gthreelinearinterpolant.h"
#include "gthreecubicinterpolant.h"
#include "gthreeprivate.h"
#include "gthreestringkeyframetrack.h"

/**
 * GthreeKeyframeTrack:
 *
 * Numeric tracks retain arrays of type %GTHREE_ATTRIBUTE_TYPE_FLOAT and copy other numeric
 * arrays to float storage.
 */

typedef struct {
  char *name;
  GthreeAttributeArray *times;
  GthreeAttributeArray *values;
  GPtrArray *strings;
  GthreeAttributeArray *tangents;
  GObject *target;
  const char *property_name;
  gboolean requires_named_binding;
  GthreeInterpolationMode interpolation;
} GthreeKeyframeTrackPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeKeyframeTrack, gthree_keyframe_track, G_TYPE_OBJECT)

static void
gthree_keyframe_track_init (GthreeKeyframeTrack *keyframe_track)
{
}

static void
gthree_keyframe_track_finalize (GObject *obj)
{
  GthreeKeyframeTrack *track = GTHREE_KEYFRAME_TRACK (obj);
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);

  g_free (priv->name);
  gthree_attribute_array_unref (priv->times);
  g_clear_pointer (&priv->values, gthree_attribute_array_unref);
  g_clear_pointer (&priv->strings, g_ptr_array_unref);
  g_clear_pointer (&priv->tangents, gthree_attribute_array_unref);
  g_clear_object (&priv->target);

  G_OBJECT_CLASS (gthree_keyframe_track_parent_class)->finalize (obj);
}

void
_gthree_keyframe_track_set_property_target (GthreeKeyframeTrack *track,
                                            GObject *target,
                                            const char *property_name)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  g_set_object (&priv->target, target);
  priv->property_name =
      g_object_class_find_property (G_OBJECT_GET_CLASS (target), property_name)->name;
}

GObject *
_gthree_keyframe_track_get_property_target (GthreeKeyframeTrack *track, const char **property_name)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  *property_name = priv->property_name;
  return priv->target;
}

void
_gthree_keyframe_track_require_named_binding (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  priv->requires_named_binding = TRUE;
}

gboolean
_gthree_keyframe_track_requires_named_binding (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  return priv->requires_named_binding;
}

const char *
gthree_keyframe_track_get_name (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  return priv->name;
}

float
gthree_keyframe_track_get_end_time (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  int n_times = gthree_attribute_array_get_count (priv->times);
  return gthree_attribute_array_get_float_at (priv->times, n_times - 1, 0);
}

GthreeValueType
gthree_keyframe_track_get_value_type (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackClass *class = GTHREE_KEYFRAME_TRACK_GET_CLASS (track);
  return class->value_type;
}

int
gthree_keyframe_track_get_value_size (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  return priv->strings ? 1 : gthree_attribute_array_get_stride (priv->values);
}

/**
 * gthree_keyframe_track_get_times:
 *
 * Returns: (transfer none) (skip):
 */
GthreeAttributeArray *
gthree_keyframe_track_get_times (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  return priv->times;
}
/**
 * gthree_keyframe_track_get_values:
 *
 * Returns: (transfer none) (nullable) (skip): the numeric keys, or %NULL for a string track
 */
GthreeAttributeArray *
gthree_keyframe_track_get_values (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  return priv->values;
}

const char *
gthree_keyframe_track_get_string_value (GthreeKeyframeTrack *track, guint index)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  g_return_val_if_fail (priv->strings && index < priv->strings->len, NULL);
  return g_ptr_array_index (priv->strings, index);
}

static GthreeInterpolant *
create_discrete_interpolant (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);

  if (priv->strings)
    return gthree_interpolant_create_strings (priv->times, priv->strings);
  return gthree_discrete_interpolant_new (priv->times, priv->values);
}

static GthreeInterpolant *
create_linear_interpolant (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);

  return gthree_linear_interpolant_new (priv->times, priv->values);
}

static GthreeInterpolant *
create_smooth_interpolant (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);

  return gthree_cubic_interpolant_new (priv->times, priv->values);
}

static void
gthree_keyframe_track_class_init (GthreeKeyframeTrackClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_keyframe_track_finalize;

  klass->default_interpolation_mode = GTHREE_INTERPOLATION_MODE_LINEAR;
  klass->create_discrete_interpolant = create_discrete_interpolant;
  klass->create_linear_interpolant = create_linear_interpolant;
  klass->create_smooth_interpolant = create_smooth_interpolant;
}

static GthreeAttributeArray *
ref_float_samples (GthreeAttributeArray *array)
{
  if (gthree_attribute_array_get_attribute_type (array) == GTHREE_ATTRIBUTE_TYPE_FLOAT)
    return gthree_attribute_array_ref (array);

  int count = gthree_attribute_array_get_count (array);
  int stride = gthree_attribute_array_get_stride (array);
  GthreeAttributeArray *samples = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, count,
                                                              stride);
  float *dest = gthree_attribute_array_peek_float (samples);
  for (int i = 0; i < count; i++)
    gthree_attribute_array_get_elements_as_float (array, i, 0, dest + i * stride, stride);

  return samples;
}

/**
 * gthree_keyframe_track_set_interpolation:
 * @track: a keyframe track
 * @interpolation: how to sample between keys
 *
 * Sets the interpolation for a numeric track. Boolean and string tracks
 * always use discrete interpolation.
 */
void
gthree_keyframe_track_set_interpolation (GthreeKeyframeTrack *track,
                                         GthreeInterpolationMode interpolation)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  GthreeValueType type = gthree_keyframe_track_get_value_type (track);
  if (type == GTHREE_VALUE_TYPE_BOOLEAN || type == GTHREE_VALUE_TYPE_STRING)
    return;
  g_clear_pointer (&priv->tangents, gthree_attribute_array_unref);
  priv->interpolation = interpolation;
}

void
gthree_keyframe_track_set_cubic_spline (GthreeKeyframeTrack *track, GthreeAttributeArray *tangents)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  GthreeAttributeArray *samples = ref_float_samples (tangents);
  g_clear_pointer (&priv->tangents, gthree_attribute_array_unref);
  priv->tangents = samples;
}

void
gthree_keyframe_track_shift (GthreeKeyframeTrack *track, float time_offset)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  int i, n_times;
  float *times;

  times = gthree_attribute_array_peek_float (priv->times);
  n_times = gthree_attribute_array_get_count (priv->times);

  for (i = 0; i < n_times; i++)
    times[i] += time_offset;
}

void
gthree_keyframe_track_scale (GthreeKeyframeTrack *track, float time_scale)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  int i, n_times;
  float *times;

  times = gthree_attribute_array_peek_float (priv->times);
  n_times = gthree_attribute_array_get_count (priv->times);

  for (i = 0; i < n_times; i++)
    times[i] *= time_scale;

  if (priv->tangents && time_scale != 0)
    {
      float *tangents = gthree_attribute_array_peek_float (priv->tangents);
      int n_tangents = n_times * gthree_attribute_array_get_stride (priv->tangents);
      for (i = 0; i < n_tangents; i++)
        tangents[i] /= time_scale;
    }
}

void
gthree_keyframe_track_trim (GthreeKeyframeTrack *track, float start_time, float end_time)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  GthreeAttributeArray *new_times;
  float *times;
  int from, to, n_times;

  times = gthree_attribute_array_peek_float (priv->times);
  n_times = gthree_attribute_array_get_count (priv->times);

  from = 0;
  to = n_times - 1;

  while (from != n_times && times[from] < start_time)
    ++from;

  while (to != -1 && times[to] > end_time)
    --to;

  ++to; // inclusive -> exclusive bound

  if (from != 0 || to != n_times)
    {
      // empty tracks are forbidden, so keep at least one keyframe
      if (from >= to)
        {
          to = MAX (to, 1);
          from = to - 1;
        }

      new_times = gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, to - from, 1);
      gthree_attribute_array_copy_at (new_times, 0, 0, priv->times, from, 0, 1, to - from);
      gthree_attribute_array_unref (priv->times);
      priv->times = new_times;

      if (priv->strings)
        {
          GPtrArray *strings = g_ptr_array_new_full (to - from, g_free);
          for (int i = from; i < to; i++)
            g_ptr_array_add (strings, g_strdup (g_ptr_array_index (priv->strings, i)));
          g_ptr_array_unref (priv->strings);
          priv->strings = strings;
        }
      else
        {
          GthreeAttributeArray *old_values = priv->values;
          int stride = gthree_attribute_array_get_stride (old_values);
          priv->values =
              gthree_attribute_array_reshape (old_values, from, 0, to - from, stride, TRUE);
          gthree_attribute_array_unref (old_values);
        }

      if (priv->tangents)
        {
          GthreeAttributeArray *old_tangents = priv->tangents;
          int stride = gthree_attribute_array_get_stride (old_tangents);
          priv->tangents =
              gthree_attribute_array_reshape (old_tangents, from, 0, to - from, stride, TRUE);
          gthree_attribute_array_unref (old_tangents);
        }
    }
}

/**
 * gthree_keyframe_track_optimize:
 * @track: a keyframe track
 *
 * Removes redundant keys from linear and discrete tracks while retaining both
 * endpoints and any keys with repeated times. Smooth and cubic spline tracks
 * retain all keys because neighboring keys affect the curve.
 *
 * Optimize tracks before creating actions or interpolants that use them.
 */
void
gthree_keyframe_track_optimize (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  int count = gthree_attribute_array_get_count (priv->times);
  if (count < 3 || priv->tangents || priv->interpolation == GTHREE_INTERPOLATION_MODE_SMOOTH)
    return;
  g_return_if_fail (priv->strings || gthree_attribute_array_get_count (priv->values) == count);
  g_return_if_fail (gthree_attribute_array_get_stride (priv->times) == 1);
  g_return_if_fail (gthree_attribute_array_get_attribute_type (priv->times) ==
                    GTHREE_ATTRIBUTE_TYPE_FLOAT);

  const float *times = gthree_attribute_array_peek_float (priv->times);
  GthreeAttributeType type = GTHREE_ATTRIBUTE_TYPE_UINT8;
  int stride = 0;
  gsize key_size = 0;
  const guint8 *values = NULL;
  if (priv->values)
    {
      type = gthree_attribute_array_get_attribute_type (priv->values);
      stride = gthree_attribute_array_get_stride (priv->values);
      key_size = (gsize) stride * gthree_attribute_type_length (type);
      values = gthree_attribute_array_peek_uint8 (priv->values);
    }
  g_autofree int *kept = g_new (int, count);
  int n_kept = 0;

  kept[n_kept++] = 0;
  for (int i = 1; i < count - 1; i++)
    {
      gboolean same_value;
      if (priv->strings)
        same_value = g_strcmp0 (g_ptr_array_index (priv->strings, i),
                                g_ptr_array_index (priv->strings, i - 1)) == 0;
      else
        {
          const guint8 *value = values + i * key_size;
          same_value = memcmp (value, value - key_size, key_size) == 0 &&
                       (priv->interpolation != GTHREE_INTERPOLATION_MODE_LINEAR ||
                        memcmp (value, value + key_size, key_size) == 0);
        }
      if (times[i - 1] >= times[i] || times[i] >= times[i + 1] || !same_value)
        kept[n_kept++] = i;
    }
  kept[n_kept++] = count - 1;

  if (n_kept == count)
    return;

  GthreeAttributeArray *new_times =
      gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, n_kept, 1);
  float *time_data = gthree_attribute_array_peek_float (new_times);
  for (int i = 0; i < n_kept; i++)
    time_data[i] = times[kept[i]];
  if (priv->strings)
    {
      GPtrArray *strings = g_ptr_array_new_full (n_kept, g_free);
      for (int i = 0; i < n_kept; i++)
        g_ptr_array_add (strings, g_strdup (g_ptr_array_index (priv->strings, kept[i])));
      g_ptr_array_unref (priv->strings);
      priv->strings = strings;
    }
  else
    {
      GthreeAttributeArray *new_values = gthree_attribute_array_new (type, n_kept, stride);
      guint8 *value_data = gthree_attribute_array_peek_uint8 (new_values);
      for (int i = 0; i < n_kept; i++)
        memcpy (value_data + i * key_size, values + kept[i] * key_size, key_size);
      gthree_attribute_array_unref (priv->values);
      priv->values = new_values;
    }

  gthree_attribute_array_unref (priv->times);
  priv->times = new_times;
}

static void
make_quaternion_delta (const graphene_quaternion_t *inverse_reference, float *components)
{
  graphene_quaternion_t rotation;
  graphene_vec4_t result;
  graphene_quaternion_init (&rotation, components[0], components[1], components[2], components[3]);
  graphene_quaternion_multiply (inverse_reference, &rotation, &rotation);
  graphene_quaternion_to_vec4 (&rotation, &result);
  graphene_vec4_to_float (&result, components);
}

static gboolean
has_samples (GthreeKeyframeTrackPrivate *priv, int stride)
{
  int count = gthree_attribute_array_get_count (priv->times);
  return count > 0 && gthree_attribute_array_get_count (priv->values) == count &&
         gthree_attribute_array_get_stride (priv->values) == stride &&
         gthree_attribute_array_get_stride (priv->times) == 1 &&
         gthree_attribute_array_get_attribute_type (priv->times) == GTHREE_ATTRIBUTE_TYPE_FLOAT;
}

static GthreeKeyframeTrack *
copy_track (GthreeKeyframeTrack *track, GthreeAttributeArray *values)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  int count = gthree_attribute_array_get_count (priv->times);
  g_autoptr(GthreeAttributeArray) times =
                gthree_attribute_array_reshape (priv->times, 0, 0, count, 1, FALSE);
  GthreeKeyframeTrack *copy =
      gthree_keyframe_track_create (G_OBJECT_TYPE (track), priv->name, times, values);
  GthreeKeyframeTrackPrivate *copy_priv = gthree_keyframe_track_get_instance_private (copy);
  copy_priv->interpolation = priv->interpolation;
  copy_priv->target = priv->target ? g_object_ref (priv->target) : NULL;
  copy_priv->property_name = priv->property_name;
  copy_priv->requires_named_binding = priv->requires_named_binding;
  if (priv->strings)
    copy_priv->strings = g_ptr_array_ref (priv->strings);
  if (priv->tangents)
    copy_priv->tangents = gthree_attribute_array_reshape (
        priv->tangents, 0, 0, count, gthree_attribute_array_get_stride (priv->tangents), FALSE);
  return copy;
}

GthreeKeyframeTrack *
gthree_keyframe_track_new_additive (GthreeKeyframeTrack *track,
                                    GthreeKeyframeTrack *reference_track,
                                    float reference_time,
                                    GError **error)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  GthreeValueType type = gthree_keyframe_track_get_value_type (track);
  if (type == GTHREE_VALUE_TYPE_STRING)
    return copy_track (track, NULL);
  if (type == GTHREE_VALUE_TYPE_BOOLEAN)
    {
      int count = gthree_attribute_array_get_count (priv->values);
      g_autoptr(GthreeAttributeArray) values =
                    gthree_attribute_array_reshape (priv->values, 0, 0, count, 1, FALSE);
      return copy_track (track, values);
    }

  GthreeKeyframeTrackPrivate *ref_priv =
      gthree_keyframe_track_get_instance_private (reference_track);
  int stride = gthree_attribute_array_get_stride (priv->values);
  gboolean quaternion = type == GTHREE_VALUE_TYPE_QUATERNION;
  if (stride <= 0 || (quaternion && stride != 4) || !has_samples (priv, stride) ||
      !has_samples (ref_priv, stride))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                   "Track '%s' has invalid samples for additive conversion", priv->name);
      return NULL;
    }

  g_autoptr(GthreeInterpolant) interpolant =
                gthree_keyframe_track_create_interpolant (reference_track);
  GthreeAttributeArray *sample = gthree_interpolant_evaluate (interpolant, reference_time);
  g_autofree float *reference = g_new (float, stride);
  gthree_attribute_array_get_elements_as_float (sample, 0, 0, reference, stride);
  graphene_quaternion_t inverse_reference;
  if (quaternion)
    {
      graphene_quaternion_init (&inverse_reference, reference[0], reference[1], reference[2],
                                reference[3]);
      float length_squared = graphene_quaternion_dot (&inverse_reference, &inverse_reference);
      if (!(length_squared > 0) || !isfinite (length_squared))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
                       "Track '%s' has an invalid reference rotation", priv->name);
          return NULL;
        }
      graphene_quaternion_normalize (&inverse_reference, &inverse_reference);
      graphene_quaternion_invert (&inverse_reference, &inverse_reference);
    }

  int count = gthree_attribute_array_get_count (priv->times);
  g_autoptr(GthreeAttributeArray) values =
                gthree_attribute_array_new (GTHREE_ATTRIBUTE_TYPE_FLOAT, count, stride);
  float *data = gthree_attribute_array_peek_float (values);
  for (int i = 0; i < count; i++)
    {
      gthree_attribute_array_get_elements_as_float (priv->values, i, 0, data, stride);
      if (quaternion)
        make_quaternion_delta (&inverse_reference, data);
      else
        for (int j = 0; j < stride; j++)
          data[j] -= reference[j];
      data += stride;
    }

  GthreeKeyframeTrack *copy = copy_track (track, values);
  GthreeKeyframeTrackPrivate *copy_priv = gthree_keyframe_track_get_instance_private (copy);
  if (quaternion && copy_priv->tangents)
    {
      float *tangents = gthree_attribute_array_peek_float (copy_priv->tangents);
      for (gsize i = 0; i < (gsize) count * 2; i++)
        make_quaternion_delta (&inverse_reference, tangents + i * stride);
    }

  return copy;
}

/**
 * gthree_keyframe_track_create_interpolant:
 *
 * Returns: (transfer full):
 */
GthreeInterpolant *
gthree_keyframe_track_create_interpolant (GthreeKeyframeTrack *track)
{
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  GthreeKeyframeTrackClass *class = GTHREE_KEYFRAME_TRACK_GET_CLASS (track);

  if (priv->tangents)
    return gthree_cubic_spline_interpolant_new (priv->times, priv->values, priv->tangents,
                                                class->value_type == GTHREE_VALUE_TYPE_QUATERNION);

  switch (priv->interpolation)
    {
    case GTHREE_INTERPOLATION_MODE_DISCRETE:
      return class->create_discrete_interpolant (track);
    case GTHREE_INTERPOLATION_MODE_LINEAR:
      return class->create_linear_interpolant (track);
    case GTHREE_INTERPOLATION_MODE_SMOOTH:
      return class->create_smooth_interpolant (track);
    default:
      g_assert_not_reached ();
    }
}

GthreeKeyframeTrack *
gthree_keyframe_track_create (GType type,
                              const char *name,
                              GthreeAttributeArray *times,
                              GthreeAttributeArray *values)
{
  GthreeKeyframeTrack *track;
  GthreeKeyframeTrackPrivate *priv;

  track = g_object_new (type, NULL);
  priv = gthree_keyframe_track_get_instance_private (track);
  GthreeKeyframeTrackClass *klass = GTHREE_KEYFRAME_TRACK_GET_CLASS (track);

  priv->name = g_strdup (name);
  priv->times = ref_float_samples (times);
  if (values)
    priv->values = klass->value_type == GTHREE_VALUE_TYPE_BOOLEAN
                       ? gthree_attribute_array_ref (values)
                       : ref_float_samples (values);
  priv->interpolation = klass->default_interpolation_mode;

  return track;
}

GthreeKeyframeTrack *
gthree_keyframe_track_create_strings (const char *name,
                                      GthreeAttributeArray *times,
                                      GPtrArray *values)
{
  GthreeKeyframeTrack *track =
      gthree_keyframe_track_create (GTHREE_TYPE_STRING_KEYFRAME_TRACK, name, times, NULL);
  GthreeKeyframeTrackPrivate *priv = gthree_keyframe_track_get_instance_private (track);
  priv->strings = g_ptr_array_ref (values);
  return track;
}

gboolean
gthree_keyframe_track_validate_discrete_samples (const char *name, const float *times, guint n_keys)
{
  if (!name || !*name || !times || n_keys == 0 || n_keys > G_MAXINT)
    return FALSE;
  for (guint i = 0; i < n_keys; i++)
    if (!isfinite (times[i]) || (i > 0 && times[i] < times[i - 1]))
      return FALSE;
  return TRUE;
}
