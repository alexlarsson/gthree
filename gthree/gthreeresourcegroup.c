#include <string.h>

#include "gthreeresourcegroupprivate.h"
#include "gthreerenderer.h"

typedef struct {
  GLenum type;
  char *source;
  GLuint shader;
  GError *error;
} ShaderEntry;

typedef struct {
  GHashTable *shaders;
  guint realize_count;
} GthreeResourceGroupPrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeResourceGroup, gthree_resource_group, G_TYPE_OBJECT)

static guint
shader_entry_hash (gconstpointer data)
{
  const ShaderEntry *entry = data;
  return g_str_hash (entry->source) ^ entry->type;
}

static gboolean
shader_entry_equal (gconstpointer a, gconstpointer b)
{
  const ShaderEntry *first = a, *second = b;
  return first->type == second->type && strcmp (first->source, second->source) == 0;
}

static void
shader_entry_free (ShaderEntry *entry)
{
  if (entry->shader)
    glDeleteShader (entry->shader);
  g_clear_error (&entry->error);
  g_free (entry->source);
  g_free (entry);
}

static void
gthree_resource_group_init (GthreeResourceGroup *group)
{
  GthreeResourceGroupPrivate *priv = gthree_resource_group_get_instance_private (group);
  priv->shaders = g_hash_table_new_full (shader_entry_hash, shader_entry_equal,
                                         (GDestroyNotify) shader_entry_free, NULL);
}

static void
gthree_resource_group_finalize (GObject *object)
{
  GthreeResourceGroupPrivate *priv =
      gthree_resource_group_get_instance_private (GTHREE_RESOURCE_GROUP (object));

  g_assert (priv->realize_count == 0);
  g_assert (g_hash_table_size (priv->shaders) == 0);
  g_hash_table_unref (priv->shaders);
  G_OBJECT_CLASS (gthree_resource_group_parent_class)->finalize (object);
}

static void
gthree_resource_group_class_init (GthreeResourceGroupClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_resource_group_finalize;
}

/**
 * gthree_resource_group_new:
 *
 * Creates a shared GL resource owner without requiring a current context.
 * Currently, the group caches compiled shader stages. Linked programs, textures
 * and buffers remain renderer-owned.
 * All users of a realized group must use contexts in the same GL share group.
 * Access to the group must be serialized with rendering.
 *
 * Returns: (transfer full): a new resource group
 */
GthreeResourceGroup *
gthree_resource_group_new (void)
{
  return g_object_new (GTHREE_TYPE_RESOURCE_GROUP, NULL);
}

/**
 * gthree_resource_group_ref_realized:
 * @group: a resource group
 *
 * Acquires a realization hold with a compatible GL context current. Shaders are
 * compiled on demand. A compatible context must remain alive until the hold is
 * released. Holds are independent of GObject references; the caller must also
 * keep @group alive. Renderers acquire and release their own holds automatically.
 */
void
gthree_resource_group_ref_realized (GthreeResourceGroup *group)
{
  GthreeResourceGroupPrivate *priv;
  g_return_if_fail (GTHREE_IS_RESOURCE_GROUP (group));
  priv = gthree_resource_group_get_instance_private (group);
  g_return_if_fail (priv->realize_count < G_MAXUINT);
  priv->realize_count++;
}

/**
 * gthree_resource_group_unref_realized:
 * @group: a resource group
 *
 * Releases a realization hold with a compatible GL context current. The last
 * release deletes every cached shader. A later hold can reuse the CPU object
 * and will compile shaders afresh. This does not release a GObject reference.
 */
void
gthree_resource_group_unref_realized (GthreeResourceGroup *group)
{
  GthreeResourceGroupPrivate *priv;
  g_return_if_fail (GTHREE_IS_RESOURCE_GROUP (group));
  priv = gthree_resource_group_get_instance_private (group);
  g_return_if_fail (priv->realize_count > 0);
  if (--priv->realize_count == 0)
    g_hash_table_remove_all (priv->shaders);
}

GLuint
gthree_resource_group_get_shader (GthreeResourceGroup *group,
                                  GLenum type,
                                  const char *source,
                                  GError **error)
{
  GthreeResourceGroupPrivate *priv = gthree_resource_group_get_instance_private (group);
  ShaderEntry key = { type, (char *) source, 0, NULL };
  ShaderEntry *entry;
  GLint compiled = GL_FALSE;

  g_return_val_if_fail (priv->realize_count > 0, 0);
  g_return_val_if_fail (error == NULL || *error == NULL, 0);
  entry = g_hash_table_lookup (priv->shaders, &key);
  if (entry)
    {
      if (entry->error && error)
        *error = g_error_copy (entry->error);
      return entry->shader;
    }

  entry = g_new0 (ShaderEntry, 1);
  entry->type = type;
  entry->source = g_strdup (source);
  entry->shader = glCreateShader (type);
  if (entry->shader == 0)
    {
      glGetError ();
      g_set_error_literal (error, GTHREE_RENDERER_ERROR, GTHREE_RENDERER_ERROR_ALLOCATION,
                           "Unable to allocate a GL shader");
      shader_entry_free (entry);
      return 0;
    }
  glShaderSource (entry->shader, 1, &source, NULL);
  glCompileShader (entry->shader);
  glGetShaderiv (entry->shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled)
    {
      GLint length = 0;
      glGetShaderiv (entry->shader, GL_INFO_LOG_LENGTH, &length);
      g_autofree char *log = g_malloc0 (length + 1);
      glGetShaderInfoLog (entry->shader, length, NULL, log);
      GLenum gl_error = glGetError ();
      entry->error = g_error_new (GTHREE_RENDERER_ERROR,
                                  gl_error == GL_OUT_OF_MEMORY ? GTHREE_RENDERER_ERROR_ALLOCATION
                                                               : GTHREE_RENDERER_ERROR_SHADER,
                                  "Compile failure in %s shader:\n%s",
                                  type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
      glDeleteShader (entry->shader);
      entry->shader = 0;
      if (error)
        *error = g_error_copy (entry->error);
      if (entry->error->code == GTHREE_RENDERER_ERROR_ALLOCATION)
        {
          shader_entry_free (entry);
          return 0;
        }
    }
  g_hash_table_add (priv->shaders, entry);
  return entry->shader;
}

gboolean
gthree_resource_group_is_realized (GthreeResourceGroup *group)
{
  GthreeResourceGroupPrivate *priv = gthree_resource_group_get_instance_private (group);
  return priv->realize_count != 0;
}
