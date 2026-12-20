#ifndef __GTHREE_DEBUG_PRIVATE_H__
#define __GTHREE_DEBUG_PRIVATE_H__

#include <stdarg.h>
#include <string.h>
#include <epoxy/gl.h>
#include "gthreeprivate.h"

static inline gboolean
gthree_debug_supported (void)
{
  return epoxy_gl_version () >= (epoxy_is_desktop_gl () ? 43 : 32) ||
         epoxy_has_gl_extension ("GL_KHR_debug");
}

static inline void
gthree_debug_label (GLenum identifier, GLuint name, const char *label)
{
  if (name == 0 || !gthree_debug_supported ())
    return;

  GLint max_length;
  glGetIntegerv (GL_MAX_LABEL_LENGTH, &max_length);
  const char *end;
  g_utf8_validate (label, strnlen (label, max_length - 1), &end);
  glObjectLabel (identifier, name, end - label, label);
}

static inline void
gthree_debug_push (const char *format, ...)
{
#ifdef DEBUG_GROUPS
  va_list args;

  if (!gthree_debug_supported ())
    return;

  va_start (args, format);
  g_autofree char *message = g_strdup_vprintf (format, args);
  va_end (args);

  glPushDebugGroup (GL_DEBUG_SOURCE_APPLICATION, 0, -1, message);
#endif
}

static inline void
gthree_debug_pop (void)
{
#ifdef DEBUG_GROUPS
  if (gthree_debug_supported ())
    glPopDebugGroup ();
#endif
}

#endif
