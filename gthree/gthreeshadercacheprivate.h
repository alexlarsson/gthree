#ifndef __GTHREE_SHADER_CACHE_PRIVATE_H__
#define __GTHREE_SHADER_CACHE_PRIVATE_H__

#include <epoxy/gl.h>
#include "gthreeshadercache.h"

gboolean gthree_shader_cache_is_realized (GthreeShaderCache *cache);
GLuint gthree_shader_cache_get_shader (GthreeShaderCache *cache,
                                       GLenum type,
                                       const char *source);

#endif
