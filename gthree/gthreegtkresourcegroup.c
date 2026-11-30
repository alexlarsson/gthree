#include "gthreegtkresourcegroupprivate.h"
#include "gthreeresourcegroupprivate.h"

typedef struct {
  GWeakRef group;
  GWeakRef context;
  GType context_type;
  gboolean es;
  gboolean legacy;
} GroupContext;

static GObject *
context_group (GdkGLContext *context)
{
#if GTK_CHECK_VERSION(4, 0, 0)
  return G_OBJECT (gdk_gl_context_get_display (context));
#else
  GdkGLContext *shared;
  while ((shared = gdk_gl_context_get_shared_context (context)) != NULL)
    context = shared;
  return G_OBJECT (context);
#endif
}

static void
group_context_free (GroupContext *association)
{
  g_weak_ref_clear (&association->group);
  g_weak_ref_clear (&association->context);
  g_free (association);
}

static gboolean
group_matches_context (GthreeResourceGroup *resources, GdkGLContext *context)
{
  GroupContext *association =
      g_object_get_data (G_OBJECT (resources), "gthree-gtk-resource-group-context");
  if (association == NULL)
    return FALSE;

  g_autoptr(GObject) group = g_weak_ref_get (&association->group);
  if (group != context_group (context) || association->context_type != G_OBJECT_TYPE (context) ||
      association->es != gdk_gl_context_get_use_es (context) ||
      association->legacy != gdk_gl_context_is_legacy (context))
    return FALSE;

#if GTK_CHECK_VERSION(4, 0, 0)
  g_autoptr(GdkGLContext) representative = g_weak_ref_get (&association->context);
  if (representative)
    return gdk_gl_context_is_shared (representative, context);
  /* GDK guarantees sharing for the same display and context properties. */
#endif
  return TRUE;
}

static void
remember_group_context (GthreeResourceGroup *resources, GdkGLContext *context)
{
  GroupContext *association = g_new0 (GroupContext, 1);
  g_weak_ref_init (&association->group, context_group (context));
  g_weak_ref_init (&association->context, context);
  association->context_type = G_OBJECT_TYPE (context);
  association->es = gdk_gl_context_get_use_es (context);
  association->legacy = gdk_gl_context_is_legacy (context);
  g_object_set_data_full (G_OBJECT (resources), "gthree-gtk-resource-group-context", association,
                          (GDestroyNotify) group_context_free);
}

GthreeResourceGroup *
gthree_gtk_resource_group_for_context (GdkGLContext *context,
                                       GthreeResourceGroup *requested,
                                       GError **error)
{
  if (requested)
    {
      GroupContext *association =
          g_object_get_data (G_OBJECT (requested), "gthree-gtk-resource-group-context");
      if (association && !group_matches_context (requested, context) &&
          gthree_resource_group_is_realized (requested))
        {
          g_set_error_literal (error, GDK_GL_ERROR, GDK_GL_ERROR_NOT_AVAILABLE,
                               "Resource group belongs to an incompatible GL share group");
          return NULL;
        }
      remember_group_context (requested, context);
      return requested;
    }

  GObject *group = context_group (context);
  GPtrArray *groups = g_object_get_data (group, "gthree-gtk-resource-groups");
  if (groups == NULL)
    {
      groups = g_ptr_array_new_with_free_func (g_object_unref);
      g_object_set_data_full (group, "gthree-gtk-resource-groups", groups,
                              (GDestroyNotify) g_ptr_array_unref);
    }
  for (guint i = 0; i < groups->len; i++)
    {
      GthreeResourceGroup *resources = g_ptr_array_index (groups, i);
      if (group_matches_context (resources, context))
        {
          remember_group_context (resources, context);
          return resources;
        }
    }
  GthreeResourceGroup *resources = gthree_resource_group_new ();
  remember_group_context (resources, context);
  g_ptr_array_add (groups, resources);
  return resources;
}
