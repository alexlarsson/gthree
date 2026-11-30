#include <epoxy/gl.h>

#include "gthreecapabilitiesprivate.h"

gboolean
gthree_capabilities_check_context (void)
{
  return epoxy_gl_version () >= (epoxy_is_desktop_gl () ? 33 : 30);
}

void
gthree_capabilities_init (GthreeCapabilities *capabilities)
{
  glGetIntegerv (GL_MAX_TEXTURE_IMAGE_UNITS, &capabilities->max_textures);
  glGetIntegerv (GL_MAX_TEXTURE_SIZE, &capabilities->max_texture_size);
}
