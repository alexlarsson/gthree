#include <math.h>

#include "gthreepropertymixerprivate.h"
#include "gthreeattribute.h"

typedef void (*BufferMixFunc) (float *buffer, int dst_offset, int src_offset, float t, int stride);

typedef struct {
  GthreePropertyBinding *binding;
  GthreeValueType value_type;
  int value_size;

  // layout: [ incoming | accu0 | accu1 | orig | additive ]
  //
  // interpolators can use .buffer as their .result
  // the data then goes to 'incoming'
  //
  // 'accu0' and 'accu1' are used frame-interleaved for
  // the cumulative result and are compared to detect
  // changes
  //
  // 'orig' stores the original state of the property
  float *buffer;
  char *original_string;
  char *accumulated_string;
  char *applied_string;

  float cumulative_weight;
  gboolean has_additive;
  BufferMixFunc mix_func;
} GthreePropertyMixerPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreePropertyMixer, gthree_property_mixer, G_TYPE_OBJECT)

static void
gthree_property_mixer_init (GthreePropertyMixer *mixer)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);

  priv->cumulative_weight = 0.0;

  /* These are used by GthreeAnimationMixer */
  mixer->use_count = 0;
  mixer->reference_count = 0;
  mixer->cache_index = -1;
}

static void
gthree_property_mixer_finalize (GObject *obj)
{
  GthreePropertyMixer *mixer = GTHREE_PROPERTY_MIXER (obj);
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);

  g_clear_object (&priv->binding);

  g_free (priv->buffer);
  g_free (priv->original_string);
  g_free (priv->accumulated_string);
  g_free (priv->applied_string);

  G_OBJECT_CLASS (gthree_property_mixer_parent_class)->finalize (obj);
}

static void
gthree_property_mixer_class_init (GthreePropertyMixerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_property_mixer_finalize;
}

GthreePropertyBinding *
gthree_property_mixer_get_binding (GthreePropertyMixer *mixer)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);
  return priv->binding;
}

static void
mix_buffer_region_quat (float *buffer, int dst_offset, int src_offset, float t, int stride)
{
  graphene_quaternion_t src, dst;
  graphene_vec4_t res;

  g_assert (stride == 4);
  graphene_quaternion_init (&src, buffer[src_offset + 0], buffer[src_offset + 1],
                            buffer[src_offset + 2], buffer[src_offset + 3]);
  graphene_quaternion_init (&dst, buffer[dst_offset + 0], buffer[dst_offset + 1],
                            buffer[dst_offset + 2], buffer[dst_offset + 3]);
  graphene_quaternion_slerp (&dst, &src, t, &dst);
  graphene_quaternion_to_vec4 (&dst, &res);
  graphene_vec4_to_float (&res, &buffer[dst_offset]);
}

static void
mix_buffer_region_linear_general (float *buffer,
                                  int dst_offset,
                                  int src_offset,
                                  float t,
                                  int stride)
{
  // Linear interpolation
  float s = 1 - t;
  int i;

  for (i = 0; i < stride; i++)
    {
      int j = dst_offset + i;
      buffer[j] = buffer[j] * s + buffer[src_offset + i] * t;
    }
}

static void
mix_buffer_region_linear_vec3 (float *buffer, int dst_offset, int src_offset, float t, int stride)
{
  // Linear interpolation with vec3
  graphene_vec3_t a, b;

  graphene_vec3_init_from_float (&a, &buffer[src_offset]);
  graphene_vec3_init_from_float (&b, &buffer[dst_offset]);
  graphene_vec3_scale (&a, t, &a);
  graphene_vec3_scale (&b, 1 - t, &b);
  graphene_vec3_add (&a, &b, &b);
  graphene_vec3_to_float (&b, &buffer[dst_offset]);
}

static void
mix_buffer_region_select (float *buffer, int dst_offset, int src_offset, float t, int stride)
{
  if (t >= 0.5f)
    buffer[dst_offset] = buffer[src_offset];
}

