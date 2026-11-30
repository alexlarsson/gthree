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
  glGetIntegerv (GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &capabilities->max_vertex_textures);
  glGetIntegerv (GL_MAX_TEXTURE_SIZE, &capabilities->max_texture_size);
  glGetIntegerv (GL_MAX_CUBE_MAP_TEXTURE_SIZE, &capabilities->max_cubemap_size);

  capabilities->max_anisotropy = 0.0f;
  if (epoxy_has_gl_extension("GL_EXT_texture_filter_anisotropic"))
    glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &capabilities->max_anisotropy);

  capabilities->supports_vertex_textures = capabilities->max_vertex_textures > 0;
  capabilities->supports_bone_textures =
    capabilities->supports_vertex_textures &&
    epoxy_has_gl_extension("GL_ARB_texture_float");

}
