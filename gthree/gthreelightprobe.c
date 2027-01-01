#include "gthreelightprobe.h"
#include "gthreeprivate.h"

/**
 * GthreeLightProbe:
 *
 * Adds world-space diffuse illumination from nine RGB spherical harmonics
 * coefficients. Coefficients describe incoming radiance in linear sRGB and
 * the inherited light intensity scales the contribution.
 */

typedef struct {
  graphene_vec3_t coefficients[GTHREE_LIGHT_PROBE_N_COEFFICIENTS];
} GthreeLightProbePrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeLightProbe, gthree_light_probe, GTHREE_TYPE_LIGHT)

static void
gthree_light_probe_init (GthreeLightProbe *probe)
{
}

static void
gthree_light_probe_setup (GthreeLight *light, GthreeCamera *camera, GthreeLightSetup *setup)
{
  GthreeLightProbePrivate *priv =
      gthree_light_probe_get_instance_private (GTHREE_LIGHT_PROBE (light));
  float intensity = gthree_light_get_intensity (light);
  float *sum = (float *) setup->light_probe->data;

  setup->hash.has_light_probe = TRUE;
  for (int i = 0; i < GTHREE_LIGHT_PROBE_N_COEFFICIENTS; i++)
    {
      float rgb[3];
      graphene_vec3_to_float (&priv->coefficients[i], rgb);
      for (int c = 0; c < 3; c++)
        sum[3 * i + c] += rgb[c] * intensity;
    }
}

static void
gthree_light_probe_class_init (GthreeLightProbeClass *klass)
{
  GTHREE_LIGHT_CLASS (klass)->setup = gthree_light_probe_setup;
}

/**
 * gthree_light_probe_new:
 *
 * Creates a probe with zero radiance and an intensity of 1.
 *
 * Returns: (transfer full): the new probe
 */
GthreeLightProbe *
gthree_light_probe_new (void)
{
  return g_object_new (GTHREE_TYPE_LIGHT_PROBE, NULL);
}

/**
 * gthree_light_probe_set_coefficients:
 * @probe: a light probe
 * @coefficients: (array fixed-size=9): RGB coefficients in order
 *   L00, L1-1, L10, L11, L2-2, L2-1, L20, L21, L22
 *
 * Copies the real spherical harmonics coefficients into the probe.
 */
void
gthree_light_probe_set_coefficients (GthreeLightProbe *probe, const graphene_vec3_t *coefficients)
{
  GthreeLightProbePrivate *priv = gthree_light_probe_get_instance_private (probe);
  memcpy (priv->coefficients, coefficients, sizeof priv->coefficients);
}

void
gthree_light_probe_set_coefficient (GthreeLightProbe *probe,
                                    int index,
                                    const graphene_vec3_t *coefficient)
{
  GthreeLightProbePrivate *priv = gthree_light_probe_get_instance_private (probe);
  g_return_if_fail (index >= 0 && index < GTHREE_LIGHT_PROBE_N_COEFFICIENTS);
  priv->coefficients[index] = *coefficient;
}

/**
 * gthree_light_probe_get_coefficient:
 * @probe: a light probe
 * @index: a coefficient index from 0 to 8
 * @coefficient: (out caller-allocates): the RGB coefficient
 */
void
gthree_light_probe_get_coefficient (GthreeLightProbe *probe,
                                    int index,
                                    graphene_vec3_t *coefficient)
{
  GthreeLightProbePrivate *priv = gthree_light_probe_get_instance_private (probe);
  g_return_if_fail (index >= 0 && index < GTHREE_LIGHT_PROBE_N_COEFFICIENTS);
  *coefficient = priv->coefficients[index];
}