// accumulate data in the 'incoming' region into 'accu<i>'
static void
accumulate_numeric (GthreePropertyMixerPrivate *priv,
                    GthreeAttributeArray *values,
                    int accu_index,
                    float weight)
{
  int stride = priv->value_size;
  float *buffer = priv->buffer;
  int offset = accu_index * stride + stride;
  float current_weight = priv->cumulative_weight;
  int i;

  // note: happily accumulating nothing when weight = 0, the caller knows
  // the weight and shouldn't have made the call in the first place

  gthree_attribute_array_get_elements_as_float (values, 0, 0, buffer, stride);

  if (current_weight == 0)
    {
      // accuN := incoming * weight
      for (i = 0; i < stride; i++)
        buffer[offset + i] = buffer[i];

      current_weight = weight;
    }
  else
    {
      // accuN := accuN + incoming * weight
      current_weight += weight;
      priv->mix_func (buffer, offset, 0, weight / current_weight, stride);
    }

  priv->cumulative_weight = current_weight;
}

static void
mix_additive_region (GthreePropertyMixerPrivate *priv, int dst_offset, int src_offset, float weight)
{
  float *dst = priv->buffer + dst_offset;
  const float *src = priv->buffer + src_offset;
  if (priv->value_type == GTHREE_VALUE_TYPE_QUATERNION && priv->value_size == 4)
    {
      graphene_quaternion_t base, delta;
      graphene_quaternion_init (&base, dst[0], dst[1], dst[2], dst[3]);
      graphene_quaternion_init (&delta, src[0], src[1], src[2], src[3]);
      if (weight != 1)
        {
          float length = sqrtf (src[0] * src[0] + src[1] * src[1] + src[2] * src[2]);
          if (length > 0)
            {
              float angle = weight * atan2f (length, fabsf (src[3]));
              float scale = (src[3] < 0 ? -1 : 1) * sinf (angle) / length;
              graphene_quaternion_init (&delta, src[0] * scale, src[1] * scale, src[2] * scale,
                                        cosf (angle));
            }
          else
            graphene_quaternion_init_identity (&delta);
        }
      graphene_quaternion_multiply (&base, &delta, &base);
      graphene_vec4_t result;
      graphene_quaternion_to_vec4 (&base, &result);
      graphene_vec4_to_float (&result, dst);
    }
  else
    {
      for (int i = 0; i < priv->value_size; i++)
        dst[i] += src[i] * weight;
    }
}

static void
accumulate_additive (GthreePropertyMixerPrivate *priv, GthreeAttributeArray *values, float weight)
{
  int stride = priv->value_size;
  int additive_offset = 4 * stride;

  if (!priv->has_additive)
    {
      memset (priv->buffer + additive_offset, 0, stride * sizeof (float));
      if (priv->value_type == GTHREE_VALUE_TYPE_QUATERNION && stride == 4)
        priv->buffer[additive_offset + 3] = 1;
      priv->has_additive = TRUE;
    }

  gthree_attribute_array_get_elements_as_float (values, 0, 0, priv->buffer, stride);
  mix_additive_region (priv, additive_offset, 0, weight);
}

void
gthree_property_mixer_accumulate (GthreePropertyMixer *mixer,
                                  GthreeInterpolant *interpolant,
                                  float time,
                                  int accu_index,
                                  float weight,
                                  GthreeAnimationBlendMode blend_mode)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);
  if (priv->value_type == GTHREE_VALUE_TYPE_STRING)
    {
      if (weight >= priv->cumulative_weight)
        {
          const char *sample = gthree_interpolant_evaluate_string (interpolant, time);
          if (g_strcmp0 (sample, priv->accumulated_string) != 0)
            {
              g_free (priv->accumulated_string);
              priv->accumulated_string = g_strdup (sample);
            }
        }
      priv->cumulative_weight += weight;
    }
  else
    {
      GthreeAttributeArray *values = gthree_interpolant_evaluate (interpolant, time);
      if (blend_mode == GTHREE_ANIMATION_BLEND_MODE_ADDITIVE &&
          priv->value_type != GTHREE_VALUE_TYPE_BOOLEAN)
        accumulate_additive (priv, values, weight);
      else
        accumulate_numeric (priv, values, accu_index, weight);
    }
}

