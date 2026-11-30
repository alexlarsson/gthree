#ifndef __GTHREE_DEBUG_PRIVATE_H__
#define __GTHREE_DEBUG_PRIVATE_H__

#include <stdarg.h>
#include <string.h>
#include <epoxy/gl.h>
#include "gthreeprivate.h"

static inline void
gthree_debug_push (const char   *format, ...)
{
#ifdef DEBUG_GROUPS
  gchar *message;
  va_list args;
  int msg_len;

  va_start (args, format);
  message = g_strdup_vprintf (format, args);
  va_end (args);

  msg_len = strlen (message);
  glPushDebugGroupKHR (GL_DEBUG_SOURCE_APPLICATION, 0, msg_len, message);
  g_free (message);
#endif
}

static inline void
gthree_debug_pop (void)
{
#ifdef DEBUG_GROUPS
  glPopDebugGroupKHR ();
#endif
}

#endif
