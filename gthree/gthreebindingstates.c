#include <epoxy/gl.h>

#include "gthreebindingstatesprivate.h"
#include "gthreeprivate.h"

typedef struct {
  GthreeGeometry *geometry; /* non-owning */
  GthreeProgram *program;   /* non-owning */
  GthreeObject *object;     /* non-owning, non-NULL for instanced meshes */
  gboolean wireframe;
} VaoKey;

typedef struct {
  int location;
  guint buffer;
  guint64 allocation_id;
  int size;
  int stride;
  int offset;
  int type;
  gboolean normalized;
  guint divisor;
} VertexBinding;

typedef struct {
  VaoKey key;
  guint vao;
  GArray *bindings;
  GArray *pending_bindings;
  guint64 index_allocation;
} VaoEntry;

static guint
vao_key_hash (gconstpointer v)
{
  const VaoKey *key = v;
  return g_direct_hash (key->geometry) ^ g_direct_hash (key->program) ^
         g_direct_hash (key->object) ^ key->wireframe;
}

static gboolean
vao_key_equal (gconstpointer v1, gconstpointer v2)
{
  const VaoKey *a = v1, *b = v2;
  return a->geometry == b->geometry && a->program == b->program && a->object == b->object &&
         a->wireframe == b->wireframe;
}

struct _GthreeBindingStates {
  GthreeRenderer *renderer;
  GthreeGLState *state;
  GHashTable *cache;
  GHashTable *objects;
};

GthreeBindingStates *
gthree_binding_states_new (GthreeRenderer *renderer, GthreeGLState *state)
{
  GthreeBindingStates *bindings = g_new0 (GthreeBindingStates, 1);
  bindings->renderer = renderer;
  bindings->state = state;
  bindings->cache = g_hash_table_new (vao_key_hash, vao_key_equal);
  bindings->objects = g_hash_table_new (g_direct_hash, g_direct_equal);
  return bindings;
}

void
gthree_binding_states_reset (GthreeBindingStates *bindings)
{
  gthree_gl_state_bind_vertex_array (bindings->state, 0);
}

static void
vao_entry_free (VaoEntry *entry)
{
  g_array_unref (entry->bindings);
  g_array_unref (entry->pending_bindings);
  g_free (entry);
}

static void
vao_cache_remove_for_object (gpointer data, GObject *where_the_object_was)
{
  GthreeBindingStates *bindings = data;
  GthreeRenderer *renderer = bindings->renderer;
  GHashTableIter iter;
  gpointer value;

  g_hash_table_remove (bindings->objects, where_the_object_was);

  g_hash_table_iter_init (&iter, bindings->cache);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      VaoEntry *entry = value;
      if ((gpointer) entry->key.geometry == where_the_object_was ||
          (gpointer) entry->key.object == where_the_object_was ||
          (gpointer) entry->key.program == where_the_object_was)
        {
          gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_VERTEX_ARRAY, entry->vao);
          if (bindings->state->vao == entry->vao)
            bindings->state->vao = 0;
          vao_entry_free (entry);
          g_hash_table_iter_remove (&iter);
        }
    }
}

void
gthree_binding_states_free (GthreeBindingStates *bindings)
{
  GthreeRenderer *renderer = bindings->renderer;
  GHashTableIter iter;
  gpointer key, value;

  gthree_binding_states_reset (bindings);
  g_hash_table_iter_init (&iter, bindings->cache);
  while (g_hash_table_iter_next (&iter, NULL, &value))
    {
      VaoEntry *entry = value;
      gthree_renderer_lazy_delete (renderer, GTHREE_RESOURCE_KIND_VERTEX_ARRAY, entry->vao);
      vao_entry_free (entry);
    }
  g_hash_table_remove_all (bindings->cache);

  g_hash_table_iter_init (&iter, bindings->objects);
  while (g_hash_table_iter_next (&iter, &key, NULL))
    g_object_weak_unref (G_OBJECT (key), vao_cache_remove_for_object, bindings);
  g_hash_table_remove_all (bindings->objects);

  g_hash_table_unref (bindings->cache);
  g_hash_table_unref (bindings->objects);
  g_free (bindings);
}

static void
append_vertex_bindings (GArray *bindings,
                        GthreeAttribute *attribute,
                        GthreeRenderer *renderer,
                        int location,
                        gboolean instanced)
{
  int size = gthree_attribute_get_item_size (attribute);
  int bytes = gthree_attribute_get_gl_bytes_per_element (attribute);
  int columns = size == 16 ? 4 : size == 9 ? 3 : 1;
  int column_size = size / columns;

  for (int i = 0; i < columns; i++)
    {
      VertexBinding binding = { 0 };
      binding.location = location + i;
      binding.buffer = gthree_attribute_get_gl_buffer (attribute, renderer);
      binding.allocation_id = gthree_attribute_get_buffer_allocation (attribute, renderer);
      binding.size = column_size;
      binding.stride = gthree_attribute_get_stride (attribute) * bytes;
      binding.offset = (gthree_attribute_get_item_offset (attribute) + i * column_size) * bytes;
      binding.type = gthree_attribute_get_gl_type (attribute);
      binding.normalized = gthree_attribute_get_normalized (attribute);
      binding.divisor = instanced ? 1 : gthree_attribute_get_divisor (attribute);
      g_array_append_val (bindings, binding);
    }
}

