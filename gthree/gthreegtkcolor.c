#include "gthreegtkcolor.h"

/**
 * SECTION:gthreegtkcolor
 * @short_description: GTK color conversion
 *
 * Converts between sRGB #GdkRGBA values and the linear-sRGB vectors used by
 * Gthree. These functions are available in both GTK widget libraries.
 */

/**
 * gthree_color_from_gdk_rgba:
 * @srgb: an sRGB color, with unpremultiplied components
 * @linear: (out caller-allocates): the resulting linear-sRGB color
 *
 * Alpha is ignored. Set material opacity separately if required.
 */
void
gthree_color_from_gdk_rgba (const GdkRGBA *srgb, graphene_vec3_t *linear)
{
  gthree_color_from_srgb (srgb->red, srgb->green, srgb->blue, linear);
}

/**
 * gthree_color_to_gdk_rgba:
 * @linear: a linear-sRGB color
 * @alpha: opacity, independent of the RGB transfer function
 * @srgb: (out caller-allocates): the resulting sRGB color
 *
 * RGB and alpha are clamped to the range 0 to 1 required by #GdkRGBA. HDR colors
 * require tone mapping before conversion to retain their highlight details.
 */
void
gthree_color_to_gdk_rgba (const graphene_vec3_t *linear, float alpha, GdkRGBA *srgb)
{
  graphene_vec3_t converted;
  gthree_color_linear_to_srgb (linear, &converted);
  srgb->red = CLAMP (graphene_vec3_get_x (&converted), 0, 1);
  srgb->green = CLAMP (graphene_vec3_get_y (&converted), 0, 1);
  srgb->blue = CLAMP (graphene_vec3_get_z (&converted), 0, 1);
  srgb->alpha = CLAMP (alpha, 0, 1);
}
