#ifndef __GTHREE_OUTPUT_PRIVATE_H__
#define __GTHREE_OUTPUT_PRIVATE_H__

#include "gthreerenderer.h"

typedef struct _GthreeOutput GthreeOutput;

GthreeOutput *gthree_output_new (void);
void gthree_output_free (GthreeOutput *output);
gboolean gthree_output_begin (GthreeOutput *output,
                              GthreeRenderer *renderer,
                              GthreeOutputBufferType type,
                              int samples,
                              int width,
                              int height);
void gthree_output_render (GthreeOutput *output, GthreeRenderer *renderer, GPtrArray *effects);

#endif
