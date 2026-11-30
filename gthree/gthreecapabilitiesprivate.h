#ifndef __GTHREE_CAPABILITIES_PRIVATE_H__
#define __GTHREE_CAPABILITIES_PRIVATE_H__

#include <glib.h>

#define GTHREE_GL_REQUIREMENTS "Gthree requires OpenGL 3.3 or OpenGL ES 3.0"

typedef struct {
  int max_textures;
  int max_vertex_textures;
  int max_texture_size;
  int max_cubemap_size;
  float max_anisotropy;
  gboolean supports_vertex_textures;
  gboolean supports_bone_textures;
} GthreeCapabilities;

void gthree_capabilities_init (GthreeCapabilities *capabilities);
gboolean gthree_capabilities_check_context (void);

#endif
