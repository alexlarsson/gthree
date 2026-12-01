#ifndef __GTHREE_COLOR_H__
#define __GTHREE_COLOR_H__

#if !defined(__GTHREE_H_INSIDE__) && !defined(GTHREE_COMPILATION)
#error "Only <gthree/gthree.h> can be included directly."
#endif

#include <glib-object.h>
#include <graphene.h>
#include <gthree/gthreetypes.h>
#include <gthree/gthreeenums.h>

G_BEGIN_DECLS

GTHREE_API
void gthree_color_from_srgb (float red, float green, float blue, graphene_vec3_t *linear);
GTHREE_API
void gthree_color_from_srgb_hex (guint32 hex, graphene_vec3_t *linear);
GTHREE_API
void gthree_color_srgb_to_linear (const graphene_vec3_t *srgb, graphene_vec3_t *linear);
GTHREE_API
void gthree_color_linear_to_srgb (const graphene_vec3_t *linear, graphene_vec3_t *srgb);

G_END_DECLS

#endif