// apply the state of 'accu<i>' to the binding when accus differ
void
gthree_property_mixer_apply (GthreePropertyMixer *mixer, int accu_index)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);
  int stride = priv->value_size;
  float *buffer = priv->buffer;
  int offset = accu_index * stride + stride;
  float weight = priv->cumulative_weight;
  gboolean changed;
  int i;

  priv->cumulative_weight = 0;
  if (priv->value_type == GTHREE_VALUE_TYPE_STRING)
    {
      const char *value = weight > 0.5f ? priv->accumulated_string : priv->original_string;
      if (g_strcmp0 (priv->applied_string, value) != 0)
        {
          g_free (priv->applied_string);
          priv->applied_string = g_strdup (value);
          gthree_property_binding_set_string_value (priv->binding, value);
        }
      return;
    }
  if (weight == 0)
    memcpy (buffer + offset, buffer + 3 * stride, stride * sizeof (float));
  else if (weight < 1)
    {
      // accuN := accuN + original * ( 1 - cumulativeWeight )
      int original_value_offset = stride * 3;
      priv->mix_func (buffer, offset, original_value_offset, 1 - weight, stride);
    }

  if (priv->has_additive)
    {
      mix_additive_region (priv, offset, 4 * stride, 1);
      priv->has_additive = FALSE;
    }

  changed = FALSE;
  for (i = stride; i < stride + stride; i++)
    {
      if (buffer[i] != buffer[i + stride])
        {
          changed = TRUE;
          break;
        }
    }

  // If some component has changed -> update scene graph
  if (changed)
    ghtree_property_binding_set_value (priv->binding, buffer, offset);
}

// remember the state of the bound property and copy it to both accus
void
gthree_property_mixer_save_original_state (GthreePropertyMixer *mixer)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);
  priv->cumulative_weight = 0;
  priv->has_additive = FALSE;
  if (priv->value_type == GTHREE_VALUE_TYPE_STRING)
    {
      g_free (priv->original_string);
      g_free (priv->applied_string);
      priv->original_string = gthree_property_binding_dup_string_value (priv->binding);
      priv->applied_string = g_strdup (priv->original_string);
      return;
    }
  int stride = priv->value_size;
  float *buffer = priv->buffer;
  int original_value_offset = stride * 3;
  int i;

  ghtree_property_binding_get_value (priv->binding, buffer, original_value_offset);

  // accu[0..1] := orig -- initially detect changes against the original
  for (i = stride; i < original_value_offset; i++)
    buffer[i] = buffer[original_value_offset + (i % stride)];
}

// apply the state previously taken via 'saveOriginalState' to the binding
void
gthree_property_mixer_restore_original_state (GthreePropertyMixer *mixer)
{
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);
  if (priv->value_type == GTHREE_VALUE_TYPE_STRING)
    {
      gthree_property_binding_set_string_value (priv->binding, priv->original_string);
      return;
    }
  int stride = priv->value_size;
  float *buffer = priv->buffer;
  int original_value_offset = stride * 3;

  gthree_property_binding_restore_value (priv->binding, buffer, original_value_offset);
}

GthreePropertyMixer *
gthree_property_mixer_new (GthreePropertyBinding *binding,
                           GthreeValueType value_type,
                           int value_size)
{
  GthreePropertyMixer *mixer = g_object_new (GTHREE_TYPE_PROPERTY_MIXER, NULL);
  GthreePropertyMixerPrivate *priv = gthree_property_mixer_get_instance_private (mixer);

  priv->binding = g_object_ref (binding);
  priv->value_type = value_type;
  priv->value_size = value_size;

  if (value_type != GTHREE_VALUE_TYPE_STRING)
    priv->buffer = g_new0 (float, 5 * value_size);

  switch (value_type)
    {
    case GTHREE_VALUE_TYPE_STRING:
      break;
    case GTHREE_VALUE_TYPE_BOOLEAN:
      priv->mix_func = mix_buffer_region_select;
      break;
    case GTHREE_VALUE_TYPE_QUATERNION:
      if (value_size == 4)
        priv->mix_func = mix_buffer_region_quat;
      else
        {
          g_warning ("quaternion value type with wrong size");
          priv->mix_func = mix_buffer_region_linear_general;
        }
      break;
    case GTHREE_VALUE_TYPE_COLOR:
    case GTHREE_VALUE_TYPE_NUMBER:
    case GTHREE_VALUE_TYPE_VECTOR:
    default:
      if (value_size == 3)
        priv->mix_func = mix_buffer_region_linear_vec3;
      else
        priv->mix_func = mix_buffer_region_linear_general;
      break;
    }

  return mixer;
}
