#include <math.h>
#include "gthreecolor.h"

/**
 * SECTION:gthreecolor
 * @short_description: Color space conversion
 *
 * Colors in material, light, fog, background, clear and vertex-color APIs use
 * linear-sRGB RGB components. These helpers explicitly convert sRGB inputs
 * such as image-editor values and hexadecimal colors to that working space.
 * Conversions do not clamp values; negative values and HDR values are retained.
 */

static float
srgb_to_linear (float value)
{
  return value <= 0.04045f ? value / 12.92f : powf ((value + 0.055f) / 1.055f, 2.4f);
}

static float
linear_to_srgb (float value)
{
  return value <= 0.0031308f ? value * 12.92f : 1.055f * powf (value, 1.f / 2.4f) - 0.055f;
}

/**
 * gthree_color_from_srgb:
 * @red: sRGB red component, normally between 0 and 1
 * @green: sRGB green component
 * @blue: sRGB blue component
 * @linear: (out caller-allocates): the resulting linear-sRGB color
 */
void
gthree_color_from_srgb (float red, float green, float blue, graphene_vec3_t *linear)
{
  graphene_vec3_init (linear, srgb_to_linear (red), srgb_to_linear (green), srgb_to_linear (blue));
}

/**
 * gthree_color_from_srgb_hex:
 * @hex: sRGB color in 0xRRGGBB format; higher bits are ignored
 * @linear: (out caller-allocates): the resulting linear-sRGB color
 */
void
gthree_color_from_srgb_hex (guint32 hex, graphene_vec3_t *linear)
{
  gthree_color_from_srgb (((hex >> 16) & 255) / 255.f, ((hex >> 8) & 255) / 255.f,
                          (hex & 255) / 255.f, linear);
}

/**
 * gthree_color_srgb_to_linear:
 * @srgb: sRGB color
 * @linear: (out caller-allocates): the resulting linear-sRGB color
 *
 * The input and output may point to the same vector.
 */
void
gthree_color_srgb_to_linear (const graphene_vec3_t *srgb, graphene_vec3_t *linear)
{
  gthree_color_from_srgb (graphene_vec3_get_x (srgb), graphene_vec3_get_y (srgb),
                          graphene_vec3_get_z (srgb), linear);
}

/**
 * gthree_color_linear_to_srgb:
 * @linear: linear-sRGB color
 * @srgb: (out caller-allocates): the resulting sRGB color
 *
 * The input and output may point to the same vector.
 */
void
gthree_color_linear_to_srgb (const graphene_vec3_t *linear, graphene_vec3_t *srgb)
{
  graphene_vec3_init (srgb, linear_to_srgb (graphene_vec3_get_x (linear)),
                      linear_to_srgb (graphene_vec3_get_y (linear)),
                      linear_to_srgb (graphene_vec3_get_z (linear)));
}
