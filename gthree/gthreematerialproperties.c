#include "gthreeprivate.h"

typedef struct {
  GthreeMaterialProperties properties;
  GthreeMaterial *material;
} MaterialEntry;

struct _GthreeMaterialCache {
  GHashTable *entries;
};

static void
material_entry_free (MaterialEntry *entry)
{
  g_hash_table_unref (entry->properties.program_uniforms);
  g_clear_object (&entry->properties.source_shader);
  g_free (entry);
}

static void
material_finalized (gpointer data, GObject *material)
{
  GthreeMaterialCache *cache = data;
  g_hash_table_remove (cache->entries, material);
}

GthreeMaterialCache *
gthree_material_cache_new (void)
{
  GthreeMaterialCache *cache = g_new0 (GthreeMaterialCache, 1);
  cache->entries = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL,
                                         (GDestroyNotify) material_entry_free);
  return cache;
}

void
gthree_material_cache_free (GthreeMaterialCache *cache)
{
  GHashTableIter iter;
  MaterialEntry *entry;

  g_hash_table_iter_init (&iter, cache->entries);
  while (g_hash_table_iter_next (&iter, NULL, (gpointer *) &entry))
    g_object_weak_unref (G_OBJECT (entry->material), material_finalized, cache);
  g_hash_table_unref (cache->entries);
  g_free (cache);
}

GthreeMaterialProperties *
gthree_material_cache_get (GthreeMaterialCache *cache, GthreeMaterial *material)
{
  MaterialEntry *entry = g_hash_table_lookup (cache->entries, material);
  if (!entry)
    {
      entry = g_new0 (MaterialEntry, 1);
      entry->material = material;
      entry->properties.program_uniforms = g_hash_table_new_full (g_direct_hash, g_direct_equal,
                                                                  g_object_unref, g_object_unref);
      g_hash_table_insert (cache->entries, material, entry);
      g_object_weak_ref (G_OBJECT (material), material_finalized, cache);
    }
  return &entry->properties;
}