static gboolean
vertex_bindings_equal (GArray *a, GArray *b)
{
  if (a->len != b->len)
    return FALSE;

  for (guint i = 0; i < a->len; i++)
    {
      VertexBinding *x = &g_array_index (a, VertexBinding, i);
      VertexBinding *y = &g_array_index (b, VertexBinding, i);
      if (x->location != y->location || x->allocation_id != y->allocation_id ||
          x->size != y->size || x->stride != y->stride || x->offset != y->offset ||
          x->type != y->type || x->normalized != y->normalized || x->divisor != y->divisor)
        return FALSE;
    }

  return TRUE;
}

void
gthree_binding_states_setup (GthreeBindingStates *bindings,
                             GthreeMaterial *material,
                             GthreeProgram *program,
                             GthreeGeometry *geometry,
                             GthreeObject *object,
                             gboolean wireframe,
                             GthreeAttribute *index)
{
  GthreeRenderer *renderer = bindings->renderer;
  gboolean instanced = GTHREE_IS_INSTANCED_MESH (object);
  VaoKey key = { geometry, program, instanced ? object : NULL, wireframe };
  VaoEntry *entry = g_hash_table_lookup (bindings->cache, &key);
  GHashTable *attributes = gthree_program_get_attribute_locations (program);
  GHashTableIter iter;
  gpointer name_ptr, location_ptr;
  guint64 index_allocation = index ? gthree_attribute_get_buffer_allocation (index, renderer) : 0;

  if (entry == NULL)
    {
      entry = g_new0 (VaoEntry, 1);
      entry->key = key;
      entry->bindings = g_array_new (FALSE, FALSE, sizeof (VertexBinding));
      entry->pending_bindings = g_array_new (FALSE, FALSE, sizeof (VertexBinding));
      glGenVertexArrays (1, &entry->vao);
      g_hash_table_insert (bindings->cache, &entry->key, entry);
      if (g_hash_table_add (bindings->objects, program))
        g_object_weak_ref (G_OBJECT (program), vao_cache_remove_for_object, bindings);
      if (g_hash_table_add (bindings->objects, geometry))
        g_object_weak_ref (G_OBJECT (geometry), vao_cache_remove_for_object, bindings);
      if (instanced && g_hash_table_add (bindings->objects, object))
        g_object_weak_ref (G_OBJECT (object), vao_cache_remove_for_object, bindings);
    }

  g_array_set_size (entry->pending_bindings, 0);
  g_hash_table_iter_init (&iter, attributes);
  while (g_hash_table_iter_next (&iter, &name_ptr, &location_ptr))
    {
      const char *name = g_quark_to_string (GPOINTER_TO_INT (name_ptr));
      int location = GPOINTER_TO_INT (location_ptr);
      GthreeAttribute *attribute = gthree_geometry_get_attribute (geometry, name);
      gboolean instance_attribute = FALSE;

      if (location < 0)
        continue;
      if (attribute == NULL && instanced)
        {
          if (strcmp (name, "instanceMatrix") == 0)
            attribute = gthree_instanced_mesh_get_instance_matrix (GTHREE_INSTANCED_MESH (object));
          else if (strcmp (name, "instanceColor") == 0)
            attribute = gthree_instanced_mesh_get_instance_color (GTHREE_INSTANCED_MESH (object));
          instance_attribute = attribute != NULL;
        }
      if (attribute)
        append_vertex_bindings (entry->pending_bindings, attribute, renderer, location,
                                instance_attribute);
      else
        gthree_material_load_default_attribute (material, location, GPOINTER_TO_INT (name_ptr));
    }

  gthree_gl_state_bind_vertex_array (bindings->state, entry->vao);

  if (entry->index_allocation != index_allocation ||
      !vertex_bindings_equal (entry->bindings, entry->pending_bindings))
    {
      GArray *old = entry->bindings;
      for (guint i = 0; i < old->len; i++)
        {
          VertexBinding *binding = &g_array_index (old, VertexBinding, i);
          glDisableVertexAttribArray (binding->location);
          glVertexAttribDivisor (binding->location, 0);
        }
      entry->bindings = entry->pending_bindings;
      entry->pending_bindings = old;
      for (guint i = 0; i < entry->bindings->len; i++)
        {
          VertexBinding *binding = &g_array_index (entry->bindings, VertexBinding, i);
          glBindBuffer (GL_ARRAY_BUFFER, binding->buffer);
          glEnableVertexAttribArray (binding->location);
          glVertexAttribPointer (binding->location, binding->size, binding->type,
                                 binding->normalized, binding->stride,
                                 GINT_TO_POINTER (binding->offset));
          glVertexAttribDivisor (binding->location, binding->divisor);
        }
      glBindBuffer (GL_ELEMENT_ARRAY_BUFFER,
                    index ? gthree_attribute_get_gl_buffer (index, renderer) : 0);
      entry->index_allocation = index_allocation;
    }
}
