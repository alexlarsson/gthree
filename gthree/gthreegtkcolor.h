#ifndef __GTHREE_GTK_COLOR_H__
#define __GTHREE_GTK_COLOR_H__

#include <gdk/gdk.h>
#include <gthree/gthree.h>

G_BEGIN_DECLS

GTHREE_API
void gthree_color_from_gdk_rgba (const GdkRGBA *srgb, graphene_vec3_t *linear);
GTHREE_API
void gthree_color_to_gdk_rgba (const graphene_vec3_t *linear, float alpha, GdkRGBA *srgb);

G_END_DECLS

#endif
