#include <string.h>

#include "gthreeshadercacheprivate.h"

typedef struct {
  GLenum type;
  char *source;
  GLuint shader;
} ShaderEntry;

typedef struct {
  GHashTable *shaders;
  guint realize_count;
} GthreeShaderCachePrivate;

G_DEFINE_TYPE_WITH_PRIVATE (GthreeShaderCache, gthree_shader_cache, G_TYPE_OBJECT)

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
  glDeleteShader (entry->shader);
  g_free (entry->source);
  g_free (entry);
}

static void
gthree_shader_cache_init (GthreeShaderCache *cache)
{
  GthreeShaderCachePrivate *priv = gthree_shader_cache_get_instance_private (cache);
  priv->shaders = g_hash_table_new_full (shader_entry_hash, shader_entry_equal,
                                        (GDestroyNotify) shader_entry_free, NULL);
}

static void
gthree_shader_cache_finalize (GObject *object)
{
  GthreeShaderCachePrivate *priv = gthree_shader_cache_get_instance_private (GTHREE_SHADER_CACHE (object));

  g_assert (priv->realize_count == 0);
  g_assert (g_hash_table_size (priv->shaders) == 0);
  g_hash_table_unref (priv->shaders);
  G_OBJECT_CLASS (gthree_shader_cache_parent_class)->finalize (object);
}

static void
gthree_shader_cache_class_init (GthreeShaderCacheClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = gthree_shader_cache_finalize;
}

/**
 * gthree_shader_cache_new:
 *
 * Creates an empty compiled-shader cache without requiring a current context.
 * All users of a realized cache must use contexts in the same GL share group.
 * Access to the cache must be serialized with rendering.
 *
 * Returns: (transfer full): a new shader cache
 */
GthreeShaderCache *
gthree_shader_cache_new (void)
{
  return g_object_new (GTHREE_TYPE_SHADER_CACHE, NULL);
}

/**
 * gthree_shader_cache_ref_realized:
 * @cache: a shader cache
 *
 * Acquires a realization hold with a compatible GL context current. Shaders are
 * compiled on demand. A compatible context must remain alive until the hold is
 * released. Holds are independent of GObject references; the caller must also
 * keep @cache alive. Renderers acquire and release their own holds automatically.
 */
void
gthree_shader_cache_ref_realized (GthreeShaderCache *cache)
{
  GthreeShaderCachePrivate *priv;
  g_return_if_fail (GTHREE_IS_SHADER_CACHE (cache));
  priv = gthree_shader_cache_get_instance_private (cache);
  g_return_if_fail (priv->realize_count < G_MAXUINT);
  priv->realize_count++;
}

/**
 * gthree_shader_cache_unref_realized:
 * @cache: a shader cache
 *
 * Releases a realization hold with a compatible GL context current. The last
 * release deletes every cached shader. A later hold can reuse the CPU object
 * and will compile shaders afresh. This does not release a GObject reference.
 */
void
gthree_shader_cache_unref_realized (GthreeShaderCache *cache)
{
  GthreeShaderCachePrivate *priv;
  g_return_if_fail (GTHREE_IS_SHADER_CACHE (cache));
  priv = gthree_shader_cache_get_instance_private (cache);
  g_return_if_fail (priv->realize_count > 0);
  if (--priv->realize_count == 0)
    g_hash_table_remove_all (priv->shaders);
}

GLuint
gthree_shader_cache_get_shader (GthreeShaderCache *cache, GLenum type, const char *source)
{
  GthreeShaderCachePrivate *priv = gthree_shader_cache_get_instance_private (cache);
  ShaderEntry key = { type, (char *) source, 0 };
  ShaderEntry *entry;
  GLint compiled;

  g_return_val_if_fail (priv->realize_count > 0, 0);
  entry = g_hash_table_lookup (priv->shaders, &key);
  if (entry)
    return entry->shader;

  entry = g_new0 (ShaderEntry, 1);
  entry->type = type;
  entry->source = g_strdup (source);
  entry->shader = glCreateShader (type);
  glShaderSource (entry->shader, 1, &source, NULL);
  glCompileShader (entry->shader);
  glGetShaderiv (entry->shader, GL_COMPILE_STATUS, &compiled);
  if (!compiled)
    {
      GLint length;
      glGetShaderiv (entry->shader, GL_INFO_LOG_LENGTH, &length);
      g_autofree char *log = g_malloc0 (length + 1);
      glGetShaderInfoLog (entry->shader, length, NULL, log);
      g_warning ("Compile failure in %s shader:\n%s\n",
                  type == GL_VERTEX_SHADER ? "vertex" : "fragment", log);
    }
  g_hash_table_add (priv->shaders, entry);
  return entry->shader;
}

gboolean
gthree_shader_cache_is_realized (GthreeShaderCache *cache)
{
  GthreeShaderCachePrivate *priv = gthree_shader_cache_get_instance_private (cache);
  return priv->realize_count != 0;
}
